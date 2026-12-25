/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    char a[64],b[32],saved[16];
    libai_model_list_entry ea[4],eb[2];
    libai_model_list current=libai_model_list_begin(a,sizeof a,ea,4);
    libai_model_list spare=libai_model_list_begin(b,sizeof b,eb,2);
    const char first[]="{\"models\":[{\"name\":\"z:latest\"},{\"name\":\"local/\\u010desk\\u00fd\"},{\"name\":\"z:latest\"}]}";
    CHECK(ide_ollama_tags_decode(first,sizeof first-1,libai_model_list_sink,&current)==IDE_PROVIDER_OK);
    size_t mapped[4],count,required;
    ide_provider_text view;
    CHECK(!libai_model_list_sorted_indices(&current,(ide_provider_text){0},mapped,4,&count));
    CHECK(count==3 && mapped[0]==1 && mapped[1]==0 && mapped[2]==2);
    CHECK(!libai_model_list_get(&current,1,&view));
    CHECK(!libai_model_list_copy_id(&current,1,saved,sizeof saved,&required));
    CHECK(!strcmp(saved,"local/\xc4\x8d" "esk\xc3\xbd"));
    size_t old_used=current.text_used;
    const char extra[]="{\"data\":[{\"id\":\"one\"},{\"id\":\"two\"},{\"id\":\"three\"}]}";
    CHECK(libai_model_list_refresh(&current,&spare,libai_llama_models_decode,extra,sizeof extra-1)==IDE_PROVIDER_SINK);
    CHECK(current.text==a && current.entries==ea && current.count==3 && current.text_used==old_used);
    CHECK(spare.text==b && spare.entries==eb && !spare.count && !spare.text_used);
    CHECK(!strcmp(view.data,saved));
    const char long_ids[]="{\"data\":[{\"id\":\"first-model:latest\"},{\"id\":\"second-model:latest\"}]}";
    CHECK(libai_model_list_refresh(&current,&spare,libai_llama_models_decode,long_ids,sizeof long_ids-1)==IDE_PROVIDER_SINK);
    CHECK(current.count==3 && current.text_used==old_used && !strcmp(view.data,saved));
    CHECK(!spare.count && !spare.text_used);
    size_t row=SIZE_MAX;
    libai_model_selection selected;
    CHECK(!libai_model_list_select_mapped(&current,mapped,count,
        (ide_provider_text){saved,strlen(saved)},0,&selected,&row));
    CHECK(selected.kind==LIBAI_MODEL_SELECTION_EXACT && selected.index==1 && row==0);

    /* A completed refresh replaces all visible IDs and switches ownership
     * of the reusable buffer pairs, rather than copying the old list. */
    const char second[]="{\"data\":[{\"id\":\"local/\\u010desk\\u00fd\"},{\"id\":\"new:latest\"}]}";
    CHECK(libai_model_list_refresh(&current,&spare,libai_llama_models_decode,second,sizeof second-1)==IDE_PROVIDER_OK);
    CHECK(current.text==b && current.entries==eb && current.count==2);
    CHECK(spare.text==a && spare.entries==ea && !spare.count && !spare.text_used);
    CHECK(!libai_model_list_select(&current,(ide_provider_text){saved,strlen(saved)},0,&selected));
    CHECK(selected.kind==LIBAI_MODEL_SELECTION_EXACT && selected.index==0 && !strcmp(selected.id.data,saved));
    CHECK(!libai_model_list_get(&current,1,&view) && !strcmp(view.data,"new:latest"));

    /* Subsequent provider refresh can use the earlier, larger buffer. */
    CHECK(libai_model_list_refresh(&current,&spare,ide_ollama_tags_decode,first,sizeof first-1)==IDE_PROVIDER_OK);
    CHECK(current.text==a && current.count==3 && spare.text==b && !spare.count);
    CHECK(!libai_model_list_select(&current,(ide_provider_text){saved,strlen(saved)},0,&selected));
    CHECK(selected.index==1 && selected.kind==LIBAI_MODEL_SELECTION_EXACT);
    CHECK(!libai_model_list_get(&current,2,&view) && !strcmp(view.data,"z:latest"));

    const char empty[]="{\"data\":[]}";
    CHECK(libai_model_list_refresh(&current,&current,libai_llama_models_decode,empty,sizeof empty-1)==IDE_PROVIDER_INVALID);
    CHECK(libai_model_list_refresh(&current,&spare,NULL,empty,sizeof empty-1)==IDE_PROVIDER_INVALID);
    CHECK(current.count==3 && current.text==a && !spare.count);
    CHECK(libai_model_list_refresh(&current,&spare,libai_llama_models_decode,empty,sizeof empty-1)==IDE_PROVIDER_OK);
    CHECK(current.text==b && !current.count && !current.text_used && spare.text==a);
    CHECK(!libai_model_list_select(&current,(ide_provider_text){saved,strlen(saved)},0,&selected));
    CHECK(selected.kind==LIBAI_MODEL_SELECTION_NONE);
    return 0;
}
