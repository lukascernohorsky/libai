/* SPDX-License-Identifier: Apache-2.0 */
#include "llama_provider.h"
#include "http.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "json.h"
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
typedef struct {int count,done,reject,models;ide_cancel *cancel;} state;
static int sink(ide_provider_event e,ide_provider_text t,void *arg)
{
    state *s=arg;
    if(e==IDE_PROVIDER_DONE) {
        if(s->models || t.len || s->done) return -1;
        s->done=1;return 0;
    }
    if(s->done) return -1;
    if(s->models) {
        if(e!=IDE_PROVIDER_MODEL || t.len!=3 || s->count>1 ||
            memcmp(t.data,s->count?"def":"abc",3)) return -1;
    } else if(e!=IDE_PROVIDER_CONTENT || s->count>1 ||
        (s->count?(t.len!=1 || memcmp(t.data,"c",1)):
        (t.len!=3 || memcmp(t.data,"a\0b",3)))) return -1;
    ++s->count;
    if(s->cancel) ide_cancel_request(s->cancel);
    return s->reject;
}
int main(int argc,char **argv)
{
    CHECK(argc==2 && !ide_http_init());
    char url[512];
    CHECK(strlen(argv[1])<400);
    ide_llama_config cfg={url,5000,url};
    ide_provider p=ide_llama_provider(&cfg);
    ide_provider_error err={0};
    ide_provider_request q={.operation=IDE_PROVIDER_MODELS,.error=&err};
    state s={.models=1};
    snprintf(url,sizeof url,"%s/v1/models",argv[1]);
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_OK && s.count==2);
    snprintf(url,sizeof url,"%s/bad-models",argv[1]);
    s=(state){.models=1};
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_PROTOCOL && !s.count);
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    q=(ide_provider_request){.operation=IDE_PROVIDER_CHAT,.model={"abc",3},
        .messages=&msg,.count=1,.error=&err};
    snprintf(url,sizeof url,"%s/llama-chat",argv[1]);
    s=(state){0};
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_OK && s.count==1 && s.done);
    q.operation=IDE_PROVIDER_STREAM;
    const char *cases[]={"ok","missing","early","trailing","length","error","http","ok"};
    const ide_provider_result expected[]={IDE_PROVIDER_OK,IDE_PROVIDER_PROTOCOL,
        IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_REMOTE,IDE_PROVIDER_REMOTE,
        IDE_PROVIDER_HTTP_STATUS,IDE_PROVIDER_SINK};
    const int counts[]={2,2,1,2,2,1,0,1};
    for(size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        snprintf(url,sizeof url,"%s/llama-%s",argv[1],cases[i]);
        s=(state){.reject=i==7};
        CHECK(ide_provider_execute(&p,&q,sink,&s)==expected[i]);
        CHECK(err.code==expected[i] && err.http_status==(i==6?500:0));
        CHECK(s.done==(i==0) && s.count==counts[i]);
    }
    /* A provider gateway may emit a single UTF-8 BOM before its first SSE
     * field; do not silently lose that first content chunk. */
    snprintf(url,sizeof url,"%s/llama-bom",argv[1]);
    s=(state){0};
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_OK && s.count==2 && s.done);
    /* Compatible providers may report usage across the completion and a later
     * usage-only chunk. Omitted fields retain the latest measured value. */
    const char *usage_cases[]={"output","input","both"};
    const size_t inputs[]={42,0,50},outputs[]={7,2,0};
    libai_token_usage usage;
    q.usage=&usage;
    for(size_t i=0;i<sizeof usage_cases/sizeof *usage_cases;++i) {
        snprintf(url,sizeof url,"%s/llama-usage-%s",argv[1],usage_cases[i]);
        usage=(libai_token_usage){99,99,3};
        s=(state){0};
        CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_OK && s.count==2 && s.done);
        CHECK(usage.known==(LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT));
        CHECK(usage.input==inputs[i] && usage.output==outputs[i]);
    }
    /* Base request fits exactly but the requested usage suffix does not.
     * No HTTP call or completion event is allowed for that request. */
    const ide_chat_text model={"abc",3};
    ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
    size_t base_size;
    CHECK(!ide_chat_request(model,&empty,1,1,NULL,0,&base_size));
    char *near=malloc(IDE_JSON_MAX_BYTES-base_size);
    CHECK(near!=NULL);
    memset(near,'x',IDE_JSON_MAX_BYTES-base_size);
    msg.content=(ide_provider_text){near,IDE_JSON_MAX_BYTES-base_size};
    s=(state){0};
    snprintf(url,sizeof url,"%s/llama-ok",argv[1]);
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_LIMIT && !s.count && !s.done);
    CHECK(err.code==IDE_PROVIDER_LIMIT && !err.http_status && !usage.known);
    free(near); msg.content=(ide_provider_text){"hi",2};
    q.usage=NULL;
    ide_cancel cancel;
    ide_cancel_init(&cancel);
    q.cancel=&cancel;
    snprintf(url,sizeof url,"%s/llama-ok",argv[1]);
    s=(state){.cancel=&cancel};
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_CANCELLED && s.count==1 && !s.done);
    s=(state){0};
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_CANCELLED && !s.count);
    q.cancel=NULL;
    cfg.timeout_ms=100;
    snprintf(url,sizeof url,"%s/llama-slow",argv[1]);
    CHECK(ide_provider_execute(&p,&q,sink,&s)==IDE_PROVIDER_TIMEOUT && !s.done);
    /* Opt-in output limits preserve model discovery and both completion modes. */
    libai_llama_generation_config generation={{url,5000,url},{4096}};
    ide_provider explicit=libai_llama_provider_generation(&generation);
    snprintf(url,sizeof url,"%s/v1/models",argv[1]);
    ide_provider_request list={.operation=IDE_PROVIDER_MODELS};
    s=(state){.models=1};
    CHECK(ide_provider_execute(&explicit,&list,sink,&s)==IDE_PROVIDER_OK && s.count==2);
    snprintf(url,sizeof url,"%s/llama-options",argv[1]);
    q.usage=&usage;
    for(int stream=0;stream<=1;++stream) {
        q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
        s=(state){0};
        CHECK(ide_provider_execute(&explicit,&q,sink,&s)==IDE_PROVIDER_OK);
        CHECK(s.count==(stream?2:1) && s.done);
        CHECK(usage.known==(LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT) && usage.input==42 && usage.output==7);
    }
    generation.transport.chat_url=NULL;
    s=(state){0};
    CHECK(ide_provider_execute(&explicit,&q,sink,&s)==IDE_PROVIDER_INVALID && !s.count);
    ide_http_cleanup();
    return 0;
}
