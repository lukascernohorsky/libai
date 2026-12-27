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
    CHECK(!ide_chat_request(model,m,3,1,NULL,0,&l) && l==n);
    CHECK(ide_chat_request(model,m,3,1,NULL,1,&l)==-1 && !l);
    CHECK(ide_chat_request(model,m,3,1,out,0,&l)==-1 && !l);
    CHECK(!ide_json_parse(out,n,t,64,&tokens));
    CHECK(!libai_llama_request_options(model,m,3,1,
        (libai_llama_generation_options){0},legacy,sizeof legacy,&l));
    CHECK(n==l && !memcmp(out,legacy,n+1));
    for (int stream=0;stream<=1;++stream) {
        const libai_llama_generation_options options={4096};
        CHECK(!libai_llama_request_options(model,m,3,stream,options,legacy,sizeof legacy,&l));
        CHECK(l==strlen(legacy) && strstr(legacy,"\"max_tokens\":4096}"));
        CHECK(!libai_llama_request_options(model,m,3,stream,options,NULL,0,&tokens) && tokens==l);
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
    CHECK(ide_chat_request((ide_chat_text){"\xc0\x80",2},m,3,1,NULL,0,&n)==-1 && !n);
    CHECK(ide_chat_request(model,m,3,2,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request(model,m,1025,1,out,sizeof out,&n)==-1 && n==0);
    CHECK(ide_chat_request(model,NULL,3,1,out,sizeof out,&n)==-1 && n==0);
    m[1].content=(ide_chat_text){NULL,1};
    CHECK(ide_chat_request(model,m,3,1,out,sizeof out,&n)==-1 && n==0);
    m[1].content=(ide_chat_text){"\xed\xa0\x80",3};
    CHECK(ide_chat_request(model,m,3,1,out,sizeof out,&n)==-1 && n==0);
    /* The precise wire length includes escaping, punctuation, and options.
     * Exercise both sides of the actual 1 MiB boundary with a small raw
     * prompt composed largely of six-byte JSON control escapes. */
    ide_chat_message bound={IDE_CHAT_USER,{NULL,0}};
    size_t empty;
    CHECK(!ide_chat_request(model,&bound,1,1,NULL,0,&empty));
    const size_t budget=IDE_JSON_MAX_BYTES-empty;
    const size_t controls=budget/6, tail=budget%6;
    char *edge=malloc(controls+tail+1u);
    char *wire=malloc(IDE_JSON_MAX_BYTES+1u);
    CHECK(edge && wire);
    memset(edge,'\0',controls); memset(edge+controls,'a',tail+1u);
    bound.content=(ide_chat_text){edge,controls+tail};
    CHECK(!ide_chat_request(model,&bound,1,1,NULL,0,&n) && n==IDE_JSON_MAX_BYTES);
    CHECK(!ide_chat_request(model,&bound,1,1,wire,n+1,&l) && l==n && wire[l]=='\0');
    CHECK(ide_chat_request(model,&bound,1,1,wire,n,&l)==-1 && !l);
    CHECK(libai_llama_request_options(model,&bound,1,1,(libai_llama_generation_options){1},
        NULL,0,&l)==-1 && !l);
    CHECK(libai_ollama_request_options(model,&bound,1,1,(libai_ollama_generation_options){1,1},
        NULL,0,&l)==-1 && !l);
    ++bound.content.len;
    CHECK(ide_chat_request(model,&bound,1,1,NULL,0,&l)==-1 && !l);
    CHECK(ide_chat_request(model,&bound,1,1,wire,IDE_JSON_MAX_BYTES+1u,&l)==-1 && !l);
    free(wire); free(edge);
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
