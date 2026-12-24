/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_tags.h"
#include "http.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d\n",__LINE__);return 1;}}while(0)
typedef struct {int count,done,reject; ide_cancel *cancel;} state;
static int sink(ide_provider_event e,ide_provider_text t,void *arg)
{
    state *s=arg;
    if(e==IDE_PROVIDER_DONE) {
        if(t.len || s->done) return -1;
        s->done=1;return 0;
    }
    if(e!=IDE_PROVIDER_CONTENT || s->done) return -1;
    if(s->count==0) {
        if(t.len!=3 || memcmp(t.data,"a\0b",3)) return -1;
    } else if(s->count!=1 || t.len!=1 || memcmp(t.data,"c",1)) return -1;
    ++s->count;
    if(s->cancel) ide_cancel_request(s->cancel);
    return s->reject;
}
int main(int argc,char **argv)
{
    CHECK(argc==2 && !ide_http_init());
    char url[512];
    ide_ollama_config cfg={NULL,5000,url};
    ide_provider p=ide_ollama_provider(&cfg);
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request req={.operation=IDE_PROVIDER_STREAM,.model={"abc",3},.messages=&msg,.count=1};
    ide_provider_error err={0};
    req.error=&err;
    const ide_provider_result expected[]={IDE_PROVIDER_OK,IDE_PROVIDER_PROTOCOL,
        IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_REMOTE,
        IDE_PROVIDER_HTTP_STATUS,IDE_PROVIDER_SINK};
    const char *cases[]={"ok","missing","trailing","truncated","error","http","ok"};
    for(size_t i=0;i<sizeof cases/sizeof cases[0];++i) {
        int n=snprintf(url,sizeof url,"%s/stream-%s",argv[1],cases[i]);
        CHECK(n>0 && (size_t)n<sizeof url);
        state s={.reject=i==6};
        CHECK(ide_provider_execute(&p,&req,sink,&s)==expected[i]);
        CHECK(err.code==expected[i] && err.http_status==(i==5?500:0));
        CHECK(s.done==(i==0));
        CHECK(s.count==(i==0?2:i==5?0:1));
    }
    ide_cancel cancel;
    ide_cancel_init(&cancel);
    req.cancel=&cancel;
    CHECK(snprintf(url,sizeof url,"%s/stream-ok",argv[1])>0);
    state s={0,0,0,&cancel};
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_CANCELLED);
    CHECK(s.count==1 && !s.done);
    s.count=0;
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_CANCELLED);
    CHECK(!s.count && !s.done);
    CHECK(err.code==IDE_PROVIDER_CANCELLED && !err.http_status);
    ide_http_cleanup();
    return 0;
}
