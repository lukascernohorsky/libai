/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "llama_json.h"
#include "ollama_json.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"completion_cache_details:%d: %s\n",__LINE__,#x);return 1;}}while(0)
#define OLLAMA(fields) "{\"message\":{\"role\":\"assistant\",\"content\":\"ok\"},\"done\":true," fields "}"
#define LLAMA(fields) "{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"ok\"},\"finish_reason\":\"stop\"}],\"usage\":{" fields "}}"
static int clear(libai_completion_details d)
{
    return !d.usage.known && !d.usage.input && !d.usage.output && !d.cached_input_known && !d.cached_input;
}
static int offline(void)
{
    ide_json_token tokens[1024]; char text[64],err[64]; ide_llama_reply l;ide_ollama_reply o;int metadata;
    static const struct {const char *native,*compatible;unsigned input_known,cache_known;size_t input,cached;} cases[]={
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7,\"prompt_eval_cached_count\":30"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":30}"),1,1,42,30},
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7,\"prompt_eval_cached_count\":0"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":0}"),1,1,42,0},
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7,\"prompt_eval_cached_count\":42"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":42}"),1,1,42,42},
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7"),1,0,42,0},
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7,\"prompt_eval_cached_count\":null"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":null"),1,0,42,0},
        {OLLAMA("\"prompt_eval_count\":0,\"eval_count\":7,\"prompt_eval_cached_count\":0"),LLAMA("\"prompt_tokens\":0,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":0}"),1,1,0,0},
        {OLLAMA("\"eval_count\":7,\"prompt_eval_cached_count\":30"),LLAMA("\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":30}"),0,1,0,30},
        {OLLAMA("\"prompt_eval_count\":42,\"eval_count\":7,\"prompt_eval_cached_count\":null"),LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":null,\"irrelevant\":0}"),1,0,42,0}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;++i) for(int p=0;p<2;++p) {
        libai_completion_details d={{99,88,3},77,1};const char *s=p?cases[i].compatible:cases[i].native;
        int rc=p?libai_llama_decode_detailed_frame(s,strlen(s),0,tokens,1024,text,sizeof text,&l,&metadata,&d):
            libai_ollama_decode_detailed_frame(s,strlen(s),tokens,1024,text,sizeof text,err,sizeof err,&o,&metadata,&d);
        CHECK(!rc && d.usage.known==(cases[i].input_known?3u:LIBAI_USAGE_OUTPUT) && d.usage.input==cases[i].input && d.usage.output==7);
        CHECK(d.cached_input_known==cases[i].cache_known && d.cached_input==cases[i].cached);
        size_t uncached=99;int known=cases[i].input_known && cases[i].cache_known;
        CHECK(libai_completion_uncached_input(&d,&uncached)==(known?0:-1));
        CHECK(uncached==(known?cases[i].input-cases[i].cached:0));
    }
    static const char *bad_native[]={
        OLLAMA("\"prompt_eval_count\":42,\"prompt_eval_cached_count\":43"),OLLAMA("\"prompt_eval_cached_count\":-1"),
        OLLAMA("\"prompt_eval_cached_count\":1.5"),OLLAMA("\"prompt_eval_cached_count\":\"30\""),OLLAMA("\"prompt_eval_cached_count\":{}"),
        OLLAMA("\"prompt_eval_cached_count\":184467440737095516160"),OLLAMA("\"prompt_eval_cached_count\":1,\"prompt_eval_cached_\\u0063ount\":2")};
    static const char *bad_compatible[]={
        LLAMA("\"prompt_tokens\":42,\"prompt_tokens_details\":{\"cached_tokens\":43}"),LLAMA("\"prompt_tokens_details\":{\"cached_tokens\":-1}"),
        LLAMA("\"prompt_tokens_details\":{\"cached_tokens\":1.5}"),LLAMA("\"prompt_tokens_details\":{\"cached_tokens\":\"30\"}"),
        LLAMA("\"prompt_tokens_details\":[]"),LLAMA("\"prompt_tokens_details\":{\"cached_tokens\":184467440737095516160}"),
        LLAMA("\"prompt_tokens_details\":{\"cached_tokens\":1,\"cached_\\u0074okens\":2}")};
    for(size_t i=0;i<sizeof bad_native/sizeof *bad_native;++i) {
        libai_completion_details d={{99,88,3},77,1};const char *s=bad_native[i];
        CHECK(libai_ollama_decode_detailed_frame(s,strlen(s),tokens,1024,text,sizeof text,err,sizeof err,&o,&metadata,&d) && clear(d));
        s=bad_compatible[i];d=(libai_completion_details){{99,88,3},77,1};
        CHECK(libai_llama_decode_detailed_frame(s,strlen(s),0,tokens,1024,text,sizeof text,&l,&metadata,&d) && clear(d));
        /* Legacy callers still ignore optional malformed cache metadata,
         * retaining the existing duplicate-key rejection. */
        if(i<6) {
            CHECK(!ide_ollama_decode(bad_native[i],strlen(bad_native[i]),tokens,1024,text,sizeof text,err,sizeof err,&o));
            CHECK(!ide_llama_decode(s,strlen(s),0,tokens,1024,text,sizeof text,&l));
        }
    }
    const char cache_tail[]="{\"choices\":[],\"usage\":{\"prompt_tokens_details\":{\"cached_tokens\":0}}}";
    libai_completion_details d={0};
    CHECK(!libai_llama_decode_detailed_frame(cache_tail,sizeof cache_tail-1u,1,tokens,1024,text,sizeof text,&l,&metadata,&d));
    CHECK(l.usage_only && !d.usage.known && d.cached_input_known && !d.cached_input);
    CHECK(ide_llama_decode(cache_tail,sizeof cache_tail-1u,1,tokens,1024,text,sizeof text,&l));
    const char measured[]=LLAMA("\"prompt_tokens\":42,\"completion_tokens\":7,\"prompt_tokens_details\":{\"cached_tokens\":30}");
    CHECK(!libai_llama_decode_detailed_frame(measured,sizeof measured-1u,0,tokens,1024,text,sizeof text,&l,&metadata,&d) && d.cached_input_known);
    d=(libai_completion_details){{42,7,3},43,1};size_t uncached=99;
    CHECK(libai_completion_uncached_input(&d,&uncached)==-1 && !uncached);
    CHECK(libai_completion_uncached_input(NULL,&uncached)==-1 && !uncached);
    CHECK(libai_completion_uncached_input(&d,NULL)==-1);
    return 0;
}
typedef struct {char text[128];size_t bytes,contents,done;ide_cancel *cancel;int reject;const libai_completion_details *unpublished;const libai_token_usage *unpublished_usage;int cancel_done;} state;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    state *s=arg;
    if(s->unpublished && !clear(*s->unpublished)) return -1;
    if(s->unpublished_usage && (s->unpublished_usage->known || s->unpublished_usage->input || s->unpublished_usage->output)) return -1;
    if(event==IDE_PROVIDER_DONE) {s->done++;if(s->cancel && s->cancel_done) ide_cancel_request(s->cancel);return s->reject==2;}
    if(event!=IDE_PROVIDER_CONTENT || text.len>sizeof s->text-s->bytes) return -1;
    memcpy(s->text+s->bytes,text.data,text.len);s->bytes+=text.len;s->contents++;
    if(s->cancel && !s->cancel_done) ide_cancel_request(s->cancel);
    return s->reject==1;
}
static int network(const char *base)
{
    char url[512];CHECK(ide_http_init()==0);
    libai_ollama_stop_config ollama={{{NULL,5000,url},{0},{0},LIBAI_RESPONSE_TEXT},{0}};
    libai_llama_stop_config llama={{{NULL,5000,url},{0},{0},LIBAI_RESPONSE_TEXT},{0}};
    const char *names[]={"ollama","llama"};
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_error error;libai_token_usage usage;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,.count=1,.error=&error,.usage=&usage};
    libai_completion_details details;
    #define EXEC(p) ((p)?libai_llama_execute_detailed(&llama,&q,&details,sink,&s):libai_ollama_execute_detailed(&ollama,&q,&details,sink,&s))
    for(int p=0;p<2;++p) for(int json=0;json<2;++json) for(int stream=0;stream<2;++stream) {
        q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
        ollama.base.format=llama.base.format=json?LIBAI_RESPONSE_JSON_OBJECT:LIBAI_RESPONSE_TEXT;
        const char *kind=stream?"stream":"chat",*mode=json?"json":"text";
        static const struct {const char *name;ide_provider_result result;unsigned input_known,cache_known;size_t cached;int compatible_only,stream_only;} cases[]={
            {"warm",IDE_PROVIDER_OK,1,1,30,0,0},{"cold",IDE_PROVIDER_OK,1,1,0,0,0},
            {"all",IDE_PROVIDER_OK,1,1,42,0,0},{"missing",IDE_PROVIDER_OK,1,0,0,0,0},
            {"null",IDE_PROVIDER_OK,1,0,0,0,0},{"cache-only",IDE_PROVIDER_OK,0,1,30,0,0},
            {"excess",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},{"negative",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},
            {"fraction",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},{"string",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},
            {"overflow",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},{"malformed",IDE_PROVIDER_PROTOCOL,0,0,0,0,0},
            {"rejected",IDE_PROVIDER_HTTP_STATUS,0,0,0,0,0},{"truncated",IDE_PROVIDER_REMOTE,0,0,0,0,0},{"remote",IDE_PROVIDER_REMOTE,0,0,0,0,0},
            {"early-cache",IDE_PROVIDER_OK,1,0,0,0,1},{"cache-tail",IDE_PROVIDER_OK,1,1,0,1,1},
            {"split",IDE_PROVIDER_OK,1,1,30,1,1},{"contradict",IDE_PROVIDER_PROTOCOL,0,0,0,1,1}};
        for(size_t i=0;i<sizeof cases/sizeof *cases;++i) {
            if((cases[i].compatible_only && !p) || (cases[i].stream_only && !stream) || (p && !strcmp(cases[i].name,"early-cache"))) continue;
            CHECK(snprintf(url,sizeof url,"%s/cache-%s-%s-%s-%s",base,names[p],kind,mode,cases[i].name)>0);
            details=(libai_completion_details){{99,88,3},77,1};usage=(libai_token_usage){99,88,3};error=(ide_provider_error){IDE_PROVIDER_FAILED,999};
            q.usage=(i%2)?NULL:&usage;state s={.unpublished=&details};ide_provider_result got=EXEC(p);
            if(got!=cases[i].result) fprintf(stderr,"%s/%s/%s/%s got %d expected %d HTTP %ld\n",names[p],kind,mode,cases[i].name,got,cases[i].result,error.http_status);
            CHECK(got==cases[i].result && error.code==got && error.http_status==(got==IDE_PROVIDER_HTTP_STATUS?422:0));
            if(got==IDE_PROVIDER_OK) {
                const char *expected=json?"{\"a\":1}":"visible";
                CHECK(s.contents==(stream&&!json?2u:1u) && s.done==1 && s.bytes==strlen(expected) && !memcmp(s.text,expected,s.bytes));
                CHECK(details.usage.known==(cases[i].input_known?3u:LIBAI_USAGE_OUTPUT) && details.usage.input==(cases[i].input_known?42u:0u) && details.usage.output==7);
                CHECK(details.cached_input_known==cases[i].cache_known && details.cached_input==cases[i].cached);
                size_t uncached=99;int known=cases[i].input_known && cases[i].cache_known;
                CHECK(libai_completion_uncached_input(&details,&uncached)==(known?0:-1) && uncached==(known?42u-cases[i].cached:0));
                if(q.usage) CHECK(usage.known==details.usage.known && usage.input==details.usage.input && usage.output==details.usage.output);
            } else {
                CHECK(!s.done && clear(details));if(q.usage) CHECK(!usage.known && !usage.input && !usage.output);
                if(json || !stream || got==IDE_PROVIDER_HTTP_STATUS) CHECK(!s.contents && !s.bytes);
            }
        }
        /* Failure paths clear the entire unpublished observation. */
        CHECK(snprintf(url,sizeof url,"%s/cache-%s-%s-%s-warm",base,names[p],kind,mode)>0);
        q.usage=&usage;details=(libai_completion_details){{99,88,3},77,1};state s={.reject=1,.unpublished=&details};
        CHECK(EXEC(p)==IDE_PROVIDER_SINK && !s.done && clear(details) && !usage.known);
        s=(state){.reject=2,.unpublished=&details};CHECK(EXEC(p)==IDE_PROVIDER_SINK && s.done==1 && clear(details) && !usage.known);
        ide_cancel cancel;ide_cancel_init(&cancel);q.cancel=&cancel;s=(state){.cancel=&cancel,.unpublished=&details};
        CHECK(EXEC(p)==IDE_PROVIDER_CANCELLED && s.contents==1 && !s.done && clear(details) && !usage.known);
        s=(state){0};CHECK(EXEC(p)==IDE_PROVIDER_CANCELLED && !s.contents && !s.done && clear(details));q.cancel=NULL;
        q.usage=&details.usage;details=(libai_completion_details){{99,88,3},77,1};
        s=(state){.unpublished=&details};
        CHECK(EXEC(p)==IDE_PROVIDER_OK && s.done==1 && details.usage.input==42 && details.cached_input==30);
        ide_cancel_init(&cancel);q.cancel=&cancel;s=(state){.cancel=&cancel,.cancel_done=1,.unpublished=&details};
        CHECK(EXEC(p)==IDE_PROVIDER_CANCELLED && s.done==1 && clear(details));
        q.cancel=NULL;q.usage=&usage;s=(state){.unpublished=&details,.unpublished_usage=&usage};
        CHECK(EXEC(p)==IDE_PROVIDER_OK && s.done==1 && usage.input==42 && details.cached_input==30);
        ide_cancel_init(&cancel);q.cancel=&cancel;s=(state){.cancel=&cancel,.cancel_done=1,.unpublished=&details,.unpublished_usage=&usage};
        CHECK(EXEC(p)==IDE_PROVIDER_CANCELLED && s.done==1 && clear(details) && !usage.known);q.cancel=NULL;
        CHECK(snprintf(url,sizeof url,"%s/cache-%s-%s-%s-unknown",base,names[p],kind,mode)>0);
        details=(libai_completion_details){{99,88,3},77,1};usage=(libai_token_usage){99,88,3};
        s=(state){.unpublished=&details,.unpublished_usage=&usage};
        CHECK(EXEC(p)==IDE_PROVIDER_OK && s.done==1 && clear(details) && !usage.known);
    }
    /* Existing legacy behavior remains: valid totals and malformed optional
     * cache metadata are not affected unless caller explicitly opts in. */
    q.operation=IDE_PROVIDER_CHAT;q.usage=&usage;ollama.base.format=llama.base.format=LIBAI_RESPONSE_TEXT;
    ide_provider providers[]={libai_ollama_provider_stop(&ollama),libai_llama_provider_stop(&llama)};
    for(int p=0;p<2;++p) {
        CHECK(snprintf(url,sizeof url,"%s/cache-%s-chat-text-excess",base,names[p])>0);
        state s={0};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK && s.done && usage.input==42 && usage.output==7);
        CHECK(snprintf(url,sizeof url,"%s/cache-%s-chat-text-warm",base,names[p])>0);
        s=(state){0};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK && s.done && usage.input==42 && usage.output==7);
    }
    state s={0};details=(libai_completion_details){{99,88,3},77,1};
    CHECK(libai_ollama_execute_detailed(NULL,&q,&details,sink,&s)==IDE_PROVIDER_INVALID && clear(details) && !usage.known);
    CHECK(libai_llama_execute_detailed(&llama,&q,NULL,sink,&s)==IDE_PROVIDER_INVALID && !usage.known && !s.contents);
    ide_provider_request list={.operation=IDE_PROVIDER_MODELS,.error=&error};details=(libai_completion_details){{99,88,3},77,1};
    CHECK(libai_llama_execute_detailed(&llama,&list,&details,sink,&s)==IDE_PROVIDER_UNSUPPORTED && clear(details));
    /* Detailed llama stream requests usage even with old output pointer NULL;
     * the automatically appended suffix must still obey the request limit. */
    ide_chat_text model={"abc",3};ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};size_t base_len;
    CHECK(!libai_llama_request_stop(model,&empty,1,1,llama.base.generation,llama.base.sampling,llama.base.format,llama.stop,NULL,0,&base_len));
    size_t room=IDE_JSON_MAX_BYTES-base_len;char *large=malloc(room);CHECK(large);memset(large,'x',room);msg.content=(ide_provider_text){large,room};q.operation=IDE_PROVIDER_STREAM;q.usage=NULL;
    CHECK(libai_llama_execute_detailed(&llama,&q,&details,sink,&s)==IDE_PROVIDER_LIMIT && clear(details) && !s.done);free(large);
    ide_http_cleanup();return 0;
}
int main(int argc,char **argv)
{
    if(offline()) return 1;
    if(argc==1) return 0;
    CHECK(argc==2);return network(argv[1]);
}
