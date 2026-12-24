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
    if(e!=IDE_PROVIDER_MODEL || t.len!=3 || memcmp(t.data,"abc",3)) return -1;
    ++s->count;
    return s->reject;
}
int main(int argc,char **argv)
{
    state s={0,0};
    const char *good="{\"models\":[{\"name\":\"a\\u0062c\",\"size\":12}]}";
    CHECK(ide_ollama_tags_decode(good,strlen(good),sink,&s)==IDE_PROVIDER_OK && s.count==1);
    const char *bad[]={"{\"models\":[{\"name\":\"abc\"},{}]}",
        "{\"models\":[],\"mo\\u0064els\":[]}", "{\"models\":[{\"name\":\"a\\u0000c\"}]}",
        "{\"models\":[],\"error\":\"bad\"}", "{\"models\":{}}", "{}"};
    for(size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        s.count=0;
        CHECK(ide_ollama_tags_decode(bad[i],strlen(bad[i]),sink,&s)==(i==3?IDE_PROVIDER_REMOTE:IDE_PROVIDER_PROTOCOL) && !s.count);
    }
    CHECK(ide_ollama_tags_decode("{\"models\":[]}",13,sink,&s)==IDE_PROVIDER_OK && !s.count);
    s.reject=1;
    CHECK(ide_ollama_tags_decode(good,strlen(good),sink,&s)==IDE_PROVIDER_SINK);
    CHECK(argc==2);
    char url[512];
    int n=snprintf(url,sizeof url,"%s/api/tags",argv[1]);
    CHECK(n>0 && (size_t)n<sizeof url);
    CHECK(ide_http_init()==0);
    ide_ollama_config cfg={url,5000,NULL};
    ide_provider p=ide_ollama_provider(&cfg);
    ide_provider_request req={0};
    s=(state){0,0};
    ide_provider_result rc=ide_provider_execute(&p,&req,sink,&s);
    CHECK(rc==IDE_PROVIDER_OK && s.count==1);
    libai_ollama_generation_config generation={cfg,{32768,4096}};
    p=libai_ollama_provider_generation(&generation);
    s=(state){0,0};
    CHECK(ide_provider_execute(&p,&req,sink,&s)==IDE_PROVIDER_OK && s.count==1);
    ide_http_cleanup();
    return 0;
}
