/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "ollama_json.h"
#include "llama_json.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while (0)
static int offline(void)
{
    ide_json_token tokens[256];
    ide_ollama_reply o;
    ide_llama_reply l;
    char content[32],error[32];
    int metadata;
    const char ollama[]="{\"message\":{\"thinking\":\"not-output\"},\"done\":false}";
    const char llama[]="{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"not-output\"},\"finish_reason\":null}]}";
    memset(content,'X',sizeof content);
    CHECK(!libai_ollama_decode_frame(ollama,sizeof ollama-1,tokens,256,content,sizeof content,
        error,sizeof error,&o,&metadata));
    CHECK(metadata && !o.has_content && !o.done && !o.content_len &&
        content[0]=='X' && content[sizeof content-1]=='X');
    CHECK(!ide_ollama_decode(ollama,sizeof ollama-1,tokens,256,content,sizeof content,error,sizeof error,&o) &&
        !o.has_content && content[0]=='X');
    CHECK(!libai_llama_decode_frame(llama,sizeof llama-1,1,tokens,256,content,sizeof content,&l,&metadata));
    CHECK(metadata && !l.has_content && !l.finished && !l.content_len &&
        content[0]=='X' && content[sizeof content-1]=='X');
    CHECK(!ide_llama_decode(llama,sizeof llama-1,1,tokens,256,content,sizeof content,&l) &&
        !l.has_content && content[0]=='X');
    const char *ollama_bad[]={
        "{\"message\":{\"thinking\":12,\"content\":\"visible\"},\"done\":false}",
        "{\"message\":{\"thinking\":\"a\",\"th\\u0069nking\":\"b\",\"content\":\"visible\"},\"done\":false}",
        "{\"message\":{\"thinking\":\"a\",\"tool_calls\":[{}]},\"done\":false}",
        "{\"message\":{\"thinking\":\"\\ud800\"},\"done\":false}",
        "{\"message\":{\"thinking\":\"a\"},\"error\":\"bad\"}",
        "{\"message\":{\"thinking\":{},\"content\":\"visible\"},\"done\":true}"
    };
    for(size_t i=0;i<sizeof ollama_bad/sizeof *ollama_bad;++i) {
        metadata=99;
        CHECK(libai_ollama_decode_frame(ollama_bad[i],strlen(ollama_bad[i]),tokens,256,content,sizeof content,
            error,sizeof error,&o,&metadata) && !metadata);
    }
    const char *llama_bad[]={
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":12,\"content\":\"visible\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"a\",\"reasoning_\\u0063ontent\":\"b\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"a\",\"tool_calls\":[{}]},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"\\ud800\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":null},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"unrecognized\":\"data\"},\"finish_reason\":null}]}"
    };
    for(size_t i=0;i<sizeof llama_bad/sizeof *llama_bad;++i) {
        metadata=99;
        CHECK(libai_llama_decode_frame(llama_bad[i],strlen(llama_bad[i]),1,tokens,256,content,sizeof content,
            &l,&metadata) && !metadata);
    }
    const char null_content[]="{\"choices\":[{\"index\":0,\"delta\":{\"content\":\"ok\",\"reasoning_content\":null},\"finish_reason\":null}]}";
    CHECK(!libai_llama_decode_frame(null_content,sizeof null_content-1,1,tokens,256,content,sizeof content,
        &l,&metadata) && !metadata && l.has_content && l.content_len==2 && !memcmp(content,"ok",2));
    return 0;
}
typedef struct {
    char text[32]; size_t used; unsigned done;
    int reject; ide_cancel *cancel;
} state;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    state *s=arg;
    if(s->done) return -1;
    if(event==IDE_PROVIDER_DONE) {
        if(text.len || text.data) return -1;
        s->done=1;return 0;
    }
    if(event!=IDE_PROVIDER_CONTENT || text.len>sizeof s->text-s->used || (!text.data && text.len)) return -1;
    if(text.len) memcpy(s->text+s->used,text.data,text.len);
    s->used+=text.len;
    if(s->cancel) ide_cancel_request(s->cancel);
    return s->reject;
}
static int network(const char *base)
{
    CHECK(ide_http_init()==0);
    char url[512];
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_ollama_config ollama={NULL,5000,url};
    ide_llama_config llama={NULL,5000,url};
    const ide_provider providers[]={ide_ollama_provider(&ollama),ide_llama_provider(&llama)};
    const char *prefixes[]={"ollama","llama"};
    static const struct {
        const char *name,*visible; ide_provider_operation operation;
        ide_provider_result result;
        int reject,cancel;
    } tests[]={
        {"stream-ok","alphabeta",IDE_PROVIDER_STREAM,IDE_PROVIDER_OK,0,0},
        {"stream-null","alphabeta",IDE_PROVIDER_STREAM,IDE_PROVIDER_OK,0,0},
        {"stream-only","",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-bad","",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-unknown","",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-tool","",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-incomplete","alpha",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-after","alphabeta",IDE_PROVIDER_STREAM,IDE_PROVIDER_PROTOCOL,0,0},
        {"stream-length","alphabeta",IDE_PROVIDER_STREAM,IDE_PROVIDER_REMOTE,0,0},
        {"stream-empty","",IDE_PROVIDER_STREAM,IDE_PROVIDER_OK,0,0},
        {"stream-ok","alpha",IDE_PROVIDER_STREAM,IDE_PROVIDER_SINK,1,0},
        {"stream-ok","alpha",IDE_PROVIDER_STREAM,IDE_PROVIDER_CANCELLED,0,1},
        {"chat-ok","alphabeta",IDE_PROVIDER_CHAT,IDE_PROVIDER_OK,0,0},
        {"chat-only","",IDE_PROVIDER_CHAT,IDE_PROVIDER_PROTOCOL,0,0},
        {"chat-empty","",IDE_PROVIDER_CHAT,IDE_PROVIDER_OK,0,0},
        {"chat-bad","",IDE_PROVIDER_CHAT,IDE_PROVIDER_PROTOCOL,0,0}
    };
    for(size_t provider=0;provider<sizeof providers/sizeof *providers;++provider)
        for(size_t i=0;i<sizeof tests/sizeof *tests;++i) {
            ide_cancel cancel;
            ide_cancel_init(&cancel);
            const state initial={.reject=tests[i].reject,.cancel=tests[i].cancel?&cancel:NULL};
            state s=initial;
            libai_token_usage usage={99,88,3};
            ide_provider_error error={IDE_PROVIDER_HTTP_STATUS,999};
            ide_provider_request q={.operation=tests[i].operation,.model={"abc",3},
                .messages=&message,.count=1,.cancel=s.cancel,.error=&error,.usage=&usage};
            int n=snprintf(url,sizeof url,"%s/metadata-%s-%s",base,prefixes[provider],tests[i].name);
            CHECK(n>0 && (size_t)n<sizeof url);
            ide_provider_result result=ide_provider_execute(&providers[provider],&q,sink,&s);
            if(result!=tests[i].result)
                fprintf(stderr,"%s %s expected %d got %d\n",prefixes[provider],tests[i].name,tests[i].result,result);
            CHECK(result==tests[i].result && error.code==result && !error.http_status);
            CHECK(s.done==(unsigned)(result==IDE_PROVIDER_OK));
            CHECK(s.used==strlen(tests[i].visible) && !memcmp(s.text,tests[i].visible,s.used));
            CHECK(result==IDE_PROVIDER_OK ? usage.known==3u && usage.input==42 && usage.output==7 :
                !usage.known && !usage.input && !usage.output);
        }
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
