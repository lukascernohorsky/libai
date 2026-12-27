/* SPDX-License-Identifier: Apache-2.0 */
#include "llama_provider.h"
#include "http.h"
#include "token_usage_json.h"
#include "chat_request.h"
#include "llama_json.h"
#include "json_strings.h"
#include "sse.h"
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

static size_t field(const char *p,const ide_json_token *t,size_t obj,const char *name)
{
    if(t[obj].kind!=IDE_JSON_OBJECT) return 0;
    for(size_t i=obj+1;i<t[obj].next;i=t[i+1].next)
        if(key(p,t[i],name)) return i+1;
    return 0;
}
static ide_provider_result list_decode(const char *p,size_t len,const ide_cancel *cancel,
    ide_provider_sink sink,void *arg)
{
    if(!sink) return IDE_PROVIDER_INVALID;
    ide_json_token *t=malloc(4096u*sizeof *t);
    if(!t) return IDE_PROVIDER_MEMORY;
    size_t count;
    char name[1024];
    ide_provider_result result=IDE_PROVIDER_PROTOCOL;
    if(ide_json_parse(p,len,t,4096,&count) || t[0].kind!=IDE_JSON_OBJECT ||
        unique_keys(p,t,count)) goto done;
    size_t array=field(p,t,0,"data"),error=field(p,t,0,"error");
    if(error) {
        if(!array && t[error].kind==IDE_JSON_OBJECT) result=IDE_PROVIDER_REMOTE;
        goto done;
    }
    if(!array || t[array].kind!=IDE_JSON_ARRAY) goto done;
    /* Validate every entry before emitting any model. */
    for(int pass=0;pass<2;++pass) {
        for(size_t i=array+1;i<t[array].next;i=t[i].next) {
            if(ide_cancelled(cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
            size_t id=field(p,t,i,"id"),n;
            if(!id || decode(p,t[id],name,sizeof name,&n) || !n) goto done;
            for(size_t j=0;j<n;++j)
                if((unsigned char)name[j]<32 || name[j]==127) goto done;
            if(pass && sink(IDE_PROVIDER_MODEL,(ide_provider_text){name,n},arg)) {
                result=IDE_PROVIDER_SINK;goto done;
            }
        }
    }
    result=IDE_PROVIDER_OK;
done:
    free(t);
    return ide_cancelled(cancel)?IDE_PROVIDER_CANCELLED:result;
}
ide_provider_result libai_llama_models_decode(const char *json,size_t len,
    ide_provider_sink sink,void *arg)
{
    return list_decode(json,len,NULL,sink,arg);
}
static ide_provider_result models(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    const ide_llama_config *cfg=ctx;
    if(!(libai_llama_config_capabilities(cfg) & LIBAI_CAP_MODELS)) return IDE_PROVIDER_INVALID;
    response r={malloc(IDE_JSON_MAX_BYTES),0};
    if(!r.data) return IDE_PROVIDER_MEMORY;
    long status=0;
    ide_http_result rc=ide_http_request_cancel(cfg->models_url,NULL,0,cfg->timeout_ms,
        IDE_JSON_MAX_BYTES,collect,&r,&status,q->cancel);
    ide_provider_result result=http_result(rc,status,q);
    if(result==IDE_PROVIDER_OK) result=list_decode(r.data,r.len,q->cancel,sink,arg);
    free(r.data);
    return ide_cancelled(q->cancel)?IDE_PROVIDER_CANCELLED:result;
}
typedef struct {
    ide_sse framing;
    ide_json_token *tokens;
    char *content;
    ide_provider_sink sink;
    void *arg;
    response *structured; /* only the opt-in buffered JSON-object mode */
    const ide_cancel *cancel;
    ide_provider_result failure;
    int finished,truncated,usage_tail,text_seen,metadata_seen;
    libai_token_usage usage;
    int detailed;
    libai_completion_details detail;
} stream;
/* A later usage event can revise a measured count, but an omitted count
 * does not cancel a measurement already received in this completion. */
static void update_usage(libai_token_usage *usage,libai_token_usage report)
{
    if(report.known & LIBAI_USAGE_INPUT) usage->input=report.input;
    if(report.known & LIBAI_USAGE_OUTPUT) usage->output=report.output;
    usage->known |= report.known;
}
static int record(void *arg,const char *p,size_t n)
{
    stream *s=arg;
    ide_llama_reply reply;
    libai_completion_details frame={0};
    int metadata;
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    if(libai_llama_decode_detailed_frame(p,n,1,s->tokens,1024,s->content,
        IDE_JSON_MAX_BYTES+1u,&reply,&metadata,s->detailed?&frame:NULL)) {
        s->failure=IDE_PROVIDER_PROTOCOL;return -1;
    }
    if(reply.usage_only) {
        if(!s->finished || s->usage_tail) {s->failure=IDE_PROVIDER_PROTOCOL;return -1;}
        s->usage_tail=1;
        update_usage(&s->usage,reply.usage);
        if(frame.cached_input_known) {
            s->detail.cached_input=frame.cached_input;s->detail.cached_input_known=1;
        }
        return 0;
    }
    if(s->finished) {s->failure=IDE_PROVIDER_PROTOCOL;return -1;}
    if(reply.remote_error) {s->failure=IDE_PROVIDER_REMOTE;return -1;}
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
    update_usage(&s->usage,reply.usage);
    if(frame.cached_input_known) {
        s->detail.cached_input=frame.cached_input;s->detail.cached_input_known=1;
    }
    s->finished=reply.finished;
    s->truncated=reply.truncated;
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    return 0;
}
static int receive_stream(const char *p,size_t n,void *arg)
{
    stream *s=arg;
    int rc=ide_sse_feed(&s->framing,p,n,record,s);
    if(rc && s->failure==IDE_PROVIDER_OK) s->failure=IDE_PROVIDER_PROTOCOL;
    return rc;
}
static ide_provider_result chat_with_options(const ide_llama_config *cfg,
    libai_llama_generation_options options,libai_sampling_options sampling,libai_response_format format,
    libai_stop_sequences stop,const ide_provider_request *q,ide_provider_sink sink,void *arg,
    libai_completion_details *details)
{
    if(!(libai_llama_config_capabilities(cfg) & LIBAI_CAP_CHAT) ||
        !libai_sampling_options_valid(sampling) || !libai_response_format_valid(format) ||
        !libai_stop_sequences_valid(stop)) return IDE_PROVIDER_INVALID;
    int streaming=q->operation==IDE_PROVIDER_STREAM;
    ide_provider_result result=IDE_PROVIDER_MEMORY;
    ide_chat_message *messages=malloc(q->count*sizeof *messages);
    char *body=NULL,*event=NULL,*content=NULL;
    response r={NULL,0},structured={NULL,0};
    ide_json_token *tokens=NULL;
    size_t len, base_len, body_len;
    long status=0;
    if(!messages) goto done;
    for(size_t i=0;i<q->count;++i) {
        switch(q->messages[i].role) {
        case IDE_PROVIDER_SYSTEM: messages[i].role=IDE_CHAT_SYSTEM;break;
        case IDE_PROVIDER_USER: messages[i].role=IDE_CHAT_USER;break;
        case IDE_PROVIDER_ASSISTANT: messages[i].role=IDE_CHAT_ASSISTANT;break;
        default: result=IDE_PROVIDER_INVALID;goto done;
        }
        messages[i].content=(ide_chat_text){q->messages[i].content.data,q->messages[i].content.len};
    }
    const ide_chat_text model={q->model.data,q->model.len};
    static const char usage_suffix[]=",\"stream_options\":{\"include_usage\":true}}";
    if(libai_llama_request_stop(model,messages,q->count,streaming,options,sampling,format,stop,NULL,0,&base_len)) {
        result=IDE_PROVIDER_INVALID;goto done;
    }
    body_len=base_len;
    if(streaming && (q->usage || details)) {
        if(sizeof usage_suffix-2 > IDE_JSON_MAX_BYTES-body_len) {
            result=IDE_PROVIDER_LIMIT;goto done;
        }
        body_len+=sizeof usage_suffix-2;
    }
    /* Allocate the exact request, not 1 MiB for each ordinary short turn.
     * Size and serialization share the same validation, including UTF-8. */
    body=malloc(body_len+1u);
    if(!body) goto done;
    if(libai_llama_request_stop(model,messages,q->count,streaming,options,sampling,format,stop,body,body_len+1u,&len) ||
        len!=base_len || !len || body[len-1]!='}') {result=IDE_PROVIDER_INVALID;goto done;}
    if(streaming && (q->usage || details)) {
        memcpy(body+len-1,usage_suffix,sizeof usage_suffix);
        len=body_len;
    }
    r.data=malloc(IDE_JSON_MAX_BYTES);
    event=streaming?malloc(IDE_JSON_MAX_BYTES):NULL;
    content=malloc(IDE_JSON_MAX_BYTES+1u);
    tokens=malloc(1024u*sizeof *tokens);
    if(!r.data || !content || !tokens || (streaming && !event)) goto done;
    if(streaming) {
        if(format==LIBAI_RESPONSE_JSON_OBJECT) {
            structured.data=malloc(IDE_JSON_MAX_BYTES);
            if(!structured.data) {result=IDE_PROVIDER_MEMORY;goto done;}
        }
        stream s={0};
        s.detailed=details!=NULL;
        if(structured.data) s.structured=&structured;
        s.tokens=tokens;s.content=content;s.sink=sink;s.arg=arg;s.cancel=q->cancel;
        ide_sse_init(&s.framing,r.data,IDE_JSON_MAX_BYTES,event,IDE_JSON_MAX_BYTES);
        ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,
            IDE_JSON_MAX_BYTES,receive_stream,&s,&status,q->cancel);
        result=http_result(rc,status,q);
        if(rc==IDE_HTTP_SINK && s.failure!=IDE_PROVIDER_OK) result=s.failure;
        if(result!=IDE_PROVIDER_OK) goto done;
        if(ide_sse_finish(&s.framing) || !s.finished) {result=IDE_PROVIDER_PROTOCOL;goto done;}
        /* A truncated/refused completion must not enter successful history. */
        if(s.truncated) {result=IDE_PROVIDER_REMOTE;goto done;}
        if(s.metadata_seen && !s.text_seen) {result=IDE_PROVIDER_PROTOCOL;goto done;}
        s.detail.usage=s.usage;
        if(details && !libai_completion_cache_consistent(&s.detail)) {result=IDE_PROVIDER_PROTOCOL;goto done;}
        if(structured.data) {
            result=libai_json_object_validate((ide_provider_text){structured.data,structured.len});
            if(result!=IDE_PROVIDER_OK) goto done;
            if(ide_cancelled(q->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
            if(sink(IDE_PROVIDER_CONTENT,(ide_provider_text){structured.data,structured.len},arg)) {
                result=IDE_PROVIDER_SINK;goto done;
            }
        }
        if(q->usage) *q->usage=s.usage;
        if(details) *details=s.detail;
    } else {
        ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,
            IDE_JSON_MAX_BYTES,collect,&r,&status,q->cancel);
        result=http_result(rc,status,q);
        if(result!=IDE_PROVIDER_OK) goto done;
        ide_llama_reply reply;
        libai_completion_details detail={0};
        int metadata;
        if(libai_llama_decode_detailed_frame(r.data,r.len,0,tokens,1024,content,IDE_JSON_MAX_BYTES+1u,
            &reply,&metadata,details?&detail:NULL)) {
            result=IDE_PROVIDER_PROTOCOL;goto done;
        }
        if(reply.remote_error || reply.truncated) {result=IDE_PROVIDER_REMOTE;goto done;}
        if(metadata && !reply.content_len) {result=IDE_PROVIDER_PROTOCOL;goto done;}
        if(format==LIBAI_RESPONSE_JSON_OBJECT) {
            result=libai_json_object_validate((ide_provider_text){content,reply.content_len});
            if(result!=IDE_PROVIDER_OK) goto done;
        }
        if(ide_cancelled(q->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
        if(sink(IDE_PROVIDER_CONTENT,(ide_provider_text){content,reply.content_len},arg)) {
            result=IDE_PROVIDER_SINK;goto done;
        }
        if(q->usage) *q->usage=reply.usage;
        if(details) *details=detail;
    }
    if(ide_cancelled(q->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    if(sink(IDE_PROVIDER_DONE,(ide_provider_text){NULL,0},arg)) result=IDE_PROVIDER_SINK;
done:
    free(tokens);free(content);free(event);free(structured.data);free(r.data);free(body);free(messages);
    return ide_cancelled(q->cancel)?IDE_PROVIDER_CANCELLED:result;
}
static ide_provider_result chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    return chat_with_options(ctx,(libai_llama_generation_options){0},(libai_sampling_options){0},LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},q,sink,arg,NULL);
}
static ide_provider_result generation_models(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    libai_llama_generation_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,q,sink,arg);
}
static ide_provider_result generation_chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    const libai_llama_generation_config *cfg=ctx;
    if (!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,(libai_sampling_options){0},LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},q,sink,arg,NULL);
}
ide_provider ide_llama_provider(ide_llama_config *cfg)
{
    return (ide_provider){cfg,models,chat,chat};
}
ide_provider libai_llama_provider_generation(libai_llama_generation_config *cfg)
{
    return (ide_provider){cfg,generation_models,generation_chat,generation_chat};
}

static ide_provider_result sampling_models(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    libai_llama_sampling_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,q,sink,arg);
}
static ide_provider_result sampling_chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    const libai_llama_sampling_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,cfg->sampling,LIBAI_RESPONSE_TEXT,(libai_stop_sequences){0},q,sink,arg,NULL);
}
ide_provider libai_llama_provider_sampling(libai_llama_sampling_config *cfg)
{
    return (ide_provider){cfg,sampling_models,sampling_chat,sampling_chat};
}

