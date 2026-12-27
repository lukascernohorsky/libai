/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"stop_sequences:%d: %s\n",__LINE__,#x);return 1;} } while(0)
#define CHAT(s) ((ide_chat_text){s,sizeof(s)-1u})
static const ide_chat_text model={"abc",3};
static const ide_chat_message message={IDE_CHAT_USER,{"hi",2}};
static const libai_sampling_options sample={LIBAI_SAMPLING_TEMPERATURE|LIBAI_SAMPLING_SEED,0,0,0,0};
static const ide_chat_text items[]={{"\nEND",4},{"caf\xc3\xa9",5},{"\"\\\t",3},{"!",1}};
static const libai_stop_sequences all_stops={items,4};
static const char wire_stop[]=",\"stop\":[\"\\u000aEND\",\"caf\xc3\xa9\",\"\\\"\\\\\\u0009\",\"!\"]";
static int render(int llama,const ide_chat_message *m,int stream,int options,
    libai_response_format format,libai_stop_sequences stop,char *out,size_t cap,size_t *len)
{
    const libai_sampling_options s=options?sample:(libai_sampling_options){0};
    if(llama) return libai_llama_request_stop(model,m,1,stream,
        (libai_llama_generation_options){options?4096u:0u},s,format,stop,out,cap,len);
    return libai_ollama_request_stop(model,m,1,stream,
        (libai_ollama_generation_options){options?32768u:0u,options?4096u:0u},s,format,stop,out,cap,len);
}
static int legacy(int llama,int stream,int options,libai_response_format format,char *out,size_t cap,size_t *len)
{
    const libai_sampling_options s=options?sample:(libai_sampling_options){0};
    if(llama) return libai_llama_request_format(model,&message,1,stream,
        (libai_llama_generation_options){options?4096u:0u},s,format,out,cap,len);
    return libai_ollama_request_format(model,&message,1,stream,
        (libai_ollama_generation_options){options?32768u:0u,options?4096u:0u},s,format,out,cap,len);
}
static int offline(void)
{
    CHECK(libai_stop_sequences_valid((libai_stop_sequences){NULL,0}));
    CHECK(libai_stop_sequences_valid((libai_stop_sequences){items,0}));
    CHECK(libai_stop_sequences_valid(all_stops));
    CHECK(libai_stop_sequences_valid((libai_stop_sequences){items,1}));
    CHECK(!libai_stop_sequences_valid((libai_stop_sequences){items,5}));
    CHECK(!libai_stop_sequences_valid((libai_stop_sequences){NULL,1}));
    const ide_chat_text invalid[]={CHAT(""),{NULL,1},CHAT("x\0y"),CHAT("\x01"),CHAT("\x7f"),
        CHAT("\xc0\xaf"),CHAT("\xed\xa0\x80"),CHAT("\xf4\x90\x80\x80"),CHAT("\xc3")};
    for(size_t i=0;i<sizeof invalid/sizeof *invalid;++i)
        CHECK(!libai_stop_sequences_valid((libai_stop_sequences){&invalid[i],1}));
    ide_chat_text distinct[]={CHAT("a"),CHAT("A"),CHAT("aa"),CHAT(" a")};
    CHECK(libai_stop_sequences_valid((libai_stop_sequences){distinct,4}));
    distinct[3]=distinct[0];CHECK(!libai_stop_sequences_valid((libai_stop_sequences){distinct,4}));
    char max[LIBAI_STOP_MAX_BYTES+1];memset(max,'z',sizeof max);
    ide_chat_text bound={max,LIBAI_STOP_MAX_BYTES};CHECK(libai_stop_sequences_valid((libai_stop_sequences){&bound,1}));
    bound.len++;CHECK(!libai_stop_sequences_valid((libai_stop_sequences){&bound,1}));
    char *large=malloc(IDE_JSON_MAX_BYTES+1u);CHECK(large);
    for(int llama=0;llama<2;++llama) for(int stream=0;stream<2;++stream) for(int options=0;options<2;++options) for(int structured=0;structured<2;++structured) {
        char old[512],actual[512],expected[512],prefix[128];size_t n,nold,measured;
        libai_response_format format=structured?LIBAI_RESPONSE_JSON_OBJECT:LIBAI_RESPONSE_TEXT;
        CHECK(!legacy(llama,stream,options,format,old,sizeof old,&nold));
        CHECK(!render(llama,&message,stream,options,format,(libai_stop_sequences){items,0},actual,sizeof actual,&n) && n==nold && !strcmp(actual,old));
        CHECK(snprintf(prefix,sizeof prefix,"{\"model\":\"abc\",\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}],\"stream\":%s",stream?"true":"false")>0);
        const char *gen=options?(llama?",\"max_tokens\":4096,\"temperature\":0.000,\"seed\":0":",\"options\":{\"num_ctx\":32768,\"num_predict\":4096,\"temperature\":0.000,\"seed\":0"):(llama?"":",\"options\":{");
        const char *stop=(!llama && !options)?wire_stop+1:wire_stop;
        const char *fmt=structured?(llama?",\"response_format\":{\"type\":\"json_object\"}":",\"format\":\"json\""):"";
        CHECK(snprintf(expected,sizeof expected,"%s%s%s%s%s}",prefix,gen,stop,llama?"":"}",fmt)>0);
        CHECK(!render(llama,&message,stream,options,format,all_stops,NULL,0,&measured));
        CHECK(!render(llama,&message,stream,options,format,all_stops,actual,measured+1u,&n) && n==measured && !strcmp(actual,expected));
        n=99;CHECK(render(llama,&message,stream,options,format,all_stops,actual,measured,&n) && !n);
        n=99;CHECK(render(llama,&message,stream,options,format,(libai_stop_sequences){items,5},NULL,0,&n) && !n);
        ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
        CHECK(!render(llama,&empty,stream,options,format,all_stops,NULL,0,&measured));
        size_t room=IDE_JSON_MAX_BYTES-measured;memset(large,'x',room+1u);empty.content=(ide_chat_text){large,room};
        CHECK(!render(llama,&empty,stream,options,format,all_stops,NULL,0,&n) && n==IDE_JSON_MAX_BYTES);
        empty.content.len++;CHECK(render(llama,&empty,stream,options,format,all_stops,NULL,0,&n) && !n);
    }
    free(large);return 0;
}
typedef struct {char text[256];size_t bytes,contents,done,models;int reject;ide_cancel *cancel;} state;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    state *s=arg;
    if(event==IDE_PROVIDER_MODEL) {s->models++;return 0;}
    if(event==IDE_PROVIDER_DONE) {s->done++;return s->reject==2;}
    if(event!=IDE_PROVIDER_CONTENT || text.len>sizeof s->text-s->bytes) return -1;
    memcpy(s->text+s->bytes,text.data,text.len);s->bytes+=text.len;s->contents++;
    if(s->cancel) ide_cancel_request(s->cancel);
    return s->reject==1;
}
static int network(const char *base)
{
    char url[512],tags[512],models[512];CHECK(ide_http_init()==0);
    CHECK(snprintf(tags,sizeof tags,"%s/api/tags",base)>0);CHECK(snprintf(models,sizeof models,"%s/v1/models",base)>0);
    libai_ollama_stop_config ollama={{{tags,5000,url},{32768,4096},sample,LIBAI_RESPONSE_TEXT},all_stops};
    libai_llama_stop_config llama={{{models,5000,url},{4096},sample,LIBAI_RESPONSE_TEXT},all_stops};
    ide_provider providers[]={libai_ollama_provider_stop(&ollama),libai_llama_provider_stop(&llama)};
    const char *names[]={"ollama","llama"};
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_error error;libai_token_usage usage;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,.count=1,.error=&error,.usage=&usage};
    for(int p=0;p<2;++p) {
        libai_response_format *format=p?&llama.base.format:&ollama.base.format;
        libai_stop_sequences *stop=p?&llama.stop:&ollama.stop;
        for(int stream=0;stream<2;++stream) {
            q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
            const char *kind=stream?"stream":"chat";
            static const struct {const char *name;ide_provider_result result;} cases[]={
                {"ok",IDE_PROVIDER_OK},{"omitted",IDE_PROVIDER_OK},{"rejected",IDE_PROVIDER_HTTP_STATUS},
                {"json-ok",IDE_PROVIDER_OK},{"json-invalid",IDE_PROVIDER_PROTOCOL},{"json-length",IDE_PROVIDER_REMOTE}};
            for(size_t i=0;i<sizeof cases/sizeof *cases;++i) {
                *stop=i==1?(libai_stop_sequences){items,0}:all_stops;
                *format=i>=3?LIBAI_RESPONSE_JSON_OBJECT:LIBAI_RESPONSE_TEXT;
                CHECK(snprintf(url,sizeof url,"%s/stop-%s-%s-%s",base,names[p],kind,cases[i].name)>0);
                state s={0}; usage=(libai_token_usage){99,88,3};error=(ide_provider_error){IDE_PROVIDER_FAILED,999};
                ide_provider_result got=ide_provider_execute(&providers[p],&q,sink,&s);
                if(got!=cases[i].result) fprintf(stderr,"%s/%s/%s got %d expected %d HTTP %ld\n",names[p],kind,cases[i].name,got,cases[i].result,error.http_status);
                CHECK(got==cases[i].result && error.code==got);
                if(got==IDE_PROVIDER_OK) {
                    /* The server can return a stop sequence verbatim; clients
                     * must not re-truncate or strip any actual answer bytes. */
                    const char *expected=i==3?"{\"answer\":\"!\"}":"result\nENDtail";
                    CHECK(s.contents==(stream && i<3?2u:1u) && s.done==1 && s.bytes==strlen(expected) && !memcmp(s.text,expected,s.bytes));
                    CHECK(usage.known==3u && usage.input==42 && usage.output==7 && !error.http_status);
                } else CHECK(!s.contents && !s.done && !s.bytes && !usage.known && !usage.input && !usage.output && error.http_status==(got==IDE_PROVIDER_HTTP_STATUS?422:0));
            }
            *stop=(libai_stop_sequences){items,5};*format=LIBAI_RESPONSE_TEXT;state s={0};
            CHECK(snprintf(url,sizeof url,"%s/stop-%s-%s-invalid",base,names[p],kind)>0);
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_INVALID && !s.contents && !s.done && !usage.known);
            const ide_chat_text repeated[]={CHAT("END"),CHAT("END")};
            *stop=(libai_stop_sequences){repeated,2};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_INVALID && !s.contents && !s.done && !usage.known);
            const ide_chat_text invalid=CHAT("\xc0\xaf");*stop=(libai_stop_sequences){&invalid,1};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_INVALID && !s.contents && !s.done && !usage.known);
            ide_provider_request list={.operation=IDE_PROVIDER_MODELS};
            CHECK(ide_provider_execute(&providers[p],&list,sink,&s)==IDE_PROVIDER_OK && s.models==(p?2u:1u));
            *stop=all_stops;*format=LIBAI_RESPONSE_JSON_OBJECT;
            CHECK(snprintf(url,sizeof url,"%s/stop-%s-%s-json-ok",base,names[p],kind)>0);
            s=(state){.reject=1};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_SINK && s.contents==1 && !s.done && !usage.known);
            ide_cancel cancel;ide_cancel_init(&cancel);q.cancel=&cancel;s=(state){.cancel=&cancel};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_CANCELLED && s.contents==1 && !s.done && !usage.known);q.cancel=NULL;
        }
    }
    size_t base_len;ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
    CHECK(!libai_llama_request_stop(model,&empty,1,1,llama.base.generation,sample,LIBAI_RESPONSE_JSON_OBJECT,all_stops,NULL,0,&base_len));
    size_t room=IDE_JSON_MAX_BYTES-base_len;char *large=malloc(room);CHECK(large);memset(large,'x',room);msg.content=(ide_provider_text){large,room};q.operation=IDE_PROVIDER_STREAM;
    state s={0};CHECK(ide_provider_execute(&providers[1],&q,sink,&s)==IDE_PROVIDER_LIMIT && !s.contents && !s.done && !usage.known);free(large);
    ide_http_cleanup();return 0;
}
int main(int argc,char **argv)
{
    if(offline()) return 1;
    if(argc==1) return 0;
    CHECK(argc==2);return network(argv[1]);
}
