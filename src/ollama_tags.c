/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_tags.h"
#include "http.h"
#include "ndjson.h"
#include "json.h"
#include "ollama_json.h"
#include "ollama_request.h"
#include "token_usage_json.h"
#include <stdlib.h>
#include <string.h>
typedef struct { char *data; size_t len; } response;
static ide_provider_result http_result(ide_http_result rc,long status,const ide_provider_request *request)
{
    switch(rc) {
    case IDE_HTTP_OK: return IDE_PROVIDER_OK;
    case IDE_HTTP_INVALID: return IDE_PROVIDER_INVALID;
    case IDE_HTTP_CANCELLED: return IDE_PROVIDER_CANCELLED;
    case IDE_HTTP_STATUS:
        if(request->error) request->error->http_status=status;
        return IDE_PROVIDER_HTTP_STATUS;
    case IDE_HTTP_LIMIT: return IDE_PROVIDER_LIMIT;
    case IDE_HTTP_SINK: return IDE_PROVIDER_SINK;
    case IDE_HTTP_TIMEOUT: return IDE_PROVIDER_TIMEOUT;
    default: return IDE_PROVIDER_TRANSPORT;
    }
}
static int collect(const char *p,size_t n,void *arg)
{
    response *r=arg;
    if(n>IDE_JSON_MAX_BYTES-r->len) return -1;
    memcpy(r->data+r->len,p,n);
    r->len+=n;
    return 0;
}
typedef struct { ide_provider_sink sink; void *arg; const ide_cancel *cancel; } guarded_sink;
static int guarded_event(ide_provider_event e,ide_provider_text t,void *arg)
{
    guarded_sink *g=arg;
    if(ide_cancelled(g->cancel)) return -1;
    return g->sink(e,t,g->arg) || ide_cancelled(g->cancel);
}
static ide_provider_result models(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    const ide_ollama_config *cfg=ctx;
    long status=0;
    if(!(libai_ollama_config_capabilities(cfg) & LIBAI_CAP_MODELS)) return IDE_PROVIDER_INVALID;
    response r={malloc(IDE_JSON_MAX_BYTES),0};
    if(!r.data) return IDE_PROVIDER_MEMORY;
    guarded_sink g={sink,arg,request->cancel};
    ide_http_result rc=ide_http_request_cancel(cfg->tags_url,NULL,0,cfg->timeout_ms,IDE_JSON_MAX_BYTES,
        collect,&r,&status,request->cancel);
    ide_provider_result result=http_result(rc,status,request);
    if(result==IDE_PROVIDER_OK)
        result=ide_ollama_tags_decode(r.data,r.len,guarded_event,&g);
    free(r.data);
    return ide_cancelled(request->cancel)?IDE_PROVIDER_CANCELLED:result;
}
typedef struct {
    ide_ndjson framing;
    ide_json_token *tokens;
    char *content, *error;
    ide_provider_sink sink;
    void *arg;
    response *structured; /* only the opt-in buffered JSON-object mode */
    int done,text_seen,metadata_seen;
    libai_token_usage usage;
    int detailed;
    libai_completion_details detail;
    ide_provider_result failure;
    const ide_cancel *cancel;
} stream_state;
static int record(void *arg,const char *p,size_t n)
{
    stream_state *s=arg;
    ide_ollama_reply reply;
    libai_completion_details frame={0};
    int metadata;
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    if(s->done || libai_ollama_decode_detailed_frame(p,n,s->tokens,1024,s->content,
        IDE_JSON_MAX_BYTES+1u,s->error,IDE_JSON_MAX_BYTES+1u,&reply,&metadata,s->detailed?&frame:NULL)) {
        s->failure=IDE_PROVIDER_PROTOCOL;return -1;
    }
    if(reply.has_error) {s->failure=IDE_PROVIDER_REMOTE;return -1;}
    if(!reply.has_done || (!reply.has_content && !reply.done && !metadata)) {
        s->failure=IDE_PROVIDER_PROTOCOL;return -1;
    }
    if(reply.has_content && reply.content_len) {
        if(s->structured) {
            if(collect(s->content,reply.content_len,s->structured)) {
                s->failure=IDE_PROVIDER_LIMIT;return -1;
            }
        } else if(s->sink(IDE_PROVIDER_CONTENT,(ide_provider_text){s->content,reply.content_len},s->arg)) {
            s->failure=IDE_PROVIDER_SINK;return -1;
        }
    }
    s->text_seen |= reply.has_content && reply.content_len!=0;
    s->metadata_seen |= metadata;
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    if(reply.truncated) {s->failure=IDE_PROVIDER_REMOTE;return -1;}
    s->done=reply.done;
    if(reply.done) {s->usage=reply.usage;s->detail=frame;}
    return 0;
}
static int stream_receive(const char *p,size_t n,void *arg)
{
    stream_state *s=arg;
    int rc=ide_ndjson_feed(&s->framing,p,n,record,s);
    if(rc && s->failure==IDE_PROVIDER_OK) s->failure=IDE_PROVIDER_PROTOCOL;
    return rc;
}
static ide_provider_result chat_with_options(const ide_ollama_config *cfg,
    libai_ollama_generation_options options,libai_sampling_options sampling,libai_response_format format,
    libai_stop_sequences stop,const ide_provider_request *request,ide_provider_sink sink,void *arg,
    libai_completion_details *details)
{
    if(!(libai_ollama_config_capabilities(cfg) & LIBAI_CAP_CHAT) ||
        !libai_sampling_options_valid(sampling) || !libai_response_format_valid(format) ||
        !libai_stop_sequences_valid(stop)) return IDE_PROVIDER_INVALID;
    ide_provider_result result=IDE_PROVIDER_MEMORY;
    ide_ollama_message *messages=malloc(request->count*sizeof *messages);
    char *body=NULL,*content=NULL,*error=NULL;
    response r={NULL,0},structured={NULL,0};
    ide_json_token *tokens=NULL;
    size_t len, body_len;
    int streaming=request->operation==IDE_PROVIDER_STREAM;
    long status=0;
    ide_ollama_reply reply;
    if(!messages) goto done;
    for(size_t i=0;i<request->count;++i) {
        const ide_provider_message *m=&request->messages[i];
        switch(m->role) {
        case IDE_PROVIDER_SYSTEM: messages[i].role=IDE_OLLAMA_SYSTEM; break;
        case IDE_PROVIDER_USER: messages[i].role=IDE_OLLAMA_USER; break;
        case IDE_PROVIDER_ASSISTANT: messages[i].role=IDE_OLLAMA_ASSISTANT; break;
        default: result=IDE_PROVIDER_INVALID; goto done;
        }
        messages[i].content=(ide_ollama_text){m->content.data,m->content.len};
    }
    const ide_ollama_text model={request->model.data,request->model.len};
    if(libai_ollama_request_stop(model,messages,request->count,streaming,options,sampling,format,stop,NULL,0,&body_len)) {
        result=IDE_PROVIDER_INVALID;goto done;
    }
    body=malloc(body_len+1u);
    if(!body) goto done;
    if(libai_ollama_request_stop(model,messages,request->count,streaming,options,sampling,format,stop,body,body_len+1u,&len) ||
        len!=body_len) {result=IDE_PROVIDER_INVALID;goto done;}
    r.data=malloc(IDE_JSON_MAX_BYTES);
    tokens=malloc(1024u*sizeof *tokens);
    content=malloc(IDE_JSON_MAX_BYTES+1u);
    error=malloc(IDE_JSON_MAX_BYTES+1u);
    if(!r.data || !tokens || !content || !error) goto done;
    if(streaming) {
        if(format==LIBAI_RESPONSE_JSON_OBJECT) {
            structured.data=malloc(IDE_JSON_MAX_BYTES);
            if(!structured.data) {result=IDE_PROVIDER_MEMORY;goto done;}
        }
        stream_state s={0};
        s.detailed=details!=NULL;
        if(structured.data) s.structured=&structured;
        s.tokens=tokens; s.content=content; s.error=error; s.sink=sink; s.arg=arg; s.cancel=request->cancel;
        ide_ndjson_init(&s.framing,r.data,IDE_JSON_MAX_BYTES);
        ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,IDE_JSON_MAX_BYTES,
            stream_receive,&s,&status,request->cancel);
        result=http_result(rc,status,request);
        if(rc==IDE_HTTP_SINK && s.failure!=IDE_PROVIDER_OK) result=s.failure;
        if(result!=IDE_PROVIDER_OK) goto done;
        if(ide_ndjson_finish(&s.framing) || !s.done || (s.metadata_seen && !s.text_seen)) {
            result=IDE_PROVIDER_PROTOCOL;goto done;
        }
        if(structured.data) {
            result=libai_json_object_validate((ide_provider_text){structured.data,structured.len});
            if(result!=IDE_PROVIDER_OK) goto done;
            if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
            if(sink(IDE_PROVIDER_CONTENT,(ide_provider_text){structured.data,structured.len},arg)) {
                result=IDE_PROVIDER_SINK;goto done;
            }
        }
        if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
        if(sink(IDE_PROVIDER_DONE,(ide_provider_text){NULL,0},arg)) result=IDE_PROVIDER_SINK;
        if(result==IDE_PROVIDER_OK && request->usage) *request->usage=s.usage;
        if(result==IDE_PROVIDER_OK && details) *details=s.detail;
        goto done;
    }
    ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,IDE_JSON_MAX_BYTES,
        collect,&r,&status,request->cancel);
    result=http_result(rc,status,request);
    if(result!=IDE_PROVIDER_OK) goto done;
    int metadata;
    libai_completion_details detail={0};
    if(libai_ollama_decode_detailed_frame(r.data,r.len,tokens,1024,content,IDE_JSON_MAX_BYTES+1u,
        error,IDE_JSON_MAX_BYTES+1u,&reply,&metadata,details?&detail:NULL)) {result=IDE_PROVIDER_PROTOCOL;goto done;}
    if(reply.has_error || reply.truncated) {result=IDE_PROVIDER_REMOTE;goto done;}
    if(!reply.has_content || !reply.has_done || !reply.done || (metadata && !reply.content_len)) {
        result=IDE_PROVIDER_PROTOCOL;goto done;
    }
    if(format==LIBAI_RESPONSE_JSON_OBJECT) {
        result=libai_json_object_validate((ide_provider_text){content,reply.content_len});
        if(result!=IDE_PROVIDER_OK) goto done;
    }
    if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    if(sink(IDE_PROVIDER_CONTENT,(ide_provider_text){content,reply.content_len},arg)) {
        result=IDE_PROVIDER_SINK;goto done;
    }
    if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    if(sink(IDE_PROVIDER_DONE,(ide_provider_text){NULL,0},arg)) result=IDE_PROVIDER_SINK;
    if(result==IDE_PROVIDER_OK && request->usage) *request->usage=reply.usage;
    if(result==IDE_PROVIDER_OK && details) *details=detail;
