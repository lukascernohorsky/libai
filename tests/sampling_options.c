/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <stdint.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while(0)
static const ide_chat_text model={"abc",3};
static const ide_chat_message message={IDE_CHAT_USER,{"hi",2}};
static int request(int ollama,int stream,size_t context,size_t output,
    libai_sampling_options sampling,const ide_chat_message *m,char *out,size_t cap,size_t *len)
{
    if(ollama) return libai_ollama_request_sampling(model,m,1,stream,
        (libai_ollama_generation_options){context,output},sampling,out,cap,len);
    return libai_llama_request_sampling(model,m,1,stream,
        (libai_llama_generation_options){output},sampling,out,cap,len);
}
static int masks(void)
{
    char expected[512],actual[512],legacy[512];
    const char *ordinary[]={"{\"model\":\"abc\",\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}],\"stream\":false",
        "{\"model\":\"abc\",\"messages\":[{\"role\":\"user\",\"content\":\"hi\"}],\"stream\":true"};
    const char *numeric[]={"\"temperature\":0.000","\"top_p\":0.875","\"top_k\":40","\"seed\":0"};
    for(int ollama=0;ollama<=1;++ollama)
        for(int stream=0;stream<=1;++stream)
            for(unsigned limits=0;limits<(ollama?4u:2u);++limits)
                for(unsigned mask=0;mask<16u;++mask) {
                    const size_t context=ollama && (limits&2u)?32768u:0u;
                    const size_t output=limits&1u?4096u:0u;
                    const libai_sampling_options sample={mask,0,875,40,0};
                    CHECK(libai_sampling_options_valid(sample));
                    const char *fields[6];size_t count=0;
                    if(context) fields[count++]="\"num_ctx\":32768";
                    if(output) fields[count++]=ollama?"\"num_predict\":4096":"\"max_tokens\":4096";
                    for(unsigned i=0;i<4;++i)
                        if(mask & (1u<<i)) fields[count++]=numeric[i];
                    strcpy(expected,ordinary[stream]);
                    if(ollama && count) strcat(expected,",\"options\":{");
                    for(size_t i=0;i<count;++i) {
                        if(!ollama || i) strcat(expected,",");
                        strcat(expected,fields[i]);
                    }
                    if(ollama && count) strcat(expected,"}");
                    strcat(expected,"}");
                    size_t measured=0,n=0;
                    CHECK(!request(ollama,stream,context,output,sample,&message,NULL,0,&measured) &&
                        measured==strlen(expected));
                    memset(actual,'#',sizeof actual);
                    CHECK(!request(ollama,stream,context,output,sample,&message,actual,measured+1,&n));
                    CHECK(n==measured && !strcmp(actual,expected) && actual[n+1]=='#');
                    ide_json_token tokens[64];size_t token_count;
                    CHECK(!ide_json_parse(actual,n,tokens,64,&token_count));
                    CHECK(request(ollama,stream,context,output,sample,&message,actual,measured,&n)==-1 && !n);
                    if(!mask) {
                        int rc=ollama?libai_ollama_request_options(model,&message,1,stream,
                            (libai_ollama_generation_options){context,output},legacy,sizeof legacy,&n):
                            libai_llama_request_options(model,&message,1,stream,
                                (libai_llama_generation_options){output},legacy,sizeof legacy,&n);
                        CHECK(!rc && n==measured && !strcmp(legacy,expected));
                    }
                }
    return 0;
}
static int offline(void)
{
    CHECK(!masks());
    /* Try the environment's numeric locale, without assuming one is
     * installed on every qualifying platform. The exact wire must repeat. */
    if(setlocale(LC_NUMERIC,"")) CHECK(!masks());
    CHECK(setlocale(LC_NUMERIC,"C")!=NULL);
    const libai_sampling_options invalid[]={
        {16u,0,0,0,0},
        {LIBAI_SAMPLING_TEMPERATURE,2001,0,0,0},
        {LIBAI_SAMPLING_TOP_P,0,1001,0,0},
        {LIBAI_SAMPLING_TOP_K,0,0,0,0},
        {LIBAI_SAMPLING_TOP_K,0,0,(size_t)INT_MAX+1u,0},
        {LIBAI_SAMPLING_SEED,0,0,0,(size_t)INT_MAX+1u}
    };
    for(int ollama=0;ollama<=1;++ollama) {
        size_t n; char wire[512],before[512];
        memset(wire,'!',sizeof wire);memcpy(before,wire,sizeof wire);
        for(size_t i=0;i<sizeof invalid/sizeof *invalid;++i) {
            n=99;
            CHECK(!libai_sampling_options_valid(invalid[i]));
            CHECK(request(ollama,1,0,0,invalid[i],&message,NULL,0,&n)==-1 && !n);
            n=99;
            CHECK(request(ollama,0,0,0,invalid[i],&message,wire,sizeof wire,&n)==-1 && !n &&
                !memcmp(wire,before,sizeof wire));
        }
        /* Unselected values are irrelevant, even outside valid enabled ranges. */
        const libai_sampling_options ignored={0,9999,9999,SIZE_MAX,SIZE_MAX};
        CHECK(libai_sampling_options_valid(ignored));
        CHECK(!request(ollama,0,0,0,ignored,&message,wire,sizeof wire,&n) &&
            !strstr(wire,"temperature") && !strstr(wire,"seed") && !strstr(wire,"options"));
        const libai_sampling_options edge={15u,2000,1000,INT_MAX,INT_MAX};
        CHECK(libai_sampling_options_valid(edge));
        CHECK(!request(ollama,1,0,0,edge,&message,wire,sizeof wire,&n));
        CHECK(strstr(wire,"\"temperature\":2.000") && strstr(wire,"\"top_p\":1.000"));
        char integer[96];
        CHECK(snprintf(integer,sizeof integer,"\"top_k\":%d,\"seed\":%d",INT_MAX,INT_MAX)>0 && strstr(wire,integer));
        const libai_sampling_options zero={LIBAI_SAMPLING_TEMPERATURE|LIBAI_SAMPLING_TOP_P|LIBAI_SAMPLING_SEED,0,0,0,0};
        CHECK(!request(ollama,0,0,0,zero,&message,wire,sizeof wire,&n) &&
            strstr(wire,"\"temperature\":0.000,\"top_p\":0.000,\"seed\":0"));
        const libai_sampling_options small={LIBAI_SAMPLING_TEMPERATURE,5,0,0,0};
        CHECK(!request(ollama,0,0,0,small,&message,wire,sizeof wire,&n) &&
            strstr(wire,"\"temperature\":0.005"));
        /* Exercise actual 1 MiB request boundary with the new options. */
        ide_chat_message input={IDE_CHAT_USER,{NULL,0}};
        size_t base;
        CHECK(!request(ollama,1,0,4096,small,&input,NULL,0,&base));
        char *data=malloc(IDE_JSON_MAX_BYTES-base+1);
        char *big=malloc(IDE_JSON_MAX_BYTES+1);
        CHECK(data && big);
        memset(data,'a',IDE_JSON_MAX_BYTES-base+1);
        input.content=(ide_chat_text){data,IDE_JSON_MAX_BYTES-base};
        CHECK(!request(ollama,1,0,4096,small,&input,NULL,0,&n) && n==IDE_JSON_MAX_BYTES);
        CHECK(!request(ollama,1,0,4096,small,&input,big,IDE_JSON_MAX_BYTES+1,&n) &&
            n==IDE_JSON_MAX_BYTES && big[n]=='\0');
        ++input.content.len;
        CHECK(request(ollama,1,0,4096,small,&input,NULL,0,&n)==-1 && !n);
        CHECK(request(ollama,1,0,4096,small,&input,big,IDE_JSON_MAX_BYTES+1,&n)==-1 && !n);
        free(big);free(data);
    }
    return 0;
}
typedef struct { char text[32]; size_t used,models; unsigned done; } state;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    state *s=arg;
    if(s->done) return -1;
    if(event==IDE_PROVIDER_DONE) {
        if(text.len || text.data) return -1;
        s->done=1;return 0;
    }
    if(event==IDE_PROVIDER_MODEL) {
        if(text.len!=3 || !text.data || memcmp(text.data,s->models?"def":"abc",3)) return -1;
        ++s->models;return 0;
    }
    if(event!=IDE_PROVIDER_CONTENT || text.len>sizeof s->text-s->used || (!text.data && text.len)) return -1;
    if(text.len) memcpy(s->text+s->used,text.data,text.len);
    s->used+=text.len;return 0;
}
static int network(const char *base)
{
    CHECK(ide_http_init()==0);
    char url[512],tags[512],models[512];
    CHECK(snprintf(tags,sizeof tags,"%s/api/tags",base)>0);
    CHECK(snprintf(models,sizeof models,"%s/v1/models",base)>0);
    const libai_sampling_options sample={15u,0,875,40,0};
    libai_ollama_sampling_config ollama={{tags,5000,url},{32768,4096},sample};
    libai_llama_sampling_config llama={{models,5000,url},{4096},sample};
    const ide_provider providers[]={libai_ollama_provider_sampling(&ollama),libai_llama_provider_sampling(&llama)};
    CHECK(providers[0].context==&ollama && providers[1].context==&llama);
    const char *prefix[]={"ollama","llama"};
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_error error;
    libai_token_usage usage;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,
        .count=1,.error=&error,.usage=&usage};
    for(size_t p=0;p<2;++p) {
        libai_sampling_options *sampling=p?&llama.sampling:&ollama.sampling;
        for(int stream=0;stream<=1;++stream) {
            q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
            *sampling=sample;
            if(p) llama.generation.output_tokens=4096;
            else ollama.generation=(libai_ollama_generation_options){32768,4096};
            CHECK(snprintf(url,sizeof url,"%s/sampling-%s-all",base,prefix[p])>0);
            state s={0};
            usage=(libai_token_usage){99,88,3};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK &&
                error.code==IDE_PROVIDER_OK && !error.http_status && s.done && s.used==5 && !memcmp(s.text,"ready",5) &&
                usage.known==3u && usage.input==42 && usage.output==7);
            /* With the same borrowed config, an explicit flag change affects
             * the next request, but absence sends no sampling parameters. */
            sampling->enabled=0;
            CHECK(snprintf(url,sizeof url,"%s/sampling-%s-default",base,prefix[p])>0);
            s=(state){0};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK && s.done && s.used==5);
            if(p) llama.generation.output_tokens=0;
            else ollama.generation=(libai_ollama_generation_options){0};
            CHECK(snprintf(url,sizeof url,"%s/sampling-%s-plain",base,prefix[p])>0);
            s=(state){0};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_OK && s.done && s.used==5);
            *sampling=sample;
            sampling->temperature_milli=2001;
            CHECK(snprintf(url,sizeof url,"%s/sampling-%s-invalid",base,prefix[p])>0);
            s=(state){0};usage=(libai_token_usage){99,88,3};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_INVALID &&
                error.code==IDE_PROVIDER_INVALID && !error.http_status && !s.used && !s.done &&
                !usage.known && !usage.input && !usage.output);
            ide_provider_request list={.operation=IDE_PROVIDER_MODELS};
            s=(state){0};
            CHECK(ide_provider_execute(&providers[p],&list,sink,&s)==IDE_PROVIDER_OK && s.models==(p?2u:1u));
            *sampling=sample;
            if(p) llama.generation.output_tokens=4096;
            else ollama.generation=(libai_ollama_generation_options){32768,4096};
            CHECK(snprintf(url,sizeof url,"%s/sampling-%s-rejected",base,prefix[p])>0);
            s=(state){0};
            CHECK(ide_provider_execute(&providers[p],&q,sink,&s)==IDE_PROVIDER_HTTP_STATUS &&
                error.code==IDE_PROVIDER_HTTP_STATUS && error.http_status==422 && !s.used && !s.done && !usage.known);
        }
    }
    /* The compatible adapter's automatically requested usage suffix must
     * also fit after the explicit sampling fields. A full base wire is
     * valid for the builder but too long for the usage-reporting request. */
    size_t base_len;
    ide_chat_message empty={IDE_CHAT_USER,{NULL,0}};
    CHECK(!libai_llama_request_sampling(model,&empty,1,1,llama.generation,sample,NULL,0,&base_len));
    const size_t room=IDE_JSON_MAX_BYTES-base_len;
    char *near=malloc(room);
    CHECK(near);memset(near,'x',room);
    msg.content=(ide_provider_text){near,room};
    q.operation=IDE_PROVIDER_STREAM;
    state s={0};
    CHECK(ide_provider_execute(&providers[1],&q,sink,&s)==IDE_PROVIDER_LIMIT &&
        error.code==IDE_PROVIDER_LIMIT && !error.http_status && !s.done && !s.used && !usage.known);
    free(near);
    ide_http_cleanup();
    return 0;
}
int main(int argc,char **argv)
{
    if(offline()) return 1;
    if(argc==1) return 0;
    CHECK(argc==2);
    return network(argv[1]);
}
