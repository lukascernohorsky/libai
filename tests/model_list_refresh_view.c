/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)

static unsigned calls;
static ide_provider_result counted(const char *json,size_t len,ide_provider_sink sink,void *arg)
{
    ++calls;
    return libai_llama_models_decode(json,len,sink,arg);
}
static ide_provider_result partial(const char *json,size_t len,ide_provider_sink sink,void *arg)
{
    (void)json; (void)len; ++calls;
    if (sink(IDE_PROVIDER_MODEL,(ide_provider_text){"partial",7},arg))
        return IDE_PROVIDER_SINK;
    return IDE_PROVIDER_PROTOCOL;
}
static ide_provider_result damaged(const char *json,size_t len,ide_provider_sink sink,void *arg)
{
    (void)json; (void)len; ++calls;
    if (sink(IDE_PROVIDER_MODEL,(ide_provider_text){"partial",7},arg))
        return IDE_PROVIDER_SINK;
    libai_model_list *list=arg;
    list->entries[0].length=SIZE_MAX;
    return IDE_PROVIDER_OK;
}
typedef ide_provider_result (*refresh_fn)(
    libai_model_list *,libai_model_list *,libai_model_list_decoder,
    const char *,size_t,ide_provider_text,unsigned,size_t,size_t *,size_t,
    ide_provider_text,int,libai_model_list_view *);
static int verify_contract(refresh_fn refresh)
{
    calls=0;
    char a[128],b[128],tiny[2];
    libai_model_list_entry ea[6],eb[6],et[1];
    libai_model_list cur=libai_model_list_begin(a,sizeof a,ea,6);
    libai_model_list spare=libai_model_list_begin(b,sizeof b,eb,6);
    libai_model_list small=libai_model_list_begin(tiny,sizeof tiny,et,1);
    const char first[]="{\"data\":[{\"id\":\"remote\"},{\"id\":\"Local:one\"},{\"id\":\"local:two\"},{\"id\":\"local:two\"},{\"id\":\"LOCAL:three\"}]}";
    const char same[]=" {\"data\":[{\"id\":\"remote\"},{\"id\":\"Local:one\"},{\"id\":\"local:two\"},{\"id\":\"local:two\"},{\"id\":\"LOCAL:three\"}]} ";
    const char next[]="{\"data\":[{\"id\":\"local:two\"},{\"id\":\"remote\"},{\"id\":\"LOCAL:three\"}]}";
    const char empty[]="{\"data\":[]}";
    const ide_provider_text q={"loc",3}, prior={"local:two",9};
    const unsigned flags=LIBAI_MODEL_QUERY_PREFIX|LIBAI_MODEL_QUERY_ASCII_ICASE;
    size_t page[3]={90,91,92};
    libai_model_list_view view={0};
    CHECK(refresh(&cur,&spare,counted,first,sizeof first-1,
        q,flags,1,page,2,prior,0,&view)==IDE_PROVIDER_OK);
    CHECK(calls==1 && view.changed==1 && cur.text==b && cur.count==5 &&
        !spare.count && view.total==4 && view.written==2 &&
        page[0]==2 && page[1]==3 && page[2]==92 &&
        view.selection.kind==LIBAI_MODEL_SELECTION_EXACT &&
        view.selection.index==2 && view.selected_row==1 &&
        !strcmp(view.selection.id.data,"local:two"));
    const char *old=view.selection.id.data;
    const ide_provider_text current_id=view.selection.id;
    CHECK(refresh(&cur,&spare,counted,same,sizeof same-1,
        q,flags,3,page,2,current_id,0,&view)==IDE_PROVIDER_OK);
    CHECK(calls==2 && !view.changed && cur.text==b && view.total==4 &&
        view.written==1 && page[0]==4 && page[1]==3 && page[2]==92 &&
        view.selected_row==1 && view.selection.id.data==old);
    /* The previous visible view must survive the decoder returning an error
     * even after actually writing to spare. */
    unsigned char before[sizeof view]; memcpy(before,&view,sizeof view);
    size_t saved_page[3]; memcpy(saved_page,page,sizeof page);
    const size_t used=cur.text_used;
#define UNCHANGED() CHECK(!memcmp(before,&view,sizeof view) && \
        !memcmp(saved_page,page,sizeof page) && cur.text==b && cur.count==5 && \
        cur.text_used==used && !strcmp(old,"local:two"))
    CHECK(refresh(&cur,&spare,partial,"",0,
        q,flags,0,page,3,current_id,0,&view)==IDE_PROVIDER_PROTOCOL);
    CHECK(calls==3 && !spare.count && !spare.text_used); UNCHANGED();
    CHECK(refresh(&cur,&spare,damaged,"",0,
        q,flags,0,page,3,current_id,0,&view)==IDE_PROVIDER_INVALID);
    CHECK(calls==4 && !spare.count && !spare.text_used); UNCHANGED();
    CHECK(refresh(&cur,&small,counted,first,sizeof first-1,
        q,flags,0,page,3,current_id,0,&view)==IDE_PROVIDER_SINK);
    CHECK(calls==5 && !small.count && !small.text_used); UNCHANGED();
    CHECK(refresh(&cur,&spare,counted,"{",1,
        q,flags,0,page,3,current_id,0,&view)!=IDE_PROVIDER_OK);
    CHECK(calls==6 && !spare.count && !spare.text_used); UNCHANGED();
    /* Invalid query, output, duplicate list, or missing prior bytes never
     * calls the decoder or touches either original view. */
    CHECK(!libai_model_list_sink(IDE_PROVIDER_MODEL,(ide_provider_text){"spare",5},&spare));
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,8u,0,page,3,current_id,0,&view)==IDE_PROVIDER_INVALID);
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,flags,0,NULL,1,current_id,0,&view)==IDE_PROVIDER_INVALID);
    CHECK(refresh(&cur,&cur,counted,next,sizeof next-1,
        q,flags,0,page,3,current_id,0,&view)==IDE_PROVIDER_INVALID);
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,flags,0,page,3,(ide_provider_text){NULL,1},0,&view)==IDE_PROVIDER_INVALID);
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        (ide_provider_text){NULL,1},flags,0,page,3,current_id,0,&view)==IDE_PROVIDER_INVALID);
    CHECK(calls==6 && spare.count==1 && !strcmp(spare.text,"spare")); UNCHANGED();