done:
    free(error); free(content); free(tokens); free(structured.data); free(r.data); free(body); free(messages);
    return ide_cancelled(request->cancel)?IDE_PROVIDER_CANCELLED:result;
}
static ide_provider_result chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    return chat_with_options(ctx,(libai_ollama_generation_options){0},(libai_sampling_options){0},LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},request,sink,arg,NULL);
}
static ide_provider_result generation_models(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    libai_ollama_generation_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,request,sink,arg);
}
static ide_provider_result generation_chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    const libai_ollama_generation_config *cfg=ctx;
    if (!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,(libai_sampling_options){0},LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},request,sink,arg,NULL);
}
ide_provider ide_ollama_provider(ide_ollama_config *cfg)
{
    return (ide_provider){cfg,models,chat,chat};
}
ide_provider libai_ollama_provider_generation(libai_ollama_generation_config *cfg)
{
    return (ide_provider){cfg,generation_models,generation_chat,generation_chat};
}

static ide_provider_result sampling_models(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    libai_ollama_sampling_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,request,sink,arg);
}
static ide_provider_result sampling_chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    const libai_ollama_sampling_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,cfg->sampling,LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},request,sink,arg,NULL);
}
ide_provider libai_ollama_provider_sampling(libai_ollama_sampling_config *cfg)
{
    return (ide_provider){cfg,sampling_models,sampling_chat,sampling_chat};
}

