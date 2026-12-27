/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_request.h"
#include "json.h"
#include <stdio.h>
#include <limits.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"failure line %d\n",__LINE__); return 1; } } while(0)
int main(void)
{
    char out[512]; size_t n, count;
    ide_json_token t[64];
    ide_ollama_text model={"local",5};
    ide_ollama_message m[]={
        {IDE_OLLAMA_SYSTEM,{"",0}},
        {IDE_OLLAMA_USER,{"a\"\\\n\0\xc3\xa9",7}},
        {IDE_OLLAMA_ASSISTANT,{"ok",2}}
    };
    const char expected[]="{\"model\":\"local\",\"messages\":[{\"role\":\"system\",\"content\":\"\"},{\"role\":\"user\",\"content\":\"a\\\"\\\\\\u000a\\u0000\xc3\xa9\"},{\"role\":\"assistant\",\"content\":\"ok\"}],\"stream\":true}";
    CHECK(!ide_ollama_request(model,m,3,1,out,sizeof out,&n));
    CHECK(n==strlen(expected) && !strcmp(out,expected));
    CHECK(!ide_json_parse(out,n,t,64,&count));
    CHECK(!ide_ollama_request(model,m,3,1,out,n+1,&count));
    CHECK(ide_ollama_request(model,m,3,1,out,n,&count)==-1 && count==0);
    CHECK(!ide_ollama_request(model,m,3,0,out,sizeof out,&n));
    CHECK(strstr(out,"\"stream\":false}")!=NULL);
    CHECK(ide_ollama_request(model,m,3,2,out,sizeof out,&n)==-1);
    CHECK(ide_ollama_request(model,m,0,1,out,sizeof out,&n)==-1);
    CHECK(ide_ollama_request(model,m,1025,1,out,sizeof out,&n)==-1);
    m[0].role=(ide_ollama_role)99;
    CHECK(ide_ollama_request(model,m,3,1,out,sizeof out,&n)==-1);
    m[0].role=IDE_OLLAMA_SYSTEM;
    const char *bad[]={"\xc0\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xe2\x82"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];++i) {
        m[0].content=(ide_ollama_text){bad[i],strlen(bad[i])};
        CHECK(ide_ollama_request(model,m,3,1,out,sizeof out,&n)==-1 && n==0);
    }
    m[0].content=(ide_ollama_text){"\xf0\x9f\x98\x80",4};
    CHECK(!ide_ollama_request(model,m,3,1,out,sizeof out,&n));
    CHECK(!ide_json_parse(out,n,t,64,&count));
    char ordinary[512];
    size_t ordinary_len;
    CHECK(!ide_ollama_request(model,m,3,1,ordinary,sizeof ordinary,&ordinary_len));
    CHECK(!libai_ollama_request_options(model,m,3,1,(libai_ollama_generation_options){0},out,sizeof out,&n));
    CHECK(n==ordinary_len && !memcmp(out,ordinary,n+1));
    const libai_ollama_generation_options opts[]={{32768,0},{0,4096},{32768,4096}};
    const char *suffixes[]={"\"options\":{\"num_ctx\":32768}}",
        "\"options\":{\"num_predict\":4096}}",
        "\"options\":{\"num_ctx\":32768,\"num_predict\":4096}}"};
    for(size_t i=0;i<sizeof opts/sizeof *opts;++i)
        for(int stream=0;stream<=1;++stream) {
            CHECK(!libai_ollama_request_options(model,m,3,stream,opts[i],out,sizeof out,&n));
            CHECK(n==strlen(out) && strstr(out,suffixes[i]));
            CHECK(!libai_ollama_request_options(model,m,3,stream,opts[i],NULL,0,&count) && count==n);
            CHECK(!ide_json_parse(out,n,t,64,&count));
            CHECK(!libai_ollama_request_options(model,m,3,stream,opts[i],out,n+1,&count) && count==n);
            CHECK(libai_ollama_request_options(model,m,3,stream,opts[i],out,n,&count)==-1 && !count);
        }
    CHECK(libai_ollama_request_options(model,m,3,1,
        (libai_ollama_generation_options){(size_t)INT_MAX+1u,0},out,sizeof out,&n)==-1 && !n);
    CHECK(libai_ollama_request_options(model,m,3,1,opts[0],out,sizeof out,NULL)==-1);
    return 0;
}