#undef UNCHANGED
    /* Reordering swaps buffers and the chosen pointer is from new current,
     * even when previous pointed into the earlier displayed view. */
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,flags,SIZE_MAX,NULL,0,current_id,0,&view)==IDE_PROVIDER_OK);
    CHECK(calls==7 && view.changed && cur.text==a && spare.text==b &&
        !spare.count && view.total==2 && !view.written &&
        view.selected_row==0 && view.selection.index==0 &&
        view.selection.kind==LIBAI_MODEL_SELECTION_EXACT &&
        view.selection.id.data==cur.text && !strcmp(view.selection.id.data,"local:two"));
    /* Hidden exact prior does not fall back unless explicitly requested. */
    const ide_provider_text hidden={"remote",6};
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,flags,0,page,1,hidden,0,&view)==IDE_PROVIDER_OK);
    CHECK(!view.changed && view.selection.kind==LIBAI_MODEL_SELECTION_NONE &&
        view.selection.index==SIZE_MAX && view.selected_row==SIZE_MAX &&
        view.written==1 && page[0]==0);
    CHECK(refresh(&cur,&spare,counted,next,sizeof next-1,
        q,flags,0,page,1,hidden,1,&view)==IDE_PROVIDER_OK);
    CHECK(!view.changed && view.selection.kind==LIBAI_MODEL_SELECTION_FIRST &&
        view.selection.index==0 && view.selected_row==0);
    CHECK(refresh(&cur,&spare,counted,empty,sizeof empty-1,
        q,flags,0,page,1,prior,1,&view)==IDE_PROVIDER_OK);
    CHECK(calls==10 && view.changed && cur.count==0 && !view.total &&
        !view.written && view.selection.index==SIZE_MAX && view.selected_row==SIZE_MAX);
    return 0;
}


static int verify_ranked_refresh(void)
{
    char a[128],b[128];
    libai_model_list_entry ea[6],eb[6];
    libai_model_list cur=libai_model_list_begin(a,sizeof a,ea,6);
    libai_model_list spare=libai_model_list_begin(b,sizeof b,eb,6);
    const char list[]="{\"data\":[{\"id\":\"vendor/alpha\"},{\"id\":\"alpha:one\"},{\"id\":\"ALPHA\"},{\"id\":\"alpha\"},{\"id\":\"alpha\"}]}";
    const char changed[]="{\"data\":[{\"id\":\"alpha:one\"},{\"id\":\"alpha\"},{\"id\":\"vendor/alpha\"}]}";
    ide_provider_text q={"alpha",5}, prior={"vendor/alpha",12};
    unsigned flags=LIBAI_MODEL_QUERY_ASCII_ICASE;
    libai_model_list_view view={0};
    size_t page[3]={90,91,92};
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,counted,list,sizeof list-1,
        q,flags,0,page,2,prior,0,&view)==IDE_PROVIDER_OK);
    CHECK(view.changed && view.total==5 && view.written==2 &&
        page[0]==2 && page[1]==3 && page[2]==92 &&
        view.selection.kind==LIBAI_MODEL_SELECTION_EXACT &&
        view.selection.index==0 && view.selected_row==4);
    ide_provider_text old=view.selection.id;
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,counted,list,sizeof list-1,
        q,flags,3,page,2,old,0,&view)==IDE_PROVIDER_OK);
    CHECK(!view.changed && view.selection.id.data==old.data &&
        view.selected_row==4 && page[0]==1 && page[1]==0);
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,counted,changed,sizeof changed-1,
        q,flags,SIZE_MAX,NULL,0,old,0,&view)==IDE_PROVIDER_OK);
    CHECK(view.changed && view.total==3 && !view.written &&
        view.selection.index==2 && view.selected_row==2 &&
        !strcmp(view.selection.id.data,"vendor/alpha"));
    CHECK(libai_model_list_refresh_ranked_view(&cur,&spare,counted,changed,sizeof changed-1,
        q,flags,0,page,1,(ide_provider_text){"missing",7},1,&view)==IDE_PROVIDER_OK);
    CHECK(!view.changed && view.written==1 && page[0]==1 &&
        view.selection.kind==LIBAI_MODEL_SELECTION_FIRST && view.selected_row==0 &&
        view.selection.index==1);
    return 0;
}
int main(void)
{
    CHECK(!verify_contract(libai_model_list_refresh_view));
    CHECK(!verify_contract(libai_model_list_refresh_ranked_view));
    CHECK(!verify_ranked_refresh());
    return 0;
}