static ide_provider_result format_models(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    libai_ollama_format_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,request,sink,arg);
}
static ide_provider_result format_chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    const libai_ollama_format_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,cfg->sampling,cfg->format,(libai_stop_sequences){0},request,sink,arg,NULL);
}
ide_provider libai_ollama_provider_format(libai_ollama_format_config *cfg)
{
    return (ide_provider){cfg,format_models,format_chat,format_chat};
}

static ide_provider_result stop_models(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    libai_ollama_stop_config *cfg=ctx;
    return models(cfg? &cfg->base.transport:NULL,request,sink,arg);
}
static ide_provider_result stop_chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    const libai_ollama_stop_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->base.transport,cfg->base.generation,cfg->base.sampling,
        cfg->base.format,cfg->stop,request,sink,arg,NULL);
}
ide_provider libai_ollama_provider_stop(libai_ollama_stop_config *cfg)
{
    return (ide_provider){cfg,stop_models,stop_chat,stop_chat};
}

typedef struct {
    const libai_ollama_stop_config *cfg;
    libai_completion_details pending;
} detailed_context;
static ide_provider_result detailed_chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    detailed_context *c=ctx;
    const libai_ollama_stop_config *cfg=c->cfg;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->base.transport,cfg->base.generation,cfg->base.sampling,
        cfg->base.format,cfg->stop,request,sink,arg,&c->pending);
}
ide_provider_result libai_ollama_execute_detailed(const libai_ollama_stop_config *cfg,
    const ide_provider_request *request,libai_completion_details *details,ide_provider_sink sink,void *arg)
{
    if(!details) return ide_provider_execute(NULL,request,sink,arg);
    *details=(libai_completion_details){0};
    detailed_context c={.cfg=cfg};
    ide_provider provider={&c,NULL,detailed_chat,detailed_chat};
    /* Detailed calls stage both outputs until DONE is accepted and the
     * final cancellation check succeeds. usage may alias details->usage. */
    ide_provider_request local;
    if(request) {
        local=*request;
        if(request->usage) *request->usage=(libai_token_usage){0};
        local.usage=NULL;
    }
    ide_provider_result result=ide_provider_execute(&provider,request?&local:NULL,sink,arg);
    if(result==IDE_PROVIDER_OK) {
        *details=c.pending;
        if(request->usage) *request->usage=c.pending.usage;
    }
    return result;
}

