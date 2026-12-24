/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_tags.h"
#include "http.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"line %d\n",__LINE__);return 1;} } while(0)
typedef struct { int count, reject; } state;
static int sink(ide_provider_event e,ide_provider_text t,void *arg)
{
    state *s=arg;
    if(s->count==0) {
        if(e!=IDE_PROVIDER_CONTENT || t.len!=3 || memcmp(t.data,"a\0b",3)) return -1;
    } else if(s->count!=1 || e!=IDE_PROVIDER_DONE || t.len) return -1;
    ++s->count;
    return s->reject;
}
int main(int argc,char **argv)
{
    CHECK(argc==2);
    char url[512];
    int n=snprintf(url,sizeof url,"%s/api/chat",argv[1]);
    CHECK(n>0 && (size_t)n<sizeof url);
    CHECK(ide_http_init()==0);
    ide_ollama_config cfg={NULL,5000,url};
    ide_provider p=ide_ollama_provider(&cfg);
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request req={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,.count=1};
    ide_provider_error err={0};
    req.error=&err;
    state s={0,0};
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_OK && s.count==2);
    s=(state){0,1};
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_SINK && s.count==1);
    s=(state){0,0};
    n=snprintf(url,sizeof url,"%s/incomplete",argv[1]);
    CHECK(n>0 && (size_t)n<sizeof url);
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_PROTOCOL && !s.count);
    n=snprintf(url,sizeof url,"%s/missing",argv[1]);
    CHECK(n>0 && (size_t)n<sizeof url);
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_HTTP_STATUS && !s.count);
    CHECK(err.code==IDE_PROVIDER_HTTP_STATUS && err.http_status==400);
    cfg.chat_url=NULL;
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_INVALID && !s.count);
    CHECK(err.code==IDE_PROVIDER_INVALID && !err.http_status);
    n=snprintf(url,sizeof url,"%s/api/chat-options",argv[1]);
    CHECK(n>0 && (size_t)n<sizeof url);
    libai_ollama_generation_config generation={{NULL,5000,url},{32768,4096}};
    ide_provider explicit=libai_ollama_provider_generation(&generation);
    for(int stream=0;stream<=1;++stream) {
        req.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
        s=(state){0,0};
        CHECK(ide_provider_execute(&explicit,&req,sink,&s)==IDE_PROVIDER_OK && s.count==2);
    }
    generation.transport.chat_url=NULL;
    s=(state){0,0};
    CHECK(ide_provider_execute(&explicit,&req,sink,&s)==IDE_PROVIDER_INVALID && !s.count);
    ide_http_cleanup();
    return 0;
}
