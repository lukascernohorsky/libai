/* SPDX-License-Identifier: Apache-2.0 */
#ifdef LIBAI_TEST_INSTALLED_HEADERS
#include <libai/libai.h>
#include <libai/libai.h>
#include <libai/ollama_json.h>
#include <libai/llama_json.h>
#else
#include "libai.h"
#include "libai.h"
#include "ollama_json.h"
#include "llama_json.h"
#endif
/* Consumers select optional features through their advertised macros,
 * not just by testing whether the corresponding declarations compile. */
#if LIBAI_HAVE_CONTEXT_USED_PERCENT != 1 || LIBAI_HAVE_CONTEXT_REPORT != 1 || \
    LIBAI_HAVE_CONTEXT_APPEND_PLAN != 1 || LIBAI_HAVE_CONTEXT_SESSION != 1 || \
    LIBAI_HAVE_CONTEXT_SESSION_COMPLETION != 1 || LIBAI_HAVE_CONTEXT_CALIBRATION != 1 || \
    LIBAI_HAVE_CONTEXT_PROMPT_SIZE != 1 || LIBAI_HAVE_CONVERSATION_SNAPSHOT != 1 || LIBAI_HAVE_CONVERSATION_SNAPSHOT_PAGE != 1 || LIBAI_HAVE_USAGE_SUMMARY != 1 || \
    LIBAI_HAVE_USAGE_SUMMARY_MERGE != 1 || LIBAI_HAVE_OLLAMA_GENERATION_OPTIONS != 1 || \
    LIBAI_HAVE_OLLAMA_RUNTIME_CONTEXT != 1 || LIBAI_HAVE_OLLAMA_MODEL_CONTEXT != 1 || LIBAI_HAVE_TEXT_METADATA_FRAMES != 1 || LIBAI_HAVE_SAMPLING_OPTIONS != 1 || LIBAI_HAVE_JSON_OBJECT_RESPONSE != 1 || LIBAI_HAVE_STOP_SEQUENCES != 1 || LIBAI_HAVE_COMPLETION_CACHE_DETAILS != 1 || LIBAI_HAVE_LLAMA_GENERATION_OPTIONS != 1 || LIBAI_HAVE_LLAMA_MODELS_DECODE != 1 || \
    LIBAI_HAVE_MODEL_LIST != 1 || LIBAI_HAVE_MODEL_LIST_MEASURE != 1 || \
    LIBAI_HAVE_MODEL_LIST_COPY_ID != 1 || LIBAI_HAVE_MODEL_LIST_SEARCH != 1 || \
    LIBAI_HAVE_MODEL_LIST_FILTER_ROWS != 1 || LIBAI_HAVE_MODEL_LIST_FILTER_INDEX != 1 || \
    LIBAI_HAVE_MODEL_LIST_FILTER_INDICES != 1 || LIBAI_HAVE_MODEL_LIST_FILTER_PAGE != 1 || LIBAI_HAVE_MODEL_LIST_QUERY != 1 || LIBAI_HAVE_MODEL_LIST_QUERY_MAP != 1 || LIBAI_HAVE_MODEL_LIST_QUERY_NAVIGATION != 1 || LIBAI_HAVE_MODEL_LIST_QUERY_SELECTION != 1 || LIBAI_HAVE_MODEL_LIST_REFRESH_VIEW != 1 || LIBAI_HAVE_MODEL_LIST_SORTED_INDICES != 1 || \
    LIBAI_HAVE_MODEL_LIST_RANKED_INDICES != 1 || LIBAI_HAVE_MODEL_LIST_RANKED_PAGE != 1 || LIBAI_HAVE_MODEL_LIST_RANKED_NAVIGATION != 1 || LIBAI_HAVE_MODEL_LIST_RANKED_SELECTION != 1 || LIBAI_HAVE_MODEL_LIST_REFRESH_RANKED_VIEW != 1 || LIBAI_HAVE_MODEL_LIST_MAPPED_ROW != 1 || LIBAI_HAVE_MODEL_LIST_SELECTION != 1 || \
    LIBAI_HAVE_MODEL_LIST_MAPPED_SELECTION != 1 || LIBAI_HAVE_MODEL_LIST_UNIQUE_MAP != 1 || \
    LIBAI_HAVE_MODEL_LIST_PAGE_PLAN != 1 || LIBAI_HAVE_MODEL_LIST_REFRESH_PAGED_VIEW != 1 || \
    LIBAI_HAVE_MODEL_LIST_REFRESH != 1 || \
    LIBAI_HAVE_MODEL_LIST_STABLE_REFRESH != 1 || LIBAI_HAVE_TEXT_CAPTURE != 1 || LIBAI_HAVE_TEXT_CAPTURE_TEE != 1 || LIBAI_HAVE_TEXT_METRICS != 1 || LIBAI_HAVE_TEXT_OUTPUT != 1 || LIBAI_HAVE_UTF8_PAGES != 1