/* Use the ordinary serializer's UTF-8 validation without writing JSON.
 * Model-list identifiers use a smaller bound and forbid control bytes. */
#define OLLAMA_MODEL_ID_MAX 1023u
static int ollama_model_valid(ide_provider_text model)
{
    if (!model.data || !model.len || model.len>OLLAMA_MODEL_ID_MAX) return 0;
    for (size_t i=0;i<model.len;++i) {
        unsigned char c=(unsigned char)model.data[i];
        if (c<32 || c==127) return 0;
    }
    const ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
    size_t size;
    return ide_chat_request((ide_chat_text){model.data,model.len},
        &empty,1,0,NULL,0,&size)==0;
}

static int runtime_id(const char *json,ide_json_token token,
    char *id,size_t capacity,size_t *len)
{
    if (decode(json,token,id,capacity,len) || !*len) return -1;
    for (size_t i=0;i<*len;++i) {
        unsigned char c=(unsigned char)id[i];
        if (c<32 || c==127) return -1;
    }
    return 0;
}

ide_provider_result libai_ollama_runtime_decode(const char *json,size_t len,
    ide_provider_text model,libai_ollama_runtime_context *out)
{
    if (!out || !ollama_model_valid(model)) return IDE_PROVIDER_INVALID;
    ide_json_token *t=malloc(4096u*sizeof *t);
    if (!t) return IDE_PROVIDER_MEMORY;
    ide_provider_result result=IDE_PROVIDER_PROTOCOL;
    libai_ollama_runtime_context observed={0,0};
    size_t count,array=0,error=0;
    if (ide_json_parse(json,len,t,4096,&count) || t[0].kind!=IDE_JSON_OBJECT ||
        unique_keys(json,t,count)) goto done;
    for (size_t i=1;i<count;i=t[i+1].next) {
        if (key(json,t[i],"models")) array=i+1;
        else if (key(json,t[i],"error")) error=i+1;
    }
    if (error) {
        if (!array && t[error].kind==IDE_JSON_STRING) result=IDE_PROVIDER_REMOTE;
        goto done;
    }
    if (!array || t[array].kind!=IDE_JSON_ARRAY) goto done;
    for (size_t i=array+1;i<t[array].next;i=t[i].next) {
        if (t[i].kind!=IDE_JSON_OBJECT) goto done;
        size_t name=0,alias=0,context=0;
        for (size_t j=i+1;j<t[i].next;j=t[j+1].next) {
            if (key(json,t[j],"name")) name=j+1;
            else if (key(json,t[j],"model")) alias=j+1;
            else if (key(json,t[j],"context_length")) context=j+1;
        }
        char id[1024];
        size_t n=0,limit=0;
        /* Validate both supplied identifiers; prefer name without treating
         * a tag difference as a match. Missing/zero context is unknown. */
        if ((!name && !alias) ||
            (alias && runtime_id(json,t[alias],id,sizeof id,&n)) ||
            (name && runtime_id(json,t[name],id,sizeof id,&n)) ||
            (context && libai_usage_number(json,t[context],&limit))) goto done;
        if (n==model.len && !memcmp(id,model.data,n)) {
            if (observed.loaded) goto done; /* ambiguous exact match */
            observed.loaded=1;
            observed.runtime_limit=limit;
        }
    }
    *out=observed;
    result=IDE_PROVIDER_OK;
done:
    free(t);
    return result;
}

