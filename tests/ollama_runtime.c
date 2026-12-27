/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while (0)
static const ide_provider_text selected={"mistral3:latest",15};
static const char good[]=
    "{\"models\":[{\"name\":\"other:latest\",\"context_length\":393216},"
    "{\"model\":\"mistral3:latest\",\"name\":\"mistral3:latest\",\"context_length\":32768,"
    "\"details\":{\"general.context_length\":393216}},"
    "{\"name\":\"mistral3:other\",\"context_length\":65536}]}";
static ide_provider_result decode(const char *json,ide_provider_text name,
    libai_ollama_runtime_context *result)
{
    return libai_ollama_runtime_decode(json,strlen(json),name,result);
}
static int offline(void)
{
    libai_ollama_runtime_context r={1,99};
    CHECK(decode(good,selected,&r)==IDE_PROVIDER_OK && r.loaded && r.runtime_limit==32768);
    libai_context_session s=libai_context_session_begin(393216,32768);
    libai_context_report report;
    CHECK(!libai_context_session_observe_completion(&s,r.runtime_limit,
        (libai_token_usage){14336,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,4096,&report) && report.used_percent==50 &&
        report.effective_capacity==32768);
    CHECK(decode(good,(ide_provider_text){"mistral3",8},&r)==IDE_PROVIDER_OK &&
        !r.loaded && !r.runtime_limit);
    CHECK(!libai_context_session_observe_runtime(&s,r.runtime_limit));
    CHECK(!libai_context_session_report(&s,4096,&report) &&
        !report.utilization_known && report.runtime_status==LIBAI_RUNTIME_REQUESTED);
    /* The window was already unknown, and a completion reported new usage
     * without a runtime measurement. An explicit successful query saying
     * unloaded or loaded-but-unreported must invalidate that usage. */
    const char *unavailable[]={"{\"models\":[]}","{\"models\":[{\"name\":\"mistral3:latest\"}]}"};
    for (size_t i=0;i<sizeof unavailable/sizeof *unavailable;++i) {
        CHECK(!libai_context_session_observe_completion(&s,0,
            (libai_token_usage){8192,11,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
        CHECK(!s.metadata.reported_runtime_limit && s.usage.known==3u);
        CHECK(decode(unavailable[i],selected,&r)==IDE_PROVIDER_OK &&
            r.loaded==(int)i && !r.runtime_limit);
        CHECK(!libai_context_session_observe_runtime(&s,r.runtime_limit) &&
            !s.usage.known && !s.usage.input && !s.usage.output);
    }
    CHECK(decode("{\"models\":[{\"model\":\"mistral3:latest\",\"context_length\":16384}]}",
        selected,&r)==IDE_PROVIDER_OK && r.loaded && r.runtime_limit==16384);
    CHECK(decode("{\"models\":[{\"name\":\"mistral3:latest\"}]}",
        selected,&r)==IDE_PROVIDER_OK && r.loaded && !r.runtime_limit);
    CHECK(decode("{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":0}]}",
        selected,&r)==IDE_PROVIDER_OK && r.loaded && !r.runtime_limit);
    CHECK(decode("{\"models\":[{\"name\":\"mistral3:other\",\"model\":\"mistral3:latest\",\"context_length\":32768}]}",
        selected,&r)==IDE_PROVIDER_OK && !r.loaded && !r.runtime_limit);
    CHECK(decode("{\"models\":[{\"name\":\"mistral3:\\u006catest\",\"context_length\":32768}]}",
        selected,&r)==IDE_PROVIDER_OK && r.loaded && r.runtime_limit==32768);
    CHECK(decode("{\"models\":[]}",selected,&r)==IDE_PROVIDER_OK && !r.loaded && !r.runtime_limit);
    const char *bad[]={
        "{}","{\"models\":{}}","{\"models\":[null]}",
        "{\"models\":[{\"context_length\":32768}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"model\":42}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":-1}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":1.5}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":1e4}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":\"32768\"}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":null}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":18446744073709551616}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":32768,\"context_\\u006cength\":65536}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":32768},{\"name\":\"mistral3:latest\",\"context_length\":65536}]}",
        "{\"models\":[{\"name\":\"mistral3:latest\",\"context_length\":32768},{\"name\":\"unrelated\",\"context_length\":-1}]}",
        "{\"models\":[{\"name\":\"a\\u0000b\"}]}",
        "{\"models\":[],\"mo\\u0064els\":[]}",
        "{\"models\":[],\"error\":\"failure\"}",
        "{\"models\":[{\"name\":\"mistral3:latest\"}]"
    };
    for (size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        r=(libai_ollama_runtime_context){1,99};
        CHECK(decode(bad[i],selected,&r)==IDE_PROVIDER_PROTOCOL && r.loaded && r.runtime_limit==99);
    }
    CHECK(decode("{\"error\":\"not available\"}",selected,&r)==IDE_PROVIDER_REMOTE &&
        r.loaded && r.runtime_limit==99);
    CHECK(decode(good,(ide_provider_text){"",0},&r)==IDE_PROVIDER_INVALID &&
        r.loaded && r.runtime_limit==99);
    CHECK(decode(good,(ide_provider_text){"\xc0\xaf",2},&r)==IDE_PROVIDER_INVALID &&
        r.loaded && r.runtime_limit==99);
    CHECK(decode(good,(ide_provider_text){"a\0b",3},&r)==IDE_PROVIDER_INVALID);
    CHECK(decode(good,selected,NULL)==IDE_PROVIDER_INVALID);
    return 0;
}
static int network(const char *base)
{
    CHECK(ide_http_init()==0);
    const char *paths[]={"/api/ps","/ps-empty","/ps-bad","/ps-http","/ps-limit"};
    const ide_provider_result expected[]={IDE_PROVIDER_OK,IDE_PROVIDER_OK,
        IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_HTTP_STATUS,IDE_PROVIDER_LIMIT};
    char url[512];
    ide_provider_error error={IDE_PROVIDER_HTTP_STATUS,999};
    for (size_t i=0;i<sizeof paths/sizeof *paths;++i) {
        int n=snprintf(url,sizeof url,"%s%s",base,paths[i]);
        CHECK(n>0 && (size_t)n<sizeof url);
        libai_ollama_runtime_context result={1,99};
        CHECK(libai_ollama_runtime_query(url,5000,selected,NULL,&result,&error)==expected[i]);
        CHECK(error.code==expected[i] && error.http_status==(i==3?503:0));
        CHECK(i==0 ? result.loaded && result.runtime_limit==32768 :
            i==1 ? !result.loaded && !result.runtime_limit :
            result.loaded && result.runtime_limit==99);
    }
    ide_cancel cancel;
    ide_cancel_init(&cancel); ide_cancel_request(&cancel);
    libai_ollama_runtime_context result={1,99};
    CHECK(libai_ollama_runtime_query(url,5000,selected,&cancel,&result,&error)==IDE_PROVIDER_CANCELLED &&
        error.code==IDE_PROVIDER_CANCELLED && !error.http_status && result.loaded && result.runtime_limit==99);
    CHECK(libai_ollama_runtime_query(url,5000,(ide_provider_text){"",0},NULL,&result,&error)==IDE_PROVIDER_INVALID &&
        error.code==IDE_PROVIDER_INVALID && !error.http_status && result.runtime_limit==99);
    ide_http_cleanup();
    return 0;
}
int main(int argc,char **argv)
{
    if (offline()) return 1;
    if (argc==1) return 0;
    CHECK(argc==2);
    return network(argv[1]);
}