static ide_provider_result format_models(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    libai_llama_format_config *cfg=ctx;
    return models(cfg? &cfg->transport:NULL,q,sink,arg);
}
static ide_provider_result format_chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    const libai_llama_format_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->transport,cfg->generation,cfg->sampling,cfg->format,(libai_stop_sequences){0},q,sink,arg,NULL);
}
ide_provider libai_llama_provider_format(libai_llama_format_config *cfg)
{
    return (ide_provider){cfg,format_models,format_chat,format_chat};
}

static ide_provider_result stop_models(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    libai_llama_stop_config *cfg=ctx;
    return models(cfg? &cfg->base.transport:NULL,q,sink,arg);
}
static ide_provider_result stop_chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    const libai_llama_stop_config *cfg=ctx;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->base.transport,cfg->base.generation,cfg->base.sampling,
        cfg->base.format,cfg->stop,q,sink,arg,NULL);
}
ide_provider libai_llama_provider_stop(libai_llama_stop_config *cfg)
{
    return (ide_provider){cfg,stop_models,stop_chat,stop_chat};
}

typedef struct {
    const libai_llama_stop_config *cfg;
    libai_completion_details pending;
} detailed_context;
static ide_provider_result detailed_chat(void *ctx,const ide_provider_request *q,
    ide_provider_sink sink,void *arg)
{
    detailed_context *c=ctx;
    const libai_llama_stop_config *cfg=c->cfg;
    if(!cfg) return IDE_PROVIDER_INVALID;
    return chat_with_options(&cfg->base.transport,cfg->base.generation,cfg->base.sampling,
        cfg->base.format,cfg->stop,q,sink,arg,&c->pending);
}
ide_provider_result libai_llama_execute_detailed(const libai_llama_stop_config *cfg,
    const ide_provider_request *q,libai_completion_details *details,ide_provider_sink sink,void *arg)
{
    if(!details) return ide_provider_execute(NULL,q,sink,arg);
    *details=(libai_completion_details){0};
    detailed_context c={.cfg=cfg};
    ide_provider provider={&c,NULL,detailed_chat,detailed_chat};
    /* Detailed calls stage both outputs until DONE is accepted and the
     * final cancellation check succeeds. usage may alias details->usage. */
    ide_provider_request local;
    if(q) {
        local=*q;
        if(q->usage) *q->usage=(libai_token_usage){0};
        local.usage=NULL;
    }
    ide_provider_result result=ide_provider_execute(&provider,q?&local:NULL,sink,arg);
    if(result==IDE_PROVIDER_OK) {
        *details=c.pending;
        if(q->usage) *q->usage=c.pending.usage;
    }
    return result;
}