ide_provider_result libai_ollama_runtime_query(const char *url,long timeout_ms,
    ide_provider_text model,const ide_cancel *cancel,
    libai_ollama_runtime_context *out,ide_provider_error *error)
{
    if (error) *error=(ide_provider_error){IDE_PROVIDER_OK,0};
    ide_provider_result result=IDE_PROVIDER_INVALID;
    if (!out || !url || timeout_ms<=0 || !ollama_model_valid(model)) goto done;
    if (ide_cancelled(cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    response r={malloc(IDE_JSON_MAX_BYTES),0};
    if (!r.data) {result=IDE_PROVIDER_MEMORY;goto done;}
    long status=0;
    ide_provider_request request={.error=error};
    ide_http_result rc=ide_http_request_cancel(url,NULL,0,timeout_ms,
        IDE_JSON_MAX_BYTES,collect,&r,&status,cancel);
    result=http_result(rc,status,&request);
    libai_ollama_runtime_context next;
    if (result==IDE_PROVIDER_OK)
        result=libai_ollama_runtime_decode(r.data,r.len,model,&next);
    free(r.data);
    if (ide_cancelled(cancel)) result=IDE_PROVIDER_CANCELLED;
    if (result==IDE_PROVIDER_OK) *out=next;
done:
    if (error) {
        error->code=result;
        if (result!=IDE_PROVIDER_HTTP_STATUS) error->http_status=0;
    }
    return result;
}

ide_provider_result libai_ollama_model_context_decode(const char *json,size_t len,
    libai_ollama_model_context *out)
{
    if (!out) return IDE_PROVIDER_INVALID;
    ide_json_token *t=malloc(4096u*sizeof *t);
    if (!t) return IDE_PROVIDER_MEMORY;
    ide_provider_result result=IDE_PROVIDER_PROTOCOL;
    libai_ollama_model_context observed={0,0};
    size_t count,info=0,serving=0,details=0,error=0;
    if (ide_json_parse(json,len,t,4096,&count) || t[0].kind!=IDE_JSON_OBJECT ||
        unique_keys(json,t,count)) goto done;
    for (size_t i=1;i<count;i=t[i+1].next) {
        if (key(json,t[i],"model_info")) info=i+1;
        else if (key(json,t[i],"serving_context_length")) serving=i+1;
        else if (key(json,t[i],"details")) details=i+1;
        else if (key(json,t[i],"error")) error=i+1;
    }
    if (error) {
        if (!info && !serving && !details && t[error].kind==IDE_JSON_STRING)
            result=IDE_PROVIDER_REMOTE;
        goto done;
    }
    /* Older metadata responses may contain details but no model_info.
     * Recognize them without guessing a context size from the family,
     * parameter text, another architecture, or projector metadata. */
    if ((!info && !serving && !details) ||
        (details && t[details].kind!=IDE_JSON_OBJECT) ||
        (serving && libai_usage_number(json,t[serving],&observed.serving_limit)))
        goto done;
    if (info && t[info].kind!=IDE_JSON_NULL) {
        if (t[info].kind!=IDE_JSON_OBJECT) goto done;
        size_t architecture=0;
        for (size_t i=info+1;i<t[info].next;i=t[i+1].next)
            if (key(json,t[i],"general.architecture")) architecture=i+1;
        if (architecture) {
            char arch[128];
            size_t n;
            if (runtime_id(json,t[architecture],arch,sizeof arch,&n)) goto done;
            static const char suffix[]=".context_length";
            char field[sizeof arch+sizeof suffix];
            memcpy(field,arch,n);
            memcpy(field+n,suffix,sizeof suffix);
            for (size_t i=info+1;i<t[info].next;i=t[i+1].next)
                if (key(json,t[i],field) &&
                    libai_usage_number(json,t[i+1],&observed.model_limit)) goto done;
        }
    }
    *out=observed;
    result=IDE_PROVIDER_OK;
done:
    free(t);
    return result;
}

ide_provider_result libai_ollama_model_context_query(const char *url,long timeout_ms,
    ide_provider_text model,const ide_cancel *cancel,
    libai_ollama_model_context *out,ide_provider_error *error)
{
    if (error) *error=(ide_provider_error){IDE_PROVIDER_OK,0};
    ide_provider_result result=IDE_PROVIDER_INVALID;
    if (!out || !url || timeout_ms<=0 || !ollama_model_valid(model)) goto done;
    if (ide_cancelled(cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    /* The ID validator forbids control bytes and validates UTF-8. Only
     * quotation marks and backslashes require JSON escapes here. The
     * stack bound accommodates every accepted ID even if all need escaping. */
    static const char prefix[]="{\"model\":\"";
    static const char suffix[]="\",\"verbose\":false}";
    char body[sizeof prefix-1+2*OLLAMA_MODEL_ID_MAX+sizeof suffix];
    size_t length=sizeof prefix-1;
    memcpy(body,prefix,length);
    for (size_t i=0;i<model.len;++i) {
        char c=model.data[i];
        if (c=='"' || c=='\\') body[length++]='\\';
        body[length++]=c;
    }
    memcpy(body+length,suffix,sizeof suffix);
    length+=sizeof suffix-1;
    response r={malloc(IDE_JSON_MAX_BYTES),0};
    if (!r.data) {result=IDE_PROVIDER_MEMORY;goto done;}
    long status=0;
    ide_provider_request request={.error=error};
    ide_http_result rc=ide_http_request_cancel(url,body,length,timeout_ms,
        IDE_JSON_MAX_BYTES,collect,&r,&status,cancel);
    result=http_result(rc,status,&request);
    libai_ollama_model_context next;
    if (result==IDE_PROVIDER_OK)
        result=libai_ollama_model_context_decode(r.data,r.len,&next);
    free(r.data);
    if (ide_cancelled(cancel)) result=IDE_PROVIDER_CANCELLED;
    if (result==IDE_PROVIDER_OK) *out=next;
done:
    if (error) {
        error->code=result;
        if (result!=IDE_PROVIDER_HTTP_STATUS) error->http_status=0;
    }
    return result;
}
