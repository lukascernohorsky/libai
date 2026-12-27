/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"response_format:%d: %s\n",__LINE__,#x);return 1;} } while(0)
#define TEXT(s) ((ide_provider_text){s,sizeof(s)-1u})
static const ide_chat_text model={"abc",3};
static const ide_chat_message message={IDE_CHAT_USER,{"hi",2}};
static const libai_sampling_options sample={LIBAI_SAMPLING_TEMPERATURE|LIBAI_SAMPLING_SEED,0,0,0,0};
static const char good[]=" {\"answer\":\"caf\\u00e9\",\"n\":1}\n";
static int render(int llama,const ide_chat_message *m,int stream,int options,
    libai_response_format format,char *out,size_t cap,size_t *len)
{
    const libai_sampling_options s=options?sample:(libai_sampling_options){0};
    if(llama) return libai_llama_request_format(model,m,1,stream,
        (libai_llama_generation_options){options?4096u:0u},s,format,out,cap,len);
    return libai_ollama_request_format(model,m,1,stream,
        (libai_ollama_generation_options){options?32768u:0u,options?4096u:0u},s,format,out,cap,len);
}
static int offline(void)
{
    static const char *valid[]={"{}"," {\"a\":1,\"b\":[true,null,{\"a\":2}]}\n",good,"{\"a\\u0000b\":\"x\\u0000y\"}"};
    static const char *invalid[]={""," ","[]","null","1","true","\"text\"","{}{}","{} trailing","```json\n{}\n```",
        "{\"a\":1,\"\\u0061\":2}","{\"x\":{\"a\":0,\"a\":1}}","{\"a\":}","{\"a\":01}","{\"a\":\"\\ud800\"}","{\"a\":\"\xc0\xaf\"}"};
    for(size_t i=0;i<sizeof valid/sizeof *valid;++i)
        CHECK(libai_json_object_validate((ide_provider_text){valid[i],strlen(valid[i])})==IDE_PROVIDER_OK);
    for(size_t i=0;i<sizeof invalid/sizeof *invalid;++i)
        CHECK(libai_json_object_validate((ide_provider_text){invalid[i],strlen(invalid[i])})==IDE_PROVIDER_PROTOCOL);
    CHECK(libai_json_object_validate(TEXT("{}\0{}"))==IDE_PROVIDER_PROTOCOL);
    CHECK(libai_json_object_validate((ide_provider_text){NULL,0})==IDE_PROVIDER_INVALID);
    CHECK(libai_json_object_validate((ide_provider_text){"{}",IDE_JSON_MAX_BYTES+1u})==IDE_PROVIDER_LIMIT);
    char *large=malloc(IDE_JSON_MAX_BYTES+1u); CHECK(large);
    memset(large,' ',IDE_JSON_MAX_BYTES);large[0]='{';large[1]='}';
    CHECK(libai_json_object_validate((ide_provider_text){large,IDE_JSON_MAX_BYTES})==IDE_PROVIDER_OK);
    size_t off=0; large[off++]='{';large[off++]='"';large[off++]='a';large[off++]='"';large[off++]=':';
    for(unsigned i=0;i<IDE_JSON_MAX_DEPTH+1u;++i) large[off++]='[';
    large[off++]='0';for(unsigned i=0;i<IDE_JSON_MAX_DEPTH+1u;++i) large[off++]=']';large[off++]='}';
    CHECK(libai_json_object_validate((ide_provider_text){large,off})==IDE_PROVIDER_PROTOCOL);
    memcpy(large,"{\"n\":[",6);off=6;
    /* object + key + array + 1021 values is exactly 1024 parser tokens */
    for(unsigned i=0;i<LIBAI_JSON_OBJECT_MAX_TOKENS-3u;++i) {if(i) large[off++]=',';large[off++]='0';}
    large[off++]=']';large[off++]='}';
    CHECK(libai_json_object_validate((ide_provider_text){large,off})==IDE_PROVIDER_OK);
    off-=2;large[off++]=',';large[off++]='0';large[off++]=']';large[off++]='}';
    CHECK(libai_json_object_validate((ide_provider_text){large,off})==IDE_PROVIDER_PROTOCOL);
    for(int llama=0;llama<2;++llama) for(int stream=0;stream<2;++stream) for(int options=0;options<2;++options) {
        char old[512],actual[512],expected[512],prefix[128];size_t n,nold,measured;
        int rc=llama?libai_llama_request_sampling(model,&message,1,stream,
            (libai_llama_generation_options){options?4096u:0u},options?sample:(libai_sampling_options){0},old,sizeof old,&nold):
            libai_ollama_request_sampling(model,&message,1,stream,(libai_ollama_generation_options){options?32768u:0u,options?4096u:0u},
                options?sample:(libai_sampling_options){0},old,sizeof old,&nold);
        CHECK(!rc && !render(llama,&message,stream,options,LIBAI_RESPONSE_TEXT,actual,sizeof actual,&n) && n==nold && !strcmp(actual,old));
        CHECK(snprintf(prefix,sizeof prefix,"{\"model\":\"abc\",\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}],\"stream\":%s",stream?"true":"false")>0);
        const char *gen=options?(llama?",\"max_tokens\":4096,\"temperature\":0.000,\"seed\":0":",\"options\":{\"num_ctx\":32768,\"num_predict\":4096,\"temperature\":0.000,\"seed\":0}"):"";
        CHECK(snprintf(expected,sizeof expected,"%s%s%s}",prefix,gen,llama?",\"response_format\":{\"type\":\"json_object\"}":",\"format\":\"json\"")>0);
        CHECK(!render(llama,&message,stream,options,LIBAI_RESPONSE_JSON_OBJECT,NULL,0,&measured));
        CHECK(!render(llama,&message,stream,options,LIBAI_RESPONSE_JSON_OBJECT,actual,measured+1u,&n) && n==measured && !strcmp(actual,expected));
        n=99; CHECK(render(llama,&message,stream,options,LIBAI_RESPONSE_JSON_OBJECT,actual,measured,&n) && !n);
        n=99; CHECK(render(llama,&message,stream,options,(libai_response_format)99,NULL,0,&n) && !n);
        ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
        CHECK(!render(llama,&empty,stream,options,LIBAI_RESPONSE_JSON_OBJECT,NULL,0,&measured));
        size_t room=IDE_JSON_MAX_BYTES-measured;memset(large,'x',room+1u);
        empty.content=(ide_chat_text){large,room};
        CHECK(!render(llama,&empty,stream,options,LIBAI_RESPONSE_JSON_OBJECT,NULL,0,&n) && n==IDE_JSON_MAX_BYTES);
        empty.content.len++;CHECK(render(llama,&empty,stream,options,LIBAI_RESPONSE_JSON_OBJECT,NULL,0,&n) && !n);
    }
    free(large);
    return 0;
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
    char url[512],tags[512],models[512];
    CHECK(ide_http_init()==0);
    CHECK(snprintf(tags,sizeof tags,"%s/api/tags",base)>0);
    CHECK(snprintf(models,sizeof models,"%s/v1/models",base)>0);
    libai_ollama_format_config ollama={{tags,5000,url},{32768,4096},sample,LIBAI_RESPONSE_JSON_OBJECT};
    libai_llama_format_config llama={{models,5000,url},{4096},sample,LIBAI_RESPONSE_JSON_OBJECT};
    ide_provider providers[]={libai_ollama_provider_format(&ollama),libai_llama_provider_format(&llama)};
    const char *names[]={"ollama","llama"};
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_error error;libai_token_usage usage;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,.count=1,.error=&error,.usage=&usage};
    for(int p=0;p<2;++p) {
        libai_response_format *format=p?&llama.format:&ollama.format;
        for(int stream=0;stream<2;++stream) {
            q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
            const char *kind=stream?"stream":"chat";
            static const struct {const char *name;ide_provider_result result;} cases[]={
                {"ok",IDE_PROVIDER_OK},{"empty-object",IDE_PROVIDER_OK},{"plain",IDE_PROVIDER_PROTOCOL},
                {"array",IDE_PROVIDER_PROTOCOL},{"duplicate",IDE_PROVIDER_PROTOCOL},{"nested-duplicate",IDE_PROVIDER_PROTOCOL},
                {"trailing",IDE_PROVIDER_PROTOCOL},{"empty",IDE_PROVIDER_PROTOCOL},{"fenced",IDE_PROVIDER_PROTOCOL},
                {"malformed",IDE_PROVIDER_PROTOCOL},{"token-limit",IDE_PROVIDER_PROTOCOL},{"depth-limit",IDE_PROVIDER_PROTOCOL},{"length",IDE_PROVIDER_REMOTE},{"remote",IDE_PROVIDER_REMOTE},
                {"tool",IDE_PROVIDER_PROTOCOL},{"rejected",IDE_PROVIDER_HTTP_STATUS}};
            for(size_t i=0;i<sizeof cases/sizeof *cases;++i) {
                CHECK(snprintf(url,sizeof url,"%s/format-%s-%s-%s",base,names[p],kind,cases[i].name)>0);
                state s={0};usage=(libai_token_usage){99,88,3};error=(ide_provider_error){IDE_PROVIDER_FAILED,999};
                ide_provider_result got=ide_provider_execute(&providers[p],&q,sink,&s);
                if(got!=cases[i].result) fprintf(stderr,"%s/%s/%s got %d expected %d HTTP %ld\n",names[p],kind,cases[i].name,got,cases[i].result,error.http_status);
                CHECK(got==cases[i].result && error.code==got);
                if(got==IDE_PROVIDER_OK) {
                    const char *expected=i==0?good:"{}";
                    CHECK(s.contents==1 && s.done==1 && s.bytes==strlen(expected) && !memcmp(s.text,expected,s.bytes));
                    CHECK(usage.known==3u && usage.input==42 && usage.output==7 && !error.http_status);
                } else CHECK(!s.contents && !s.done && !s.bytes && !usage.known && !usage.input && !usage.output && error.http_status==(got==IDE_PROVIDER_HTTP_STATUS?422:0));
            }
            if(stream) for(int i=0;i<3;++i) {
                const char *name=i==0?"incomplete":i==1?"after":"late-error";
                state s={0};CHECK(snprintf(url,sizeof url,"%s/format-%s-stream-%s",base,names[p],name)>0);
                CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==(i==2?IDE_PROVIDER_REMOTE:IDE_PROVIDER_PROTOCOL));
                CHECK(!s.contents && !s.done && !usage.known);
            }
            if(stream && p) {
                state missing={0};CHECK(snprintf(url,sizeof url,"%s/format-llama-stream-missing-done",base)>0);
                CHECK(ide_provider_execute(&providers[p],&q,sink,&missing)==IDE_PROVIDER_PROTOCOL && !missing.contents && !missing.done && !usage.known);
            }
            CHECK(snprintf(url,sizeof url,"%s/format-%s-%s-ok",base,names[p],kind)>0);
            state s={.reject=1};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_SINK && s.contents==1 && !s.done && !usage.known);
            s=(state){.reject=2};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_SINK && s.contents==1 && s.done==1 && !usage.known);
            ide_cancel cancel;ide_cancel_init(&cancel);q.cancel=&cancel;s=(state){.cancel=&cancel};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_CANCELLED && s.contents==1 && !s.done && !usage.known);
            s=(state){0};CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_CANCELLED && !s.contents && !s.done && !usage.known);q.cancel=NULL;
            *format=(libai_response_format)99;s=(state){0};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_INVALID && !s.contents && !s.done && !usage.known);
            ide_provider_request list={.operation=IDE_PROVIDER_MODELS};
            CHECK(ide_provider_execute(&providers[p],&list,sink,&s)==IDE_PROVIDER_OK && s.models==(p?2u:1u));
            *format=LIBAI_RESPONSE_TEXT;s=(state){0};
            CHECK(snprintf(url,sizeof url,"%s/format-%s-%s-text",base,names[p],kind)>0);
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK && s.done==1 && s.contents==(stream?2u:1u) && s.bytes==5 && !memcmp(s.text,"ready",5));
            *format=LIBAI_RESPONSE_JSON_OBJECT;
        }
    }
    /* Usage suffix still fits only when the complete extended request fits. */
    size_t base_len;ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
    CHECK(!libai_llama_request_format(model,&empty,1,1,llama.generation,sample,LIBAI_RESPONSE_JSON_OBJECT,NULL,0,&base_len));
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
