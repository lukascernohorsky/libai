/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1;} } while (0)

/* One offline consumer workflow: the installed catalog describes model
 * identity, /api/show describes the model and /api/ps describes the current
 * allocation. None of those snapshots implies that another request ran. */
int main(void)
{
    char a[192],b[192],owned[64];
    libai_model_list_entry ea[6],eb[6];
    libai_model_list cur=libai_model_list_begin(a,sizeof a,ea,6);
    libai_model_list spare=libai_model_list_begin(b,sizeof b,eb,6);
    const char first[]="{\"models\":[{\"name\":\"vendor/alpha\"},"
        "{\"name\":\"alpha:one\"},{\"model\":\"alpha:two\"}]}";
    const char reordered[]="{\"models\":[{\"model\":\"alpha:two\"},"
        "{\"name\":\"alpha:one\"},{\"name\":\"vendor/alpha\"}]}";
    const char removed[]="{\"models\":[{\"name\":\"vendor/alpha\"},"
        "{\"name\":\"alpha:two\"}]}";
    const char empty[]="{\"models\":[]}";
    const char active[]="{\"models\":[{\"name\":\"vendor/alpha\",\"context_length\":65536},"
        "{\"name\":\"alpha:one\",\"model\":\"alias\",\"context_length\":32768}]}";
    const char show_one[]="{\"model_info\":{\"general.architecture\":\"llama\","
        "\"llama.context_length\":393216},\"serving_context_length\":65536}";
    const char show_two[]="{\"model_info\":{\"general.architecture\":\"qwen2\","
        "\"qwen2.context_length\":16384},\"serving_context_length\":8192}";
    const char newly_active[]="{\"models\":[{\"model\":\"alpha:two\",\"context_length\":8192}]}";
    const ide_provider_text query={"alpha",5}, prior={"alpha:one",9};
    unsigned flags=LIBAI_MODEL_QUERY_ASCII_ICASE;
    libai_model_list_view view={0};
    size_t page[2]={SIZE_MAX,SIZE_MAX}, required=0;

    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,
        ide_ollama_tags_decode,first,sizeof first-1,query,flags,0,page,1,
        prior,0,&view)==IDE_PROVIDER_OK);
    CHECK(view.changed && view.total==3 && view.written==1 &&
        page[0]==1 && page[1]==SIZE_MAX &&
        view.selection.kind==LIBAI_MODEL_SELECTION_EXACT &&
        view.selection.index==1 && view.selected_row==0);
    CHECK(!libai_model_list_copy_id(&cur,view.selection.index,owned,sizeof owned,&required) &&
        required==10 && !strcmp(owned,"alpha:one"));
    libai_ollama_model_context model={0};
    libai_ollama_runtime_context runtime={0};
    CHECK(libai_ollama_model_context_decode(show_one,sizeof show_one-1,&model)==IDE_PROVIDER_OK &&
        model.model_limit==393216 && model.serving_limit==65536);
    CHECK(libai_ollama_runtime_decode(active,sizeof active-1,view.selection.id,&runtime)==IDE_PROVIDER_OK &&
        runtime.loaded && runtime.runtime_limit==32768);
    libai_context_session session=libai_context_session_begin(model.model_limit,32768);
    CHECK(!libai_context_session_observe_completion(&session,runtime.runtime_limit,
        (libai_token_usage){14336,7,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    libai_context_report report;
    CHECK(!libai_context_session_report(&session,4096,&report) && report.utilization_known &&
        report.effective_capacity==32768 && report.input_budget==28672 &&
        report.input_remaining==14336 && report.used_percent==50);

    /* A provider-order change is not a model change; restore the exact
     * independent ID even though the visible selection moved off page 0. */
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,
        ide_ollama_tags_decode,reordered,sizeof reordered-1,query,flags,0,page,1,
        (ide_provider_text){owned,required-1},1,&view)==IDE_PROVIDER_OK);
    CHECK(view.changed && view.selection.kind==LIBAI_MODEL_SELECTION_EXACT &&
        view.selection.index==1 && view.selected_row==1 && page[0]==0 &&
        !strcmp(view.selection.id.data,owned));
    CHECK(libai_ollama_runtime_decode(active,sizeof active-1,view.selection.id,&runtime)==IDE_PROVIDER_OK &&
        runtime.loaded && runtime.runtime_limit==32768);
    CHECK(!libai_context_session_observe_runtime(&session,runtime.runtime_limit));
    CHECK(!libai_context_session_report(&session,4096,&report) &&
        report.utilization_known && report.used_percent==50);

    /* When the exact ID is gone, no automatic substitution is made unless
     * the consumer requests one. A ranked fallback is a different model. */
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,
        ide_ollama_tags_decode,removed,sizeof removed-1,query,flags,0,page,1,
        (ide_provider_text){owned,required-1},0,&view)==IDE_PROVIDER_OK);
    CHECK(view.changed && view.selection.kind==LIBAI_MODEL_SELECTION_NONE &&
        view.selection.index==SIZE_MAX && view.selected_row==SIZE_MAX);
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,
        ide_ollama_tags_decode,removed,sizeof removed-1,query,flags,0,page,1,
        (ide_provider_text){owned,required-1},1,&view)==IDE_PROVIDER_OK);
    CHECK(!view.changed && view.selection.kind==LIBAI_MODEL_SELECTION_FIRST &&
        view.selection.index==1 && view.selected_row==0 && page[0]==1 &&
        !strcmp(view.selection.id.data,"alpha:two") &&
        strcmp(view.selection.id.data,owned));

    CHECK(libai_ollama_model_context_decode(show_two,sizeof show_two-1,&model)==IDE_PROVIDER_OK &&
        model.model_limit==16384 && model.serving_limit==8192);
    /* The old observation only described alpha:one. Start clean for the
     * different selection; neither show metadata nor request is live usage. */
    session=libai_context_session_begin(model.model_limit,4096);
    CHECK(!session.usage.known && !session.metadata.reported_runtime_limit);
    CHECK(libai_ollama_runtime_decode(active,sizeof active-1,view.selection.id,&runtime)==IDE_PROVIDER_OK &&
        !runtime.loaded && !runtime.runtime_limit);
    CHECK(!libai_context_session_observe_runtime(&session,runtime.runtime_limit));
    CHECK(!libai_context_session_report(&session,1024,&report) &&
        !report.utilization_known && !report.effective_capacity &&
        report.runtime_status==LIBAI_RUNTIME_REQUESTED);
    CHECK(libai_ollama_runtime_decode(newly_active,sizeof newly_active-1,
        view.selection.id,&runtime)==IDE_PROVIDER_OK && runtime.loaded && runtime.runtime_limit==8192);
    CHECK(!libai_context_session_observe_runtime(&session,runtime.runtime_limit));
    CHECK(!libai_context_session_report(&session,1024,&report) &&
        !report.utilization_known && report.effective_capacity==8192);
    CHECK(!libai_context_session_observe_completion(&session,0,
        (libai_token_usage){3584,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&session,1024,&report) &&
        report.utilization_known && report.used_percent==50);

    /* An empty successful catalog and a missing runtime are not provider
     * errors; retain owned selection bytes only as an explicit preference. */
    CHECK(!libai_model_list_copy_id(&cur,view.selection.index,owned,sizeof owned,&required) &&
        required==10 && !strcmp(owned,"alpha:two"));
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,
        ide_ollama_tags_decode,empty,sizeof empty-1,query,flags,0,page,1,
        (ide_provider_text){owned,required-1},1,&view)==IDE_PROVIDER_OK &&
        view.changed && !view.total && !view.written &&
        view.selection.kind==LIBAI_MODEL_SELECTION_NONE &&
        view.selected_row==SIZE_MAX && !strcmp(owned,"alpha:two"));
    session=libai_context_session_begin(0,0);
    CHECK(!libai_context_session_report(&session,1024,&report) &&
        !report.utilization_known && !report.effective_capacity);
    return 0;
}
