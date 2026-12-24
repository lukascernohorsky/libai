/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_request.h"
#include "ollama_request.h"
#include "json.h"
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failure line %d\n",__LINE__); return 1; } } while (0)
int main(void)
{
    char out[512], legacy[512]; size_t n, l, tokens;
    ide_json_token t[64];
    ide_chat_text model={"local-model",11};
    ide_chat_message m[]={
        {IDE_CHAT_SYSTEM,{"Help",4}},
        {IDE_CHAT_USER,{"a\"\\\n\0\xc3\xa9",7}},
        {IDE_CHAT_ASSISTANT,{"ok",2}}
    };
    const char expected[]="{\"model\":\"local-model\",\"messages\":[{\"role\":\"system\",\"content\":\"Help\"},{\"role\":\"user\",\"content\":\"a\\\"\\\\\\u000a\\u0000\xc3\xa9\"},{\"role\":\"assistant\",\"content\":\"ok\"}],\"stream\":true}";
    CHECK(!ide_chat_request(model,m,3,1,out,sizeof out,&n));
    CHECK(n==strlen(expected) && !strcmp(out,expected));
    CHECK(!ide_json_parse(out,n,t,64,&tokens));
    CHECK(!libai_llama_request_options(model,m,3,1,
        (libai_llama_generation_options){0},legacy,sizeof legacy,&l));
    CHECK(n==l && !memcmp(out,legacy,n+1));
    for (int stream=0;stream<=1;++stream) {
        const libai_llama_generation_options options={4096};
        CHECK(!libai_llama_request_options(model,m,3,stream,options,legacy,sizeof legacy,&l));
        CHECK(l==strlen(legacy) && strstr(legacy,"\"max_tokens\":4096}"));
        CHECK(!ide_json_parse(legacy,l,t,64,&tokens));
        CHECK(!libai_llama_request_options(model,m,3,stream,options,legacy,l+1,&tokens) && tokens==l);
        CHECK(libai_llama_request_options(model,m,3,stream,options,legacy,l,&tokens)==-1 && !tokens);
    }
    CHECK(libai_llama_request_options(model,m,3,1,
        (libai_llama_generation_options){(size_t)INT_MAX+1u},legacy,sizeof legacy,&l)==-1 && !l);
    CHECK(libai_llama_request_options(model,m,3,1,(libai_llama_generation_options){4096},
        legacy,sizeof legacy,NULL)==-1);
    CHECK(!ide_ollama_request(model,m,3,1,legacy,sizeof legacy,&l));
    CHECK(l==n && !memcmp(out,legacy,n+1));
    CHECK(ide_chat_request(model,m,3,1,out,n,&l)==-1 && l==0);
    CHECK(!ide_chat_request(model,m,3,0,out,sizeof out,&n));
    CHECK(strstr(out,"\"stream\":false}")!=NULL);
    CHECK(ide_chat_request((ide_chat_text){"",0},m,3,1,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request((ide_chat_text){"\xc0\x80",2},m,3,1,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request(model,m,3,2,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request(model,m,1025,1,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request(model,NULL,3,1,out,sizeof out,&n)==-1 && n==0);
    m[1].content=(ide_chat_text){NULL,1};
    CHECK(ide_chat_request(model,m,3,1,out,sizeof out,&n)==-1 && n==0);
    m[1].content=(ide_chat_text){"\xed\xa0\x80",3};
    CHECK(ide_chat_request(model,m,3,1,out,sizeof out,&n)==-1 && n==0);
    /* Even with a larger caller buffer, reject JSON over the hard limit. */
    char *big=malloc(IDE_JSON_MAX_BYTES+2u);
    char *input=malloc(IDE_JSON_MAX_BYTES);
    CHECK(big && input);
    memset(input,'a',IDE_JSON_MAX_BYTES);
    m[1].content=(ide_chat_text){input,IDE_JSON_MAX_BYTES};
    int rc=ide_chat_request(model,m,3,1,big,IDE_JSON_MAX_BYTES+2u,&n);
    free(input); free(big);
    CHECK(rc==-1 && n==0);
    return 0;
}
