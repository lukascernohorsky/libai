/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while (0)
static const char selected_name[]="mistral3:latest";
static const ide_provider_text selected={selected_name,sizeof selected_name-1};
static const char good[]=
    "{\"model_info\":{\"llama.context_length\":4096,"
    "\"mistral3.context_length\":393216,\"general.architecture\":\"mistral3\"},"
    "\"serving_context_length\":65536,"
    "\"projector_info\":{\"mistral3.context_length\":1024},"
    "\"parameters\":\"num_ctx 2048\"}";
static ide_provider_result decode(const char *json,libai_ollama_model_context *out)
{
    return libai_ollama_model_context_decode(json,strlen(json),out);
}
static int offline(void)
{
    libai_ollama_model_context m={99,88};
    CHECK(decode(good,&m)==IDE_PROVIDER_OK && m.model_limit==393216 && m.serving_limit==65536);
    /* Observed model maximum and per-request serving configuration are not
     * the selected request, nor the actually loaded /api/ps allocation. */
    libai_context_session s=libai_context_session_begin(0,32768);
    CHECK(!libai_context_session_observe_completion(&s,16384,
        (libai_token_usage){6144,7,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    libai_context_report report;
    CHECK(!libai_context_session_report(&s,4096,&report) && report.used_percent==50 &&
        report.effective_capacity==16384 && s.metadata.requested_runtime_limit==32768);
    CHECK(decode("{\"model_info\":{\"general.\\u0061rchitecture\":\"ll\\u0061ma\","
        "\"llama.context_\\u006cength\":8192}}",&m)==IDE_PROVIDER_OK &&
        m.model_limit==8192 && !m.serving_limit);
    const char *unknown[]={
        "{\"model_info\":{}}",
        "{\"model_info\":null}",
        "{\"details\":{\"family\":\"llama\"},\"parameters\":\"num_ctx 8192\"}",
        "{\"model_info\":{\"llama.context_length\":8192},\"details\":{\"family\":\"llama\"}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"qwen2.context_length\":8192}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":0},\"serving_context_length\":0}"
    };
    for (size_t i=0;i<sizeof unknown/sizeof *unknown;++i) {
        m=(libai_ollama_model_context){99,88};
        CHECK(decode(unknown[i],&m)==IDE_PROVIDER_OK && !m.model_limit && !m.serving_limit);
    }
    CHECK(decode("{\"serving_context_length\":32768}",&m)==IDE_PROVIDER_OK &&
        !m.model_limit && m.serving_limit==32768);
    CHECK(decode("{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":8192},"
        "\"serving_context_length\":16384}",&m)==IDE_PROVIDER_OK &&
        m.model_limit==8192 && m.serving_limit==16384); /* report, don't clamp */
    char max[256];
    int n=snprintf(max,sizeof max,
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":%zu},"
        "\"serving_context_length\":%zu}",SIZE_MAX,SIZE_MAX);
    CHECK(n>0 && (size_t)n<sizeof max && decode(max,&m)==IDE_PROVIDER_OK &&
        m.model_limit==SIZE_MAX && m.serving_limit==SIZE_MAX);
    const char *bad[]={
        "{}", "[]", "{\"model_info\":[]}", "{\"model_info\":true}",
        "{\"details\":null}",
        "{\"model_info\":{\"general.architecture\":42}}",
        "{\"model_info\":{\"general.architecture\":\"\"}}",
        "{\"model_info\":{\"general.architecture\":\"a\\u0000b\"}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":-1}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":\"8192\"}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":1.5}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":1e4}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":null}}",
        "{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":18446744073709551616}}",
        ("{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":8192,"
            "\"llama.context_\\u006cength\":4096}}"),
        "{\"model_info\":{\"general.architecture\":\"llama\",\"general.architectur\\u0065\":\"mistral3\"}}",
        "{\"model_info\":{},\"model_\\u0069nfo\":{}}",
        "{\"model_info\":{},\"serving_context_length\":-1}",
        "{\"model_info\":{},\"serving_context_length\":\"4096\"}",
        "{\"model_info\":{},\"serving_context_length\":1.5}",
        "{\"model_info\":{},\"serving_context_length\":18446744073709551616}",
        "{\"model_info\":{},\"serving_context_length\":1,\"serving_context_\\u006cength\":2}",
        "{\"model_info\":{},\"other\":{\"key\":1,\"k\\u0065y\":2}}",
        "{\"model_info\":{},\"error\":\"not available\"}",
        "{\"details\":{},\"error\":\"not available\"}",
        "{\"error\":42}",
        "{\"model_info\":{\"general.architecture\":\"llama\"}"
    };
    for (size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        m=(libai_ollama_model_context){99,88};
        CHECK(decode(bad[i],&m)==IDE_PROVIDER_PROTOCOL && m.model_limit==99 && m.serving_limit==88);
    }
    CHECK(decode("{\"error\":\"model unavailable\"}",&m)==IDE_PROVIDER_REMOTE &&
        m.model_limit==99 && m.serving_limit==88);
    CHECK(decode(good,NULL)==IDE_PROVIDER_INVALID);
    return 0;
}
static int network(const char *base)
{
    CHECK(ide_http_init()==0);
    const char *paths[]={"/api/show","/show-empty","/show-bad","/show-http","/show-limit",
        "/show-remote","/show-escaped"};
    const ide_provider_result expected[]={IDE_PROVIDER_OK,IDE_PROVIDER_OK,IDE_PROVIDER_PROTOCOL,
        IDE_PROVIDER_HTTP_STATUS,IDE_PROVIDER_LIMIT,IDE_PROVIDER_REMOTE,IDE_PROVIDER_OK};
    char url[512];
    ide_provider_error error={IDE_PROVIDER_HTTP_STATUS,999};
    for (size_t i=0;i<sizeof paths/sizeof *paths;++i) {
        int n=snprintf(url,sizeof url,"%s%s",base,paths[i]);
        CHECK(n>0 && (size_t)n<sizeof url);
        libai_ollama_model_context result={99,88};
        ide_provider_text model=i==6?(ide_provider_text){"a\"b\\c",5}:selected;
        CHECK(libai_ollama_model_context_query(url,5000,model,NULL,&result,&error)==expected[i]);
        CHECK(error.code==expected[i] && error.http_status==(i==3?503:0));
        CHECK(i==0 || i==6 ? result.model_limit==393216 && result.serving_limit==65536 :
            i==1 ? !result.model_limit && !result.serving_limit :
            result.model_limit==99 && result.serving_limit==88);
    }
    ide_cancel cancel;
    ide_cancel_init(&cancel); ide_cancel_request(&cancel);
    libai_ollama_model_context result={99,88};
    CHECK(libai_ollama_model_context_query(url,5000,selected,&cancel,&result,&error)==IDE_PROVIDER_CANCELLED &&
        error.code==IDE_PROVIDER_CANCELLED && !error.http_status && result.model_limit==99 && result.serving_limit==88);
    const ide_provider_text invalid[]={{"",0},{"a\0b",3},{"\xc0\xaf",2},{"a\nb",3}};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;++i)
        CHECK(libai_ollama_model_context_query(url,5000,invalid[i],NULL,&result,&error)==IDE_PROVIDER_INVALID &&
            error.code==IDE_PROVIDER_INVALID && !error.http_status && result.model_limit==99 && result.serving_limit==88);
    CHECK(libai_ollama_model_context_query(url,0,selected,NULL,&result,&error)==IDE_PROVIDER_INVALID &&
        error.code==IDE_PROVIDER_INVALID && !error.http_status);
    CHECK(libai_ollama_model_context_query(url,5000,selected,NULL,NULL,&error)==IDE_PROVIDER_INVALID &&
        error.code==IDE_PROVIDER_INVALID && !error.http_status);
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
