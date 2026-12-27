/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_tags.h"
#include "http.h"
#include "ndjson.h"
#include "json.h"
#include "ollama_json.h"
#include "ollama_request.h"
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
    int done;
    libai_token_usage usage;
    ide_provider_result failure;
    const ide_cancel *cancel;
} stream_state;
static int record(void *arg,const char *p,size_t n)
{
    stream_state *s=arg;
    ide_ollama_reply reply;
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    if(s->done || ide_ollama_decode(p,n,s->tokens,1024,s->content,
        IDE_JSON_MAX_BYTES+1u,s->error,IDE_JSON_MAX_BYTES+1u,&reply)) {
        s->failure=IDE_PROVIDER_PROTOCOL;return -1;
    }
    if(reply.has_error) {s->failure=IDE_PROVIDER_REMOTE;return -1;}
    if(!reply.has_done || (!reply.has_content && !reply.done)) {
        s->failure=IDE_PROVIDER_PROTOCOL;return -1;
    }
    if(reply.has_content && reply.content_len &&
        s->sink(IDE_PROVIDER_CONTENT,(ide_provider_text){s->content,reply.content_len},s->arg)) {
        s->failure=IDE_PROVIDER_SINK;return -1;
    }
    if(ide_cancelled(s->cancel)) {s->failure=IDE_PROVIDER_CANCELLED;return -1;}
    if(reply.truncated) {s->failure=IDE_PROVIDER_REMOTE;return -1;}
    s->done=reply.done;
    if(reply.done) s->usage=reply.usage;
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
    libai_ollama_generation_options options,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    if(!(libai_ollama_config_capabilities(cfg) & LIBAI_CAP_CHAT)) return IDE_PROVIDER_INVALID;
    ide_provider_result result=IDE_PROVIDER_MEMORY;
    ide_ollama_message *messages=malloc(request->count*sizeof *messages);
    char *body=NULL,*content=NULL,*error=NULL;
    response r={NULL,0};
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
    if(libai_ollama_request_options(model,messages,request->count,streaming,options,NULL,0,&body_len)) {
        result=IDE_PROVIDER_INVALID;goto done;
    }
    body=malloc(body_len+1u);
    if(!body) goto done;
    if(libai_ollama_request_options(model,messages,request->count,streaming,options,body,body_len+1u,&len) ||
        len!=body_len) {result=IDE_PROVIDER_INVALID;goto done;}
    r.data=malloc(IDE_JSON_MAX_BYTES);
    tokens=malloc(1024u*sizeof *tokens);
    content=malloc(IDE_JSON_MAX_BYTES+1u);
    error=malloc(IDE_JSON_MAX_BYTES+1u);
    if(!r.data || !tokens || !content || !error) goto done;
    if(streaming) {
        stream_state s={0};
        s.tokens=tokens; s.content=content; s.error=error; s.sink=sink; s.arg=arg; s.cancel=request->cancel;
        ide_ndjson_init(&s.framing,r.data,IDE_JSON_MAX_BYTES);
        ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,IDE_JSON_MAX_BYTES,
            stream_receive,&s,&status,request->cancel);
        result=http_result(rc,status,request);
        if(rc==IDE_HTTP_SINK && s.failure!=IDE_PROVIDER_OK) result=s.failure;
        if(result!=IDE_PROVIDER_OK) goto done;
        if(ide_ndjson_finish(&s.framing) || !s.done) {result=IDE_PROVIDER_PROTOCOL;goto done;}
        if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
        if(sink(IDE_PROVIDER_DONE,(ide_provider_text){NULL,0},arg)) result=IDE_PROVIDER_SINK;
        if(result==IDE_PROVIDER_OK && request->usage) *request->usage=s.usage;
        goto done;
    }
    ide_http_result rc=ide_http_request_cancel(cfg->chat_url,body,len,cfg->timeout_ms,IDE_JSON_MAX_BYTES,
        collect,&r,&status,request->cancel);
    result=http_result(rc,status,request);
    if(result!=IDE_PROVIDER_OK) goto done;
    if(ide_ollama_decode(r.data,r.len,tokens,1024,content,IDE_JSON_MAX_BYTES+1u,
        error,IDE_JSON_MAX_BYTES+1u,&reply)) {result=IDE_PROVIDER_PROTOCOL;goto done;}
    if(reply.has_error || reply.truncated) {result=IDE_PROVIDER_REMOTE;goto done;}
    if(!reply.has_content || !reply.has_done || !reply.done) {result=IDE_PROVIDER_PROTOCOL;goto done;}
    if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    if(sink(IDE_PROVIDER_CONTENT,(ide_provider_text){content,reply.content_len},arg)) {
        result=IDE_PROVIDER_SINK;goto done;
    }
    if(ide_cancelled(request->cancel)) {result=IDE_PROVIDER_CANCELLED;goto done;}
    if(sink(IDE_PROVIDER_DONE,(ide_provider_text){NULL,0},arg)) result=IDE_PROVIDER_SINK;
    if(result==IDE_PROVIDER_OK && request->usage) *request->usage=reply.usage;
done:
    free(error); free(content); free(tokens); free(r.data); free(body); free(messages);
    return ide_cancelled(request->cancel)?IDE_PROVIDER_CANCELLED:result;
}
static ide_provider_result chat(void *ctx,const ide_provider_request *request,
    ide_provider_sink sink,void *arg)
{
    return chat_with_options(ctx,(libai_ollama_generation_options){0},request,sink,arg);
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
    return chat_with_options(&cfg->transport,cfg->generation,request,sink,arg);
}
ide_provider ide_ollama_provider(ide_ollama_config *cfg)
{
    return (ide_provider){cfg,models,chat,chat};
}
ide_provider libai_ollama_provider_generation(libai_ollama_generation_config *cfg)
{
    return (ide_provider){cfg,generation_models,generation_chat,generation_chat};
}
