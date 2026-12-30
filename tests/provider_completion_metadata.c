/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "llama_json.h"
#include "ollama_json.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"provider_completion_metadata:%d: %s\n",__LINE__,#x);return 1;}}while(0)
#define FULL(fields) "{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\"," fields "},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":42,\"completion_tokens\":7}}"
#define DELTA(fields,reason) "{\"choices\":[{\"index\":0,\"delta\":{" fields "},\"finish_reason\":" reason "}]}"
static int offline(void)
{
    ide_json_token tokens[1024]; char content[128],error[128];
    ide_llama_reply r;ide_ollama_reply o;int metadata;
    static const char *valid[]={
        FULL("\"content\":\"ok\",\"tool_calls\":[]"),
        FULL("\"content\":\"ok\",\"tool_calls\":null,\"refusal\":null"),
        FULL("\"content\":\"ok\",\"refusal\":\"\""),
        FULL("\"content\":\"ok\",\"reasoning_content\":\"not-output\",\"tool_calls\":[]"),
        DELTA("\"content\":\"ok\",\"tool_calls\":[]","null"),
        DELTA("\"content\":\"ok\",\"refusal\":null,\"function_call\":null","null"),
        DELTA("\"content\":\"ok\",\"refusal\":\"\"","\"stop\"")};
    for(size_t i=0;i<sizeof valid/sizeof *valid;++i) {
        CHECK(!libai_llama_decode_frame(valid[i],strlen(valid[i]),i>=4,tokens,1024,content,sizeof content,&r,&metadata));
        CHECK(r.has_content && r.content_len==2 && !memcmp(content,"ok",2) && !r.remote_error && metadata==(i==3));
        if(i<4) CHECK(r.finished && r.usage.known==3u && r.usage.input==42 && r.usage.output==7);
    }
    const char *empty[]={DELTA("","null"),DELTA("","\"stop\""),DELTA("\"tool_calls\":[]","\"stop\"")};
    for(size_t i=0;i<sizeof empty/sizeof *empty;++i) {
        memset(content,'X',sizeof content);metadata=9;
        CHECK(!libai_llama_decode_frame(empty[i],strlen(empty[i]),1,tokens,1024,content,sizeof content,&r,&metadata));
        CHECK(!r.remote_error && !r.has_content && !r.content_len && !metadata && r.finished==(i!=0) && content[0]=='X');
    }
    static const char *refused[]={
        FULL("\"content\":\"\",\"refusal\":\"declined\""),
        FULL("\"content\":null,\"refusal\":\"declined\""),
        FULL("\"refusal\":\"declined\""),
        FULL("\"content\":\"not-output\",\"refusal\":\"declined\",\"reasoning_content\":\"not-output\""),
        FULL("\"content\":\"{}\",\"refusal\":\"\\u0020\""),
        DELTA("\"refusal\":\"declined\"","null"),
        DELTA("\"content\":\"not-output\",\"refusal\":\"declined\"","\"stop\""),
        DELTA("\"content\":null,\"refusal\":\"\\u0000\"","null")};
    for(size_t i=0;i<sizeof refused/sizeof *refused;++i) {
        memset(content,'X',sizeof content);metadata=9;
        CHECK(!libai_llama_decode_frame(refused[i],strlen(refused[i]),i>=5,tokens,1024,content,sizeof content,&r,&metadata));
        CHECK(r.remote_error && !r.has_content && !r.content_len && !r.usage.known && !metadata);
        for(size_t j=0;j<sizeof content;++j) CHECK(content[j]=='X');
    }
    static const char *bad[]={
        FULL("\"content\":\"ok\",\"tool_calls\":[{}]"),
        FULL("\"content\":\"ok\",\"tool_calls\":{}"),
        FULL("\"content\":\"ok\",\"function_call\":{}"),
        FULL("\"content\":\"ok\",\"refusal\":false"),
        FULL("\"content\":\"ok\",\"refusal\":[]"),
        FULL("\"content\":\"ok\",\"refusal\":{}"),
        FULL("\"content\":12,\"refusal\":\"declined\""),
        FULL("\"content\":\"ok\",\"refusal\":null,\"refu\\u0073al\":\"declined\""),
        FULL("\"content\":\"ok\",\"refusal\":\"\\ud800\""),
        DELTA("\"tool_calls\":[{}]","\"stop\""),
        DELTA("\"unrecognized\":\"data\"","null"),
        DELTA("\"refusal\":null","null"),
        DELTA("\"refusal\":\"\"","null"),
        DELTA("\"tool_calls\":[]","null"),
        DELTA("\"reasoning_content\":null","null"),
        DELTA("\"content\":\"ok\",\"refusal\":12","null"),
        DELTA("\"role\":\"user\",\"refusal\":\"declined\"","null"),
        DELTA("\"refusal\":\"declined\"","\"tool_calls\"")};
    for(size_t i=0;i<sizeof bad/sizeof *bad;++i) CHECK(libai_llama_decode_frame(bad[i],strlen(bad[i]),i>=9,tokens,1024,content,sizeof content,&r,&metadata));
    /* Native Ollama already treats an empty array as no calls. Preserve
     * that behavior as a control, never accept actual tool/function calls. */
    const char *ollama[]={"{\"message\":{\"role\":\"assistant\",\"content\":\"ok\",\"tool_calls\":[]},\"done\":true}",
        "{\"message\":{\"content\":\"ok\",\"tool_calls\":null},\"done\":false}",
        "{\"message\":{\"content\":\"ok\",\"tool_calls\":[{}]},\"done\":true}",
        "{\"message\":{\"content\":\"ok\",\"tool_calls\":{}},\"done\":true}",
        "{\"message\":{\"content\":\"ok\",\"function_call\":{}},\"done\":true}"};
    for(size_t i=0;i<sizeof ollama/sizeof *ollama;++i) {
        int rc=libai_ollama_decode_frame(ollama[i],strlen(ollama[i]),tokens,1024,content,sizeof content,error,sizeof error,&o,&metadata);
        CHECK((rc!=0)==(i>=2)); if(i<2) CHECK(o.has_content && o.content_len==2 && !memcmp(content,"ok",2));
    }
    return 0;
}
typedef struct {char text[128];size_t bytes,contents,done;ide_cancel *cancel;} state;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    state *s=arg;
    if(event==IDE_PROVIDER_DONE) {s->done++;return 0;}
    if(event!=IDE_PROVIDER_CONTENT || text.len>sizeof s->text-s->bytes) return -1;
    memcpy(s->text+s->bytes,text.data,text.len);s->bytes+=text.len;s->contents++;
    if(s->cancel) ide_cancel_request(s->cancel);
    return 0;
}
static int network(const char *base)
{
    char url[512];CHECK(ide_http_init()==0);
    ide_ollama_config ollama={NULL,5000,url};ide_llama_config llama={NULL,5000,url};
    libai_ollama_format_config ofmt={ollama,{0},{0},LIBAI_RESPONSE_JSON_OBJECT};
    libai_llama_format_config lfmt={llama,{0},{0},LIBAI_RESPONSE_JSON_OBJECT};
    const ide_provider standard[]={ide_ollama_provider(&ollama),ide_llama_provider(&llama)};
    const ide_provider structured[]={libai_ollama_provider_format(&ofmt),libai_llama_provider_format(&lfmt)};
    const char *names[]={"ollama","llama"};
    ide_provider_message msg={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_error error;libai_token_usage usage;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"abc",3},.messages=&msg,.count=1,.error=&error,.usage=&usage};
    for(int p=0;p<2;++p) for(int json=0;json<2;++json) for(int stream=0;stream<2;++stream) {
        q.operation=stream?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
        const ide_provider *provider=json?&structured[p]:&standard[p];
        const char *kind=stream?"stream":"chat", *mode=json?"json":"text";
        static const struct {const char *name;ide_provider_result result;int compatible_only,stream_only,partial;} cases[]={
            {"empty-tools",IDE_PROVIDER_OK,0,0,0},{"null-tools",IDE_PROVIDER_OK,0,0,0},
            {"real-tool",IDE_PROVIDER_PROTOCOL,0,0,0},{"malformed-tools",IDE_PROVIDER_PROTOCOL,0,0,0},
            {"function",IDE_PROVIDER_PROTOCOL,0,0,0},
            {"inert-refusal",IDE_PROVIDER_OK,1,0,0},{"empty-delta",IDE_PROVIDER_OK,1,1,0},
            {"refusal-only",IDE_PROVIDER_REMOTE,1,0,0},{"refusal-mixed",IDE_PROVIDER_REMOTE,1,0,0},
            {"refusal-after",IDE_PROVIDER_REMOTE,1,1,1},{"refusal-invalid",IDE_PROVIDER_PROTOCOL,1,0,0},
            {"unknown-only",IDE_PROVIDER_PROTOCOL,1,1,0},{"empty-incomplete",IDE_PROVIDER_PROTOCOL,1,1,0},
            {"empty-after-stop",IDE_PROVIDER_PROTOCOL,1,1,1},{"missing-done",IDE_PROVIDER_PROTOCOL,1,1,1}};
        for(size_t i=0;i<sizeof cases/sizeof *cases;++i) {
            if((cases[i].compatible_only && !p) || (cases[i].stream_only && !stream)) continue;
            CHECK(snprintf(url,sizeof url,"%s/completion-%s-%s-%s-%s",base,names[p],kind,mode,cases[i].name)>0);
            state s={0};usage=(libai_token_usage){99,88,3};error=(ide_provider_error){IDE_PROVIDER_FAILED,999};
            ide_provider_result got=ide_provider_execute(provider,&q,sink,&s);
            if(got!=cases[i].result) fprintf(stderr,"%s/%s/%s/%s got %d expected %d HTTP %ld\n",names[p],kind,mode,cases[i].name,got,cases[i].result,error.http_status);
            CHECK(got==cases[i].result && error.code==got && !error.http_status);
            if(got==IDE_PROVIDER_OK) {
                const char *expected=json?"{\"a\":1}":"visible";
                CHECK(s.contents==(stream&&!json?2u:1u) && s.done==1 && s.bytes==strlen(expected) && !memcmp(s.text,expected,s.bytes));
                CHECK(usage.known==3u && usage.input==42 && usage.output==7);
            } else {
                CHECK(!s.done && !usage.known && !usage.input && !usage.output);
                if(cases[i].partial && !json) {
                    CHECK(s.contents>=1 && s.bytes<=7 && !memcmp(s.text,"visible",s.bytes));
                } else CHECK(!s.bytes && !s.contents);
            }
            state observed={0};char captured[128];libai_text_output output;libai_text_completion complete;
            CHECK(!libai_text_output_init(&output,captured,sizeof captured,sink,&observed));
            CHECK(libai_text_completion_execute(provider,&q,&output,&complete)==got);
            CHECK(complete.error.code==got && !complete.error.http_status);
            if(got==IDE_PROVIDER_OK) {
                const char *expected=json?"{\"a\":1}":"visible";
                size_t length=strlen(expected);
                CHECK(complete.output.has_text && complete.output.text.len==length && !strcmp(captured,expected));
                CHECK(complete.output.metrics.bytes==length && complete.scalars==length && observed.done==1);
                CHECK(complete.usage.known==3u && complete.usage.input==42 && complete.usage.output==7);
            } else {
                CHECK(!complete.output.has_text && !complete.output.metrics.bytes && !complete.scalars && !complete.usage.known && !captured[0]);
            }
        }
        CHECK(snprintf(url,sizeof url,"%s/completion-%s-%s-%s-empty-tools",base,names[p],kind,mode)>0);
        ide_cancel cancel;ide_cancel_init(&cancel);q.cancel=&cancel;state s={.cancel=&cancel};
        CHECK(ide_provider_execute(provider,&q,sink,&s)==IDE_PROVIDER_CANCELLED && s.contents==1 && !s.done && !usage.known);q.cancel=NULL;
    }
    ide_http_cleanup();return 0;
}
int main(int argc,char **argv)
{
    if(offline()) return 1;
    if(argc==1) return 0;
    CHECK(argc==2);return network(argv[1]);
}