#error Missing public API feature declarations
#endif
#include <string.h>
#include <stdio.h>

static int model_sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    size_t *count=arg;
    if (event!=IDE_PROVIDER_MODEL || text.len!=5 || memcmp(text.data,"local",5)) return -1;
    ++*count;
    return 0;
}
static ide_provider_result completion_reply(void *arg,
    const ide_provider_request *request,ide_provider_sink sink,void *context)
{
    size_t *calls=arg;
    ++*calls;
    *request->usage=(libai_token_usage){5,2,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"\xc4",1},context) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"\x8d",1},context) ||
        sink(IDE_PROVIDER_DONE,(ide_provider_text){0},context)) return IDE_PROVIDER_SINK;
    return IDE_PROVIDER_OK;
}
int main(void)
{
    ide_provider_request req = {0};
    req.operation = IDE_PROVIDER_CHAT;
    char version[48];
    int version_len=snprintf(version,sizeof version,"%u.%u.%u",
        (unsigned)LIBAI_API_VERSION_MAJOR,(unsigned)LIBAI_API_VERSION_MINOR,
        (unsigned)LIBAI_API_VERSION_PATCH);
    if (version_len<0 || (size_t)version_len>=sizeof version ||
        strcmp(version,LIBAI_API_VERSION_STRING))
        return 1;
#ifdef LIBAI_TEST_PACKAGE_VERSION
    if (strcmp(LIBAI_TEST_PACKAGE_VERSION,LIBAI_API_VERSION_STRING)) {
        fprintf(stderr,"Package API version does not match the header\n");
        return 1;
    }
#endif
    if (req.operation != IDE_PROVIDER_CHAT)
        return 1;
    libai_context_budget budget = {1024, 256, 128};
    libai_model_context model = {4096, 1024};
    ide_provider provider = {0};
    size_t tokens = 0;
    if (libai_context_remaining(budget, &tokens) || tokens != 640)
        return 1;
    if (libai_model_context_effective(model) != 1024 ||
        libai_context_warn(model, 896, 128, 0) != 0)
        return 1;
    if (libai_estimate_tokens(17) != 5 ||
        libai_estimate_calibrated(100, 8, 2, &tokens) || tokens != 25 ||
        libai_estimate_calibrated(480000, 480000, 128000, &tokens) || tokens != 128000 ||
        libai_estimate_calibrated(SIZE_MAX, SIZE_MAX, SIZE_MAX, &tokens) || tokens != SIZE_MAX)
        return 1;
    if (libai_provider_capabilities(&provider) != 0)
        return 1;
    /* Compile and link ordinary consumers of the newly published API using
     * only the umbrella header, including the staged install layout. */
    libai_context_session session=libai_context_session_begin(393216,32768);
    libai_context_report report;
    libai_context_append_plan plan;
    if (libai_context_session_observe_completion(&session,32768,
            (libai_token_usage){14336,0,LIBAI_USAGE_INPUT}) ||
        libai_context_session_report(&session,4096,&report) ||
        !report.utilization_known || report.used_percent!=50 ||
        libai_context_session_plan(&session,4096,16000,&plan) ||
        plan.status!=LIBAI_CONTEXT_APPEND_RECLAIM || plan.reclaim_tokens!=1664)
        return 2;
    if (libai_context_session_invalidate_usage(&session) ||
        libai_context_session_report(&session,4096,&report) ||
        report.utilization_known || report.effective_capacity!=32768)
        return 2;
    const char runtime_json[]="{\"models\":[{\"name\":\"local\",\"context_length\":32768}]}";
    libai_ollama_runtime_context runtime={0};
    if (libai_ollama_runtime_decode(runtime_json,sizeof runtime_json-1,
        (ide_provider_text){"local",5},&runtime) || !runtime.loaded || runtime.runtime_limit!=32768)
        return 2;
    const char model_json[]="{\"model_info\":{\"general.architecture\":\"llama\",\"llama.context_length\":393216},\"serving_context_length\":65536}";
    libai_ollama_model_context model_info={0};
    ide_provider_error model_error={IDE_PROVIDER_OK,0};
    if (libai_ollama_model_context_decode(model_json,sizeof model_json-1,&model_info) ||
        model_info.model_limit!=393216 || model_info.serving_limit!=65536 ||
        libai_ollama_model_context_query(NULL,5000,(ide_provider_text){"local",5},NULL,&model_info,
            &model_error)!=IDE_PROVIDER_INVALID || model_error.code!=IDE_PROVIDER_INVALID ||
        model_info.model_limit!=393216 || model_info.serving_limit!=65536)
        return 2;
    ide_json_token token_workspace[64];
    char visible[16],diagnostic[16];
    ide_ollama_reply oreply;
    ide_llama_reply lreply;
    int metadata;
    const char oframe[]="{\"message\":{\"thinking\":\"not-output\"},\"done\":false}";
    const char lframe[]="{\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"not-output\"},\"finish_reason\":null}]}";
    if (libai_ollama_decode_frame(oframe,sizeof oframe-1,token_workspace,64,visible,sizeof visible,
            diagnostic,sizeof diagnostic,&oreply,&metadata) || !metadata || oreply.has_content ||
        libai_llama_decode_frame(lframe,sizeof lframe-1,1,token_workspace,64,visible,sizeof visible,&lreply,
            &metadata) || !metadata || lreply.has_content)
        return 2;
    libai_ollama_generation_config ollama={{NULL,5000,NULL},{32768,4096}};
    libai_llama_generation_config llama={{NULL,5000,NULL},{4096}};
    ide_provider a=libai_ollama_provider_generation(&ollama);
    ide_provider b=libai_llama_provider_generation(&llama);
    unsigned all=LIBAI_CAP_MODELS|LIBAI_CAP_CHAT|LIBAI_CAP_STREAM;
    if (a.context!=&ollama || b.context!=&llama ||
        libai_provider_capabilities(&a)!=all || libai_provider_capabilities(&b)!=all ||
        libai_ollama_config_capabilities(&ollama.transport) ||
        libai_llama_config_capabilities(&llama.transport))
        return 3;
    ide_chat_text name={"local",5};
    ide_chat_message message={IDE_CHAT_USER,{"hi",2}};
    char json[512]; size_t len;
    if (libai_ollama_request_options(name,&message,1,1,ollama.generation,json,sizeof json,&len) ||
        len!=strlen(json) || !strstr(json,"\"num_ctx\":32768") ||
        !strstr(json,"\"num_predict\":4096"))
        return 4;
    if (libai_llama_request_options(name,&message,1,0,llama.generation,json,sizeof json,&len) ||
        len!=strlen(json) || !strstr(json,"\"max_tokens\":4096"))
        return 5;
    libai_sampling_options sample={LIBAI_SAMPLING_TEMPERATURE|LIBAI_SAMPLING_SEED,0,0,0,0};
    libai_ollama_sampling_config osample={ollama.transport,ollama.generation,sample};
    libai_llama_sampling_config lsample={llama.transport,llama.generation,sample};
    ide_provider oa=libai_ollama_provider_sampling(&osample),lb=libai_llama_provider_sampling(&lsample);
    if (!libai_sampling_options_valid(sample) || oa.context!=&osample || lb.context!=&lsample ||
        libai_provider_capabilities(&oa)!=all || libai_provider_capabilities(&lb)!=all ||
        libai_ollama_request_sampling(name,&message,1,1,osample.generation,sample,json,sizeof json,&len) ||
        !strstr(json,"\"num_predict\":4096,\"temperature\":0.000,\"seed\":0") ||
        libai_llama_request_sampling(name,&message,1,0,lsample.generation,sample,json,sizeof json,&len) ||
        !strstr(json,"\"max_tokens\":4096,\"temperature\":0.000,\"seed\":0"))
        return 5;
    libai_ollama_format_config ofmt={ollama.transport,ollama.generation,sample,LIBAI_RESPONSE_JSON_OBJECT};
    libai_llama_format_config lfmt={llama.transport,llama.generation,sample,LIBAI_RESPONSE_JSON_OBJECT};
    oa=libai_ollama_provider_format(&ofmt);lb=libai_llama_provider_format(&lfmt);
    if (!libai_response_format_valid(ofmt.format) || oa.context!=&ofmt || lb.context!=&lfmt ||
        libai_provider_capabilities(&oa)!=all || libai_provider_capabilities(&lb)!=all ||
        libai_ollama_request_format(name,&message,1,1,ofmt.generation,sample,ofmt.format,json,sizeof json,&len) ||
        !strstr(json,"\"format\":\"json\"") ||
        libai_llama_request_format(name,&message,1,0,lfmt.generation,sample,lfmt.format,json,sizeof json,&len) ||
        !strstr(json,"\"response_format\":{\"type\":\"json_object\"}") ||
        libai_json_object_validate((ide_provider_text){"{}",2})!=IDE_PROVIDER_OK ||
        libai_json_object_validate((ide_provider_text){"[]",2})!=IDE_PROVIDER_PROTOCOL)
        return 5;
    const ide_chat_text stop_item={"END",3};
    const libai_stop_sequences stop={&stop_item,1};
    libai_ollama_stop_config ostop={ofmt,stop};
    libai_llama_stop_config lstop={lfmt,stop};
    oa=libai_ollama_provider_stop(&ostop);lb=libai_llama_provider_stop(&lstop);
    if (!libai_stop_sequences_valid(stop) || oa.context!=&ostop || lb.context!=&lstop ||
        libai_provider_capabilities(&oa)!=all || libai_provider_capabilities(&lb)!=all ||
        libai_ollama_request_stop(name,&message,1,1,ofmt.generation,sample,ofmt.format,stop,json,sizeof json,&len) ||
        !strstr(json,"\"stop\":[\"END\"]}") ||
        libai_llama_request_stop(name,&message,1,0,lfmt.generation,sample,lfmt.format,stop,json,sizeof json,&len) ||
        !strstr(json,"\"stop\":[\"END\"],\"response_format\""))
        return 5;
    libai_completion_details detail={{42,7,3},30,1};
    size_t uncached=99;
    if (libai_completion_uncached_input(&detail,&uncached) || uncached!=12 ||
        libai_ollama_execute_detailed(&ostop,NULL,&detail,NULL,NULL)!=IDE_PROVIDER_INVALID || detail.cached_input_known || detail.usage.known ||
        libai_llama_execute_detailed(&lstop,NULL,&detail,NULL,NULL)!=IDE_PROVIDER_INVALID || detail.cached_input_known || detail.usage.known)
        return 5;
    /* Restore the ordinary compatible request for the legacy sizing check. */
    if (libai_llama_request_options(name,&message,1,0,llama.generation,json,sizeof json,&len)) return 5;
    if (!LIBAI_HAVE_CHAT_REQUEST_MEASURE ||
        libai_llama_request_options(name,&message,1,0,llama.generation,NULL,0,&tokens) || tokens!=len ||
        libai_ollama_request_options(name,&message,1,1,ollama.generation,NULL,0,&tokens) || !tokens)
        return 5;
    const char models[]="{\"data\":[{\"id\":\"local\"}]}";
    size_t count=0;
    if (libai_llama_models_decode(models,sizeof models-1,model_sink,&count) || count!=1)
        return 6;
    libai_model_list_size needed={0};
    if (libai_llama_models_decode(models,sizeof models-1,libai_model_list_measure,&needed) ||
        needed.entry_count!=1 || needed.text_bytes!=6)
        return 7;
    char model_storage[16];
    libai_model_list_entry model_entries[1];
    libai_model_list model_list=libai_model_list_begin(model_storage,sizeof model_storage,model_entries,1);
    ide_provider_text model_id;
    if (libai_llama_models_decode(models,sizeof models-1,libai_model_list_sink,&model_list) ||
        model_list.count!=1 || libai_model_list_get(&model_list,0,&model_id) ||
        model_id.len!=5 || strcmp(model_id.data,"local"))
        return 7;
    libai_model_selection selected;
    if (libai_model_list_select(&model_list,(ide_provider_text){"local",5},0,&selected) ||
        selected.kind!=LIBAI_MODEL_SELECTION_EXACT || selected.index!=0 ||
        strcmp(selected.id.data,"local"))
        return 8;
    char saved_id[6];
    size_t saved_bytes=0;
    if (libai_model_list_copy_id(&model_list,selected.index,saved_id,sizeof saved_id,&saved_bytes) ||
        saved_bytes!=6 || strcmp(saved_id,"local"))
        return 9;
    size_t match=0;
    if (libai_model_list_search(&model_list,(ide_provider_text){"oca",3},0,&match)!=1 || match!=0)
        return 10;
    size_t rows=0;
    if (libai_model_list_filter_count(&model_list,(ide_provider_text){"oca",3},&rows) || rows!=1 ||
        libai_model_list_filter_row(&model_list,(ide_provider_text){"oca",3},0,&match)!=1 || match!=0)
        return 11;
    size_t row=SIZE_MAX;
    if (libai_model_list_filter_index(&model_list,(ide_provider_text){"oca",3},0,&row)!=1 || row!=0)
        return 12;
    size_t mapping[1],mapping_count=0;
    if (libai_model_list_filter_indices(&model_list,(ide_provider_text){"oca",3},mapping,1,&mapping_count) ||
        mapping_count!=1 || mapping[0]!=0)
        return 13;
    size_t page_written=0,page_total=0;
    if (libai_model_list_filter_page(&model_list,(ide_provider_text){"oca",3},0,mapping,1,
        &page_written,&page_total) || page_written!=1 || page_total!=1 || mapping[0]!=0)
        return 24;
    if (libai_model_list_query_page(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE | LIBAI_MODEL_QUERY_PREFIX,0,mapping,1,
        &page_written,&page_total) || page_written!=1 || page_total!=1 || mapping[0]!=0)
        return 25;
    if (libai_model_list_query_sorted_indices(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE | LIBAI_MODEL_QUERY_PREFIX,mapping,1,&mapping_count) ||
        mapping_count!=1 || mapping[0]!=0) return 26;
    if (libai_model_list_query_ranked_indices(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,mapping,1,&mapping_count) ||
        mapping_count!=1 || mapping[0]!=0) return 35;
    if (libai_model_list_query_ranked_page(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,0,mapping,1,&page_written,&page_total) ||
        page_written!=1 || page_total!=1 || mapping[0]!=0) return 36;
    if (libai_model_list_query_ranked_row(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,0,&row)!=1 || row!=0 ||
        libai_model_list_query_ranked_index(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,0,&row)!=1 || row!=0 ||
        libai_model_list_query_ranked_select(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,(ide_provider_text){"local",5},0,&selected,&row) ||
        selected.kind!=LIBAI_MODEL_SELECTION_EXACT || selected.index!=0 || row!=0) return 37;
    if (libai_model_list_query_row(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,0,&row)!=1 || row!=0 ||
        libai_model_list_query_index(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,0,&row)!=1 || row!=0) return 27;
    if (libai_model_list_query_select(&model_list,(ide_provider_text){"LOC",3},
        LIBAI_MODEL_QUERY_ASCII_ICASE,(ide_provider_text){"local",5},0,&selected,&row) ||
        selected.kind!=LIBAI_MODEL_SELECTION_EXACT || selected.index!=0 || row!=0) return 28;
    if (libai_model_list_sorted_indices(&model_list,(ide_provider_text){0},mapping,1,&mapping_count) ||
        mapping_count!=1 || mapping[0]!=0) return 14;
    if (libai_model_list_mapped_row(&model_list,mapping,mapping_count,0,&row)!=1 || row!=0) return 15;
    if (libai_model_list_select_mapped(&model_list,mapping,mapping_count,
        (ide_provider_text){"local",5},0,&selected,&row) ||
        selected.kind!=LIBAI_MODEL_SELECTION_EXACT || selected.index!=0 ||
        row!=0 || strcmp(selected.id.data,"local")) return 16;
    if (libai_model_list_unique_map(&model_list,mapping,&mapping_count) ||
        mapping_count!=1 || mapping[0]!=0) return 17;
    char spare_storage[16];
    libai_model_list_entry spare_entries[1];
    libai_model_list spare=libai_model_list_begin(spare_storage,sizeof spare_storage,spare_entries,1);
    if (libai_model_list_refresh(&model_list,&spare,libai_llama_models_decode,
        models,sizeof models-1) || model_list.text!=spare_storage ||
        model_list.count!=1 || spare.text!=model_storage || spare.count ||
        libai_model_list_get(&model_list,0,&model_id) || strcmp(model_id.data,"local"))
        return 18;
    {
        int changed=-1;
        const char *before=model_id.data;
        if (libai_model_list_refresh_if_changed(&model_list,&spare,
            libai_llama_models_decode,models,sizeof models-1,&changed) ||
            changed || libai_model_list_get(&model_list,0,&model_id) ||
            model_id.data!=before || strcmp(model_id.data,"local")) return 117;
        libai_model_list_view view={0};
        if (libai_model_list_refresh_view(&model_list,&spare,libai_llama_models_decode,
            models,sizeof models-1,(ide_provider_text){"LOC",3},
            LIBAI_MODEL_QUERY_ASCII_ICASE,0,mapping,1,model_id,0,
            &view)!=IDE_PROVIDER_OK || view.changed || view.total!=1 ||
            view.written!=1 || mapping[0]!=0 || view.selected_row!=0 ||
            view.selection.id.data!=before) return 118;
        if (libai_model_list_refresh_ranked_view(&model_list,&spare,libai_llama_models_decode,
            models,sizeof models-1,(ide_provider_text){"LOC",3},
            LIBAI_MODEL_QUERY_ASCII_ICASE,0,mapping,1,model_id,0,
            &view)!=IDE_PROVIDER_OK || view.changed || view.total!=1 ||
            view.written!=1 || mapping[0]!=0 || view.selected_row!=0 ||
            view.selection.id.data!=before) return 119;
        libai_model_list_paged_view paged;
        if (libai_model_list_refresh_paged_view(&model_list,&spare,libai_llama_models_decode,
            models,sizeof models-1,(ide_provider_text){"LOC",3},LIBAI_MODEL_QUERY_ASCII_ICASE,
            SIZE_MAX,mapping,1,model_id,0,0,&paged)!=IDE_PROVIDER_OK ||
            paged.view.changed || paged.view.total!=1 || paged.view.written!=1 ||
            paged.view.selection.id.data!=before || paged.page.offset!=0 ||
            paged.page.pages!=1 || paged.page.selected_in_page!=0 || mapping[0]!=0) return 128;
        if (libai_model_list_refresh_ranked_paged_view(&model_list,&spare,libai_llama_models_decode,
            models,sizeof models-1,(ide_provider_text){"LOC",3},LIBAI_MODEL_QUERY_ASCII_ICASE,
            SIZE_MAX,mapping,1,model_id,0,1,&paged)!=IDE_PROVIDER_OK ||
            paged.view.changed || paged.view.selected_row!=0 || paged.page.number!=0 ||
            paged.page.written!=1 || paged.page.selected_in_page!=0) return 129;
    }
    libai_usage_summary summary={0};
    libai_token_usage cumulative;
    if (libai_usage_summary_add(&summary,(libai_token_usage){9,4,3}) ||
        libai_usage_summary_add(&summary,(libai_token_usage){11,99,LIBAI_USAGE_INPUT}) ||
        libai_usage_summary_complete(&summary,&cumulative) ||
        summary.completions!=2 || summary.output_measured!=1 || summary.output_tokens!=4 ||
        cumulative.known!=LIBAI_USAGE_INPUT || cumulative.input!=20)
        return 19;
    libai_context_calibration calibration={0};
    if (libai_context_calibration_observe(&calibration,100,(libai_token_usage){25,4,3})!=1 ||
        libai_context_calibration_observe(&calibration,200,(libai_token_usage){80,0,LIBAI_USAGE_INPUT})!=1 ||
        libai_context_calibration_estimate(&calibration,100,&tokens) || tokens!=35)
        return 20;
    const ide_provider_message prompt[]={
        {IDE_PROVIDER_SYSTEM,{"Help",4}},
        {IDE_PROVIDER_USER,{"Hi",2}},
        {IDE_PROVIDER_ASSISTANT,{"",0}}
    };
    libai_context_prompt_size prompt_size;
    if (libai_context_measure_prompt(prompt,3,&prompt_size) ||
        prompt_size.messages!=3 || prompt_size.text_bytes!=6 ||
        prompt_size.system_bytes!=4 || prompt_size.user_bytes!=2 ||
        prompt_size.assistant_messages!=1 || prompt_size.assistant_bytes!=0)
        return 21;
    libai_conversation_snapshot conversation={0};
    libai_conversation_snapshot_size conversation_need={0};
    ide_provider_message copied_prompt[3]={0};
    char conversation_bytes[9]={0};
    libai_conversation_page conversation_page={0};
    if (libai_conversation_snapshot_copy(prompt,3,NULL,0,NULL,0,&conversation,&conversation_need)!=
        LIBAI_CONVERSATION_SNAPSHOT_SHORT || conversation.count || conversation_need.storage_bytes!=9 ||
        libai_conversation_snapshot_copy(prompt,3,copied_prompt,3,conversation_bytes,sizeof conversation_bytes,
            &conversation,&conversation_need)!=LIBAI_CONVERSATION_SNAPSHOT_OK ||
        conversation.messages!=copied_prompt || conversation.count!=3 || conversation.size.prompt.scalars!=6 ||
        memcmp(conversation_bytes,"Help\0Hi\0\0",9) ||
        libai_conversation_snapshot_page(&conversation,1,2,&conversation_page) ||
        conversation_page.messages!=copied_prompt+1 || conversation_page.offset!=1 || conversation_page.count!=2 ||
        conversation_page.size.user_scalars!=2 || conversation_page.size.size.assistant_messages!=1 ||
        !conversation_page.last) return 131;
    libai_usage_summary separate={0};
    if (libai_usage_summary_add(&separate,(libai_token_usage){10,3,3}) ||
        libai_usage_summary_merge(&summary,&separate) ||
        summary.completions!=3 || summary.input_tokens!=30 ||
        summary.output_measured!=2 || summary.output_tokens!=7 ||
        separate.completions!=1)
        return 22;
    libai_usage_summary invalid={1,0,1,7,5};
    cumulative=(libai_token_usage){99,99,3};
    if (libai_usage_summary_valid(&invalid) ||
        libai_usage_summary_add(&invalid,(libai_token_usage){2,3,3})!=-1 ||
        libai_usage_summary_complete(&invalid,&cumulative)!=-1 ||
        cumulative.known || cumulative.input || cumulative.output ||
        invalid.completions!=1 || invalid.input_measured || invalid.input_tokens!=7)
        return 23;
    libai_cache_summary cache_summary={0};
    libai_completion_details cache_result={{9,4,3},3,1}, cache_total;
    if (libai_cache_summary_add(&cache_summary,&cache_result) ||
        libai_cache_summary_complete(&cache_summary,&cache_total) ||
        libai_completion_uncached_input(&cache_total,&tokens) || tokens!=6 ||
        cache_summary.paired_measured!=1 || cache_total.cached_input!=3)
        return 119;
    libai_cache_report cache_report;
    if (libai_cache_summary_report(&cache_summary,&cache_report) ||
        !cache_report.measured_known || !cache_report.complete || !cache_report.ratio_known ||
        cache_report.measured!=1 || cache_report.input_tokens!=9 ||
        cache_report.cached_tokens!=3 || cache_report.uncached_tokens!=6)
        return 120;
    char captured[4];
    libai_text_capture capture;
    ide_provider_text captured_view;
    if (libai_text_capture_init(&capture,captured,sizeof(captured)) ||
        libai_text_capture_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"abc",3},&capture) ||
        libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&capture) ||
        libai_text_capture_finish(&capture,IDE_PROVIDER_OK,&captured_view) ||
        captured_view.len!=3 || strcmp(captured_view.data,"abc"))
        return 121;
    libai_text_meter meter={0};
    libai_text_metrics metrics;
    libai_text_capture_tee tee={&capture,libai_text_meter_sink,&meter};
    if (libai_text_capture_reset(&capture) ||
        libai_text_capture_tee_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"a\nb",3},&tee) ||
        libai_text_capture_tee_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&tee) ||
        libai_text_capture_finish(&capture,IDE_PROVIDER_OK,&captured_view) ||
        libai_text_meter_finish(&meter,IDE_PROVIDER_OK,&metrics) ||
        captured_view.len!=3 || metrics.bytes!=3 || metrics.line_breaks!=1 || metrics.lines!=2)
        return 122;
    libai_text_output output;
    libai_text_output_result output_result;
    if (libai_text_output_init(&output,captured,sizeof(captured),NULL,NULL) ||
        libai_text_output_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"a\nb",3},&output) ||
        libai_text_output_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&output) ||
        libai_text_output_finish(&output,IDE_PROVIDER_OK,&output_result) ||
        !output_result.has_text || output_result.text.len!=3 || output_result.metrics.lines!=2)
        return 123;
    libai_text_completion completed;
    if (!LIBAI_HAVE_TEXT_COMPLETION_EXECUTE ||
        libai_text_completion_execute(NULL,NULL,&output,&completed)!=IDE_PROVIDER_INVALID ||
        completed.output.has_text || completed.scalars || completed.usage.known ||
        completed.error.code!=IDE_PROVIDER_INVALID)
        return 124;
    size_t completion_calls=0;
    ide_provider local={.context=&completion_calls,.chat=completion_reply};
    const ide_provider_message completion_message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request explicit_request={.operation=IDE_PROVIDER_CHAT,
        .model={"local",5},.messages=&completion_message,.count=1};
    libai_text_completion_summary period={0},combined={0};
    if (!LIBAI_HAVE_TEXT_COMPLETION_SUMMARY ||
        libai_text_output_init(&output,captured,sizeof captured,NULL,NULL))
        return 125;
    const ide_provider_result result=libai_text_completion_execute(&local,
        &explicit_request,&output,&completed);
    if (result!=IDE_PROVIDER_OK || completion_calls!=1 ||
        libai_text_completion_summary_add(&period,result,&completed) ||
        libai_text_completion_summary_merge(&combined,&period) ||
        combined.unicode.text.completions!=1 || combined.unicode.text.bytes!=2 ||
        combined.unicode.scalars!=1 || combined.usage.input_tokens!=5 ||
        combined.usage.output_tokens!=2 ||
        libai_text_completion_summary_add(&combined,IDE_PROVIDER_INVALID,&completed) != -1 ||
        combined.usage.completions!=1)
        return 126;
    char saved[4]; size_t required=0; libai_text_completion stored={0};
    if (!LIBAI_HAVE_TEXT_COMPLETION_SNAPSHOT ||
        libai_text_completion_snapshot(result,&completed,saved,sizeof saved,&stored,&required)!=LIBAI_TEXT_SNAPSHOT_OK ||
        required!=3 || stored.output.text.data!=saved || stored.output.text.len!=2 || stored.scalars!=1 ||
        memcmp(saved,"\xc4\x8d",3) || libai_text_output_reset(&output) || memcmp(saved,"\xc4\x8d",3)) return 127;
    libai_utf8_page_iterator retained_pages={0};
    libai_utf8_page retained_page={0};
    if (libai_utf8_page_begin(stored.output.text,&retained_pages) ||
        retained_pages.total.scalars!=1 ||
        libai_utf8_page_next(&retained_pages,1,&retained_page,&required)!=LIBAI_UTF8_PAGE_SHORT ||
        required!=2 || retained_pages.byte_offset ||
        libai_utf8_page_next(&retained_pages,2,&retained_page,&required)!=LIBAI_UTF8_PAGE_OK ||
        required || retained_page.text.data!=saved || retained_page.text.len!=2 ||
        retained_page.byte_offset || retained_page.scalar_offset || !retained_page.last ||
        retained_page.metrics.scalars!=1 || memcmp(retained_page.text.data,"\xc4\x8d",2) ||
        libai_utf8_page_next(&retained_pages,4,&retained_page,NULL)!=LIBAI_UTF8_PAGE_END ||
        completion_calls!=1) return 130;
    return ide_provider_result_message(IDE_PROVIDER_OK) == NULL;
}
