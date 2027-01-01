/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static int verify_pages(const libai_model_list *list,ide_provider_text query)
{
    size_t full[4],total=0;
    CHECK(!libai_model_list_filter_indices(list,query,full,4,&total));
    for (size_t offset=0;offset<=total+2;++offset) {
        for (size_t capacity=0;capacity<=4;++capacity) {
            size_t page[5]={SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX};
            size_t written=999,known=999;
            size_t want=offset<total?total-offset:0;
            if (want>capacity) want=capacity;
            CHECK(!libai_model_list_filter_page(list,query,offset,capacity?page:NULL,capacity,&written,&known));
            CHECK(known==total && written==want);
            for (size_t i=0;i<written;++i) CHECK(page[i]==full[offset+i]);
            for (size_t i=written;i<5;++i) CHECK(page[i]==SIZE_MAX);
            for (size_t i=0;i<written;++i) {
                size_t visible=SIZE_MAX;
                CHECK(libai_model_list_mapped_row(list,page,written,page[i],&visible)==1 && visible==i);
            }
        }
    }
    size_t page=SIZE_MAX,written=999,known=999;
    CHECK(!libai_model_list_filter_page(list,query,SIZE_MAX,&page,1,&written,&known) && !written && known==total && page==SIZE_MAX);
    return 0;
}

static int verify_query_case(const libai_model_list *list,ide_provider_text query,
    unsigned flags,const size_t *expected,size_t count)
{
    size_t match=SIZE_MAX,start=0;
    for (size_t i=0;i<count;++i) {
        CHECK(libai_model_list_query_search(list,query,start,flags,&match)==1);
        CHECK(match==expected[i]);
        start=match+1;
    }
    CHECK(libai_model_list_query_search(list,query,start,flags,&match)==0 && match==SIZE_MAX);
    for (size_t row=0;row<=count+1;++row) {
        size_t index=9;
        CHECK(libai_model_list_query_row(list,query,flags,row,&index)==(row<count?1:0));
        CHECK(index==(row<count?expected[row]:SIZE_MAX));
    }
    for (size_t index=0;index<list->count;++index) {
        size_t row=9,wanted=SIZE_MAX;
        for (size_t i=0;i<count;++i) if (expected[i]==index) wanted=i;
        CHECK(libai_model_list_query_index(list,query,flags,index,&row)==(wanted==SIZE_MAX?0:1));
        CHECK(row==wanted);
    }
    /* Compare allocation-free selection to the independently expected map.
     * Exercise every advertised ID (including duplicates and hidden IDs),
     * no prior selection, and a differently cased absent ID. */
    for (size_t index=0;index<list->count+2;++index) {
        ide_provider_text prior={0};
        if (index<list->count) CHECK(!libai_model_list_get(list,index,&prior));
        else if (index==list->count) prior=(ide_provider_text){"ALPHA:latest",12};
        for (int fallback=0;fallback<=1;++fallback) {
            libai_model_selection a,b;
            size_t ar=9,br=9;
            CHECK(!libai_model_list_query_select(list,query,flags,prior,fallback,&a,&ar));
            CHECK(!libai_model_list_select_mapped(list,expected,count,prior,fallback,&b,&br));
            CHECK(a.kind==b.kind && a.index==b.index && ar==br);
            CHECK(a.id.data==b.id.data && a.id.len==b.id.len);
        }
    }
    size_t counted=999;
    CHECK(!libai_model_list_query_count(list,query,flags,&counted) && counted==count);
    size_t sorted[6];
    for (size_t i=0;i<count;++i) sorted[i]=expected[i];
    for (size_t i=1;i<count;++i) {
        size_t k=i,v=sorted[i];
        while (k && strcmp(list->text+list->entries[sorted[k-1]].offset,
            list->text+list->entries[v].offset)>0) { sorted[k]=sorted[k-1]; --k; }
        sorted[k]=v;
    }
    size_t ranked[6],nrank=0;
    for (unsigned rank=0;rank<3;++rank) {
        for (size_t i=0;i<count;++i) {
            ide_provider_text id;
            CHECK(!libai_model_list_get(list,expected[i],&id));
            size_t prefix=0;
            while (prefix<query.len && prefix<id.len) {
                unsigned char a=(unsigned char)id.data[prefix],b=(unsigned char)query.data[prefix];
                if (flags & LIBAI_MODEL_QUERY_ASCII_ICASE) {
                    if (a>='A' && a<='Z') a=(unsigned char)(a-'A'+'a');
                    if (b>='A' && b<='Z') b=(unsigned char)(b-'A'+'a');
                }
                if (a!=b) break;
                ++prefix;
            }
            unsigned expected_rank=!query.len?0u:prefix==query.len?
                (id.len==query.len?0u:1u):2u;
            if (rank==expected_rank) ranked[nrank++]=expected[i];
        }
    }
    CHECK(nrank==count);
    for (size_t row=0;row<=count+1;++row) {
        size_t index=9;
        CHECK(libai_model_list_query_ranked_row(list,query,flags,row,&index)==(row<count?1:0));
        CHECK(index==(row<count?ranked[row]:SIZE_MAX));
    }
    for (size_t index=0;index<list->count;++index) {
        size_t row=9,wanted=SIZE_MAX;
        for (size_t i=0;i<count;++i) if (ranked[i]==index) wanted=i;
        CHECK(libai_model_list_query_ranked_index(list,query,flags,index,&row)==(wanted==SIZE_MAX?0:1));
        CHECK(row==wanted);
    }
    for (size_t index=0;index<list->count+2;++index) {
        ide_provider_text prior={0};
        if (index<list->count) CHECK(!libai_model_list_get(list,index,&prior));
        else if (index==list->count) prior=(ide_provider_text){"ALPHA:latest",12};
        for (int fallback=0;fallback<=1;++fallback) {
            libai_model_selection a,b;
            size_t ar=9,br=9;
            CHECK(!libai_model_list_query_ranked_select(list,query,flags,prior,fallback,&a,&ar));
            CHECK(!libai_model_list_select_mapped(list,ranked,count,prior,fallback,&b,&br));
            CHECK(a.kind==b.kind && a.index==b.index && ar==br);
            CHECK(a.id.data==b.id.data && a.id.len==b.id.len);
        }
    }
    for (size_t cap=0;cap<=6;++cap) {
        size_t map[7],alpha[7],relevance[7],required=999,required_sorted=999,required_ranked=999;
        for (size_t k=0;k<7;++k) map[k]=alpha[k]=relevance[k]=SIZE_MAX;
        int rc=cap<count?1:0;
        CHECK(libai_model_list_query_indices(list,query,flags,cap?map:NULL,cap,&required)==rc);
        CHECK(libai_model_list_query_sorted_indices(list,query,flags,cap?alpha:NULL,cap,&required_sorted)==rc);
        CHECK(libai_model_list_query_ranked_indices(list,query,flags,cap?relevance:NULL,cap,&required_ranked)==rc);
        CHECK(required==count && required_sorted==count && required_ranked==count);
        for (size_t k=0;k<7;++k) {
            CHECK(map[k]==(!rc && k<count?expected[k]:SIZE_MAX));
            CHECK(alpha[k]==(!rc && k<count?sorted[k]:SIZE_MAX));
            CHECK(relevance[k]==(!rc && k<count?ranked[k]:SIZE_MAX));
        }
    }
    for (size_t offset=0;offset<=count+1;++offset) {
        for (size_t cap=0;cap<=6;++cap) {
            size_t page[7]={SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX};
            size_t written=999,total=999;
            size_t want=offset<count?count-offset:0;
            if (want>cap) want=cap;
            CHECK(!libai_model_list_query_page(list,query,flags,offset,cap?page:NULL,cap,&written,&total));
            CHECK(written==want && total==count);
            for (size_t k=0;k<written;++k) CHECK(page[k]==expected[offset+k]);
            for (size_t k=written;k<7;++k) CHECK(page[k]==SIZE_MAX);
            for (size_t k=0;k<7;++k) page[k]=SIZE_MAX;
            written=total=999;
            CHECK(!libai_model_list_query_ranked_page(list,query,flags,offset,
                cap?page:NULL,cap,&written,&total));
            CHECK(written==want && total==count);
            for (size_t k=0;k<written;++k) CHECK(page[k]==ranked[offset+k]);
            for (size_t k=written;k<7;++k) CHECK(page[k]==SIZE_MAX);
        }
    }
    size_t written=999,total=999,one=SIZE_MAX;
    CHECK(!libai_model_list_query_page(list,query,flags,SIZE_MAX,&one,1,&written,&total) &&
        !written && total==count && one==SIZE_MAX);
    CHECK(!libai_model_list_query_ranked_page(list,query,flags,SIZE_MAX,&one,1,&written,&total) &&
        !written && total==count && one==SIZE_MAX);
    return 0;
}

static int verify_query_modes(void)
{
    char text[128];
    libai_model_list_entry entries[6];
    libai_model_list list=libai_model_list_begin(text,sizeof text,entries,6);
    const char *names[]={"Alpha:latest","zALPHA","alpha:Latest","alpha:Latest",
        "\xc4\x8c/ALPHA","\xc4\x8d/alpha"};
    for (size_t i=0;i<6;++i)
        CHECK(!libai_model_list_sink(IDE_PROVIDER_MODEL,(ide_provider_text){names[i],strlen(names[i])},&list));
    const size_t exact[]={2,3,5},prefix[]={2,3},fold[]={0,1,2,3,4,5},both[]={0,2,3};
    const size_t upper_utf8[]={4},lower_utf8[]={5},everything[]={0,1,2,3,4,5};
    unsigned ic=LIBAI_MODEL_QUERY_ASCII_ICASE,pr=LIBAI_MODEL_QUERY_PREFIX;
    ide_provider_text q={"alpha",5};
    CHECK(!verify_query_case(&list,q,0,exact,3));
    CHECK(!verify_query_case(&list,q,pr,prefix,2));
    CHECK(!verify_query_case(&list,q,ic,fold,6));
    CHECK(!verify_query_case(&list,q,ic|pr,both,3));
    CHECK(!verify_query_case(&list,(ide_provider_text){"alpha:latest",12},ic,both,3));
    CHECK(!verify_query_case(&list,(ide_provider_text){"\xc4\x8c/alpha",8},ic,upper_utf8,1));
    CHECK(!verify_query_case(&list,(ide_provider_text){"\xc4\x8d/ALPHA",8},ic,lower_utf8,1));
    CHECK(!verify_query_case(&list,(ide_provider_text){"latest",6},ic|pr,NULL,0));
    CHECK(!verify_query_case(&list,(ide_provider_text){0},ic|pr,everything,6));
    size_t match=0,total=999,written=999,one=SIZE_MAX;
    CHECK(libai_model_list_query_search(&list,q,2,ic|pr,&match)==1 && match==2);
    CHECK(libai_model_list_query_search(&list,q,7,ic,&match)==-1 && match==SIZE_MAX);
    CHECK(libai_model_list_query_search(&list,q,0,4u,&match)==-1 && match==SIZE_MAX);
    size_t nav=9;
    libai_model_selection pick;
    CHECK(libai_model_list_query_row(&list,q,4u,0,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_index(&list,q,ic,list.count,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_ranked_row(&list,q,4u,0,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_ranked_index(&list,q,ic,list.count,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_ranked_select(&list,q,4u,(ide_provider_text){0},1,&pick,&nav)==-1 &&
        nav==SIZE_MAX && pick.kind==LIBAI_MODEL_SELECTION_NONE);
    CHECK(libai_model_list_query_ranked_select(&list,q,ic,(ide_provider_text){NULL,1},1,&pick,&nav)==-1 &&
        nav==SIZE_MAX && pick.kind==LIBAI_MODEL_SELECTION_NONE);
    CHECK(libai_model_list_query_select(&list,q,4u,(ide_provider_text){0},1,&pick,&nav)==-1 &&
        nav==SIZE_MAX && pick.kind==LIBAI_MODEL_SELECTION_NONE && pick.index==SIZE_MAX);
    CHECK(libai_model_list_query_select(&list,q,ic,(ide_provider_text){NULL,1},1,&pick,&nav)==-1 &&
        nav==SIZE_MAX && pick.kind==LIBAI_MODEL_SELECTION_NONE);
    CHECK(libai_model_list_query_search(&list,(ide_provider_text){NULL,1},0,ic,&match)==-1 && match==SIZE_MAX);
    CHECK(libai_model_list_query_page(&list,q,4u,0,&one,1,&written,&total)==-1 &&
        !written && !total && one==SIZE_MAX);
    CHECK(libai_model_list_search(&list,q,0,&match)==1 && match==2);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"ALPHA:latest",12},&match)==0);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"Alpha:latest",12},&match)==1 && match==0);
    ide_provider_text view;
    for (size_t i=0;i<6;++i)
        CHECK(!libai_model_list_get(&list,i,&view) && view.len==strlen(names[i]) && !memcmp(view.data,names[i],view.len));
    size_t map[6];
    for (size_t i=0;i<6;++i) map[i]=SIZE_MAX;
    CHECK(libai_model_list_query_indices(&list,q,4u,map,6,&total)==-1 && total==0);
    CHECK(libai_model_list_query_ranked_indices(&list,q,4u,map,6,&total)==-1 && total==0);
    CHECK(libai_model_list_query_ranked_indices(&list,q,ic,NULL,1,&total)==-1 && total==0);
    CHECK(libai_model_list_query_ranked_page(&list,q,4u,0,map,6,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_page(NULL,q,ic,0,map,6,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_page(&list,(ide_provider_text){NULL,1},ic,0,map,6,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,0,NULL,1,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,0,map,6,&written,&written)==-1);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,0,map,6,NULL,&total)==-1);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,0,map,6,&written,NULL)==-1);
    CHECK(libai_model_list_query_sorted_indices(&list,q,ic,NULL,1,&total)==-1 && total==0);
    libai_model_list_entry saved=entries[5];
    entries[5].offset=SIZE_MAX;
    CHECK(libai_model_list_get(&list,5,&view)==-1 && !view.data && !view.len);
    CHECK(libai_model_list_query_indices(&list,q,ic,map,6,&total)==-1 && total==0);
    CHECK(libai_model_list_query_ranked_indices(&list,q,ic,map,6,&total)==-1 && total==0);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,0,map,1,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_page(&list,q,ic,SIZE_MAX,NULL,0,&written,&total)==-1 && !written && !total);
    CHECK(libai_model_list_query_ranked_row(&list,q,ic,0,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_ranked_index(&list,q,ic,0,&nav)==-1 && nav==SIZE_MAX);
    CHECK(libai_model_list_query_ranked_select(&list,q,ic,(ide_provider_text){"Alpha:latest",12},
        1,&pick,&nav)==-1 && !pick.id.data && pick.kind==LIBAI_MODEL_SELECTION_NONE && nav==SIZE_MAX);
    CHECK(libai_model_list_query_select(&list,q,ic,(ide_provider_text){"Alpha:latest",12},
        1,&pick,&nav)==-1 && !pick.id.data && pick.kind==LIBAI_MODEL_SELECTION_NONE && nav==SIZE_MAX);
    for (size_t i=0;i<6;++i) CHECK(map[i]==SIZE_MAX);
    entries[5]=saved; entries[5].length=SIZE_MAX;
    CHECK(libai_model_list_get(&list,5,&view)==-1);
    entries[5]=saved; text[saved.offset+saved.length]='X';
    CHECK(libai_model_list_get(&list,5,&view)==-1);
    text[saved.offset+saved.length]='\0';
    list.count=7;
    CHECK(libai_model_list_get(&list,0,&view)==-1);
    list.count=6;
    CHECK(!libai_model_list_get(&list,5,&view));
    return 0;
}

static int verify_large_ranked_page(void)
{
    enum {rank_size=1024, count=rank_size*3};
    static char storage[count*9];
    static libai_model_list_entry entries[count];
    libai_model_list list=libai_model_list_begin(storage,sizeof storage,entries,count);
    const ide_provider_text ids[]={{"xalpha",6},{"alpha:q",7},{"alpha",5}};
    for (size_t i=0;i<count;++i)
        CHECK(!libai_model_list_sink(IDE_PROVIDER_MODEL,ids[i%3],&list));
    const size_t offsets[]={0,rank_size-1,rank_size,2*rank_size-1,2*rank_size,
        count-1,count,SIZE_MAX};
    ide_provider_text query={"alpha",5};
    for (size_t i=0;i<sizeof offsets/sizeof offsets[0];++i) {
        size_t page[4]={SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX},written=999,total=999;
        size_t offset=offsets[i],want=offset<count?count-offset:0;
        if (want>3) want=3;
        CHECK(!libai_model_list_query_ranked_page(&list,query,0,offset,page,3,&written,&total));
        CHECK(total==count && written==want);
        for (size_t k=0;k<written;++k) {
            size_t row=offset+k;
            CHECK(page[k]==3*(row%rank_size)+(2-row/rank_size));
            size_t index=SIZE_MAX,back=SIZE_MAX;
            CHECK(libai_model_list_query_ranked_row(&list,query,0,row,&index)==1 && index==page[k]);
            CHECK(libai_model_list_query_ranked_index(&list,query,0,index,&back)==1 && back==row);
        }
        for (size_t k=written;k<4;++k) CHECK(page[k]==SIZE_MAX);
    }
    libai_model_selection selection;
    size_t selected_row=SIZE_MAX;
    CHECK(!libai_model_list_query_ranked_select(&list,query,0,ids[0],0,&selection,&selected_row));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==0 && selected_row==2*rank_size);
    CHECK(!libai_model_list_query_ranked_select(&list,query,0,(ide_provider_text){0},1,&selection,&selected_row));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_FIRST && selection.index==2 && selected_row==0);
    CHECK(list.count==count);
    libai_model_list empty=libai_model_list_begin(NULL,0,NULL,0);
    size_t written=999,total=999,page=SIZE_MAX;
    CHECK(!libai_model_list_query_ranked_page(&empty,query,0,0,&page,1,&written,&total));
    CHECK(!written && !total && page==SIZE_MAX);
    return 0;
}

static int verify_ranked_picker(void)
{
    char storage[128];
    libai_model_list_entry entries[6];
    libai_model_list list=libai_model_list_begin(storage,sizeof storage,entries,6);
    const char *names[]={"vendor/alpha","alpha:latest","ALPHA","alpha","alpha","a"};
    for (size_t i=0;i<6;++i)
        CHECK(!libai_model_list_sink(IDE_PROVIDER_MODEL,(ide_provider_text){names[i],strlen(names[i])},&list));
    const size_t all[]={0,1,2,3,4};
    CHECK(!verify_query_case(&list,(ide_provider_text){"alpha",5},LIBAI_MODEL_QUERY_ASCII_ICASE,all,5));
    size_t map[6]={0},count,row;
    CHECK(!libai_model_list_query_ranked_indices(&list,(ide_provider_text){"alpha",5},
        LIBAI_MODEL_QUERY_ASCII_ICASE,map,6,&count));
    CHECK(count==5 && map[0]==2 && map[1]==3 && map[2]==4 && map[3]==1 && map[4]==0);
    libai_model_selection selected;
    CHECK(!libai_model_list_select_mapped(&list,map,count,(ide_provider_text){"alpha",5},0,&selected,&row));
    CHECK(selected.kind==LIBAI_MODEL_SELECTION_EXACT && selected.index==3 && row==1);
    CHECK(!libai_model_list_select_mapped(&list,map,count,(ide_provider_text){"AlPhA",5},0,&selected,&row));
    CHECK(selected.kind==LIBAI_MODEL_SELECTION_NONE && row==SIZE_MAX);
    return 0;
}

int main(void)
{
    CHECK(!verify_query_modes());
    CHECK(!verify_ranked_picker());
    CHECK(!verify_large_ranked_page());
    char storage[128];
    libai_model_list_entry entries[4];
    libai_model_list list=libai_model_list_begin(storage,sizeof storage,entries,4);
    const char ollama[]="{\"models\":[{\"name\":\"local:latest\"},{\"model\":\"local/\\u010desk\\u00fd:q4\"},{\"name\":\"local:latest\"}]}";
    const char *names[]={"local:latest",("local/\xc4\x8d" "esk\xc3\xbd:q4"),"local:latest"};
    CHECK(ide_ollama_tags_decode(ollama,sizeof ollama-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(list.count==3);
    CHECK(!verify_pages(&list,(ide_provider_text){0}));
    CHECK(!verify_pages(&list,(ide_provider_text){"local",5}));
    CHECK(!verify_pages(&list,(ide_provider_text){"\xc4\x8d",2}));
    CHECK(!verify_pages(&list,(ide_provider_text){"LOCAL",5}));
    size_t bytes=0;
    for (size_t i=0;i<3;++i) {
        ide_provider_text view;
        CHECK(!libai_model_list_get(&list,i,&view));
        CHECK(view.len==strlen(names[i]) && !strcmp(view.data,names[i]));
        bytes+=view.len+1;
    }
    CHECK(list.text_used==bytes);
    libai_model_list_size size={0};
    CHECK(ide_ollama_tags_decode(ollama,sizeof ollama-1,libai_model_list_measure,&size)==IDE_PROVIDER_OK);
    CHECK(size.entry_count==list.count && size.text_bytes==bytes);
    size_t index=9;
    CHECK(libai_model_list_find(&list,(ide_provider_text){names[1],strlen(names[1])},&index)==1 && index==1);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"local:latest",12},&index)==1 && index==0);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"local",5},&index)==0);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"LOCAL:latest",12},&index)==0);
    size_t match=9;
    CHECK(libai_model_list_search(&list,(ide_provider_text){"latest",6},0,&match)==1 && match==0);
    CHECK(libai_model_list_search(&list,(ide_provider_text){"latest",6},match+1,&match)==1 && match==2);
    CHECK(libai_model_list_search(&list,(ide_provider_text){"latest",6},match+1,&match)==0 && match==SIZE_MAX);
    CHECK(libai_model_list_search(&list,(ide_provider_text){"LATEST",6},0,&match)==0 && match==SIZE_MAX);
    CHECK(libai_model_list_search(&list,(ide_provider_text){"\xc4\x8d" "esk\xc3\xbd",7},0,&match)==1 && match==1);
    CHECK(libai_model_list_search(&list,(ide_provider_text){0},1,&match)==1 && match==1);
    CHECK(libai_model_list_search(&list,(ide_provider_text){"too-long-for-the-model-id",25},0,&match)==0);
    size_t rows=9;
    CHECK(!libai_model_list_filter_count(&list,(ide_provider_text){"latest",6},&rows) && rows==2);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"latest",6},0,&match)==1 && match==0);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"latest",6},1,&match)==1 && match==2);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"latest",6},2,&match)==0 && match==SIZE_MAX);
    CHECK(!libai_model_list_filter_count(&list,(ide_provider_text){0},&rows) && rows==3);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){0},1,&match)==1 && match==1);
    CHECK(!libai_model_list_filter_count(&list,(ide_provider_text){"LATEST",6},&rows) && !rows);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"LATEST",6},0,&match)==0 && match==SIZE_MAX);
    CHECK(!libai_model_list_filter_count(&list,(ide_provider_text){"\xc4\x8d" "esk\xc3\xbd",7},&rows) && rows==1);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"\xc4\x8d" "esk\xc3\xbd",7},0,&match)==1 && match==1);
    CHECK(libai_model_list_filter_count(NULL,(ide_provider_text){0},&rows)==-1 && !rows);
    CHECK(libai_model_list_filter_row(NULL,(ide_provider_text){0},0,&match)==-1 && match==SIZE_MAX);
    size_t visible=9;
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){"latest",6},0,&visible)==1 && visible==0);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){"latest",6},2,&visible)==1 && visible==1);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){"latest",6},visible,&match)==1 && match==2);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){"latest",6},1,&visible)==0 && visible==SIZE_MAX);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){0},1,&visible)==1 && visible==1);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){"LATEST",6},0,&visible)==0 && visible==SIZE_MAX);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){"\xc4\x8d" "esk\xc3\xbd",7},1,&visible)==1 && visible==0);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){0},3,&visible)==-1 && visible==SIZE_MAX);
    CHECK(libai_model_list_filter_index(NULL,(ide_provider_text){0},0,&visible)==-1 && visible==SIZE_MAX);
    size_t mapped[4]={99,99,99,99},mapping_count=0;
    CHECK(libai_model_list_filter_indices(&list,(ide_provider_text){"latest",6},NULL,0,&mapping_count)==1 && mapping_count==2);
    CHECK(libai_model_list_filter_indices(&list,(ide_provider_text){"latest",6},mapped,1,&mapping_count)==1 && mapping_count==2);
    CHECK(mapped[0]==99 && mapped[1]==99 && mapped[2]==99 && mapped[3]==99);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){"latest",6},mapped,2,&mapping_count) &&
        mapping_count==2 && mapped[0]==0 && mapped[1]==2 && mapped[2]==99);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){0},mapped,4,&mapping_count) &&
        mapping_count==3 && mapped[0]==0 && mapped[1]==1 && mapped[2]==2 && mapped[3]==99);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){"LATEST",6},NULL,0,&mapping_count) && !mapping_count);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){"\xc4\x8d" "esk\xc3\xbd",7},mapped,4,&mapping_count) &&
        mapping_count==1 && mapped[0]==1);
    /* Sort only the row map, not the provider-owned ordering or duplicates. */
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){0},mapped,4,&mapping_count) &&
        mapping_count==3 && mapped[0]==1 && mapped[1]==0 && mapped[2]==2 && mapped[3]==99);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,0,&visible)==1 && visible==1);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,1,&visible)==1 && visible==0);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,2,&visible)==1 && visible==2);
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){"latest",6},mapped,4,&mapping_count) &&
        mapping_count==2 && mapped[0]==0 && mapped[1]==2);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,2,&visible)==1 && visible==1);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,1,&visible)==0 && visible==SIZE_MAX);
    CHECK(libai_model_list_mapped_row(&list,NULL,0,1,&visible)==0 && visible==SIZE_MAX);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,3,&visible)==-1 && visible==SIZE_MAX);
    CHECK(libai_model_list_mapped_row(&list,NULL,1,1,&visible)==-1 && visible==SIZE_MAX);
    CHECK(libai_model_list_mapped_row(NULL,mapped,mapping_count,0,&visible)==-1 && visible==SIZE_MAX);
    CHECK(libai_model_list_sorted_indices(&list,(ide_provider_text){0},NULL,0,&mapping_count)==1 && mapping_count==3);
    CHECK(libai_model_list_sorted_indices(&list,(ide_provider_text){0},mapped,1,&mapping_count)==1 &&
        mapping_count==3 && mapped[0]==0 && mapped[1]==2);
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){"LATEST",6},NULL,0,&mapping_count) && !mapping_count);
    CHECK(libai_model_list_find(&list,(ide_provider_text){names[1],strlen(names[1])},&index)==1 && index==1);
    libai_model_selection selection;
    CHECK(!libai_model_list_select(&list,(ide_provider_text){names[1],strlen(names[1])},0,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==1 &&
        !strcmp(selection.id.data,names[1]));
    CHECK(!libai_model_list_select(&list,(ide_provider_text){names[0],strlen(names[0])},1,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==0);
    char previous[64];
    size_t required=0;
    CHECK(libai_model_list_copy_id(&list,1,NULL,0,&required)==1 &&
        required==strlen(names[1])+1);
    memset(previous,'X',sizeof previous);
    CHECK(libai_model_list_copy_id(&list,1,previous,required-1,&required)==1 &&
        previous[0]=='X' && previous[sizeof previous-1]=='X');
    CHECK(!libai_model_list_copy_id(&list,1,previous,required,&required) &&
        !strcmp(previous,names[1]) && previous[required]=='X');
    CHECK(libai_model_list_copy_id(&list,99,previous,sizeof previous,&required)==-1 && !required);

    CHECK(!libai_model_list_reset(&list) && !list.count && !list.text_used);
    const char compatible[]="{\"data\":[{\"id\":\"local/\\u65e5\\u672c:latest\"},{\"id\":\"another\"}]}";
    CHECK(libai_llama_models_decode(compatible,sizeof compatible-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(list.count==2);
    size=(libai_model_list_size){0};
    CHECK(libai_llama_models_decode(compatible,sizeof compatible-1,libai_model_list_measure,&size)==IDE_PROVIDER_OK);
    CHECK(size.entry_count==list.count && size.text_bytes==list.text_used);
    ide_provider_text view;
    CHECK(!libai_model_list_get(&list,0,&view) &&
        !strcmp(view.data,"local/\xe6\x97\xa5\xe6\x9c\xac:latest"));
    CHECK(!libai_model_list_get(&list,1,&view) && !strcmp(view.data,"another"));
    CHECK(libai_model_list_get(&list,2,&view)==-1 && !view.data && !view.len);
    CHECK(libai_model_list_find(&list,(ide_provider_text){"local:latest",12},&index)==0);
    CHECK(!libai_model_list_select(&list,(ide_provider_text){names[0],strlen(names[0])},0,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_NONE && selection.index==SIZE_MAX &&
        !selection.id.data && !selection.id.len);
    CHECK(!libai_model_list_select(&list,(ide_provider_text){names[0],strlen(names[0])},1,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_FIRST && selection.index==0 &&
        !strcmp(selection.id.data,"local/\xe6\x97\xa5\xe6\x9c\xac:latest"));
    CHECK(!libai_model_list_select(&list,(ide_provider_text){0},0,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_NONE);
    CHECK(!libai_model_list_select(&list,(ide_provider_text){0},1,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_FIRST && selection.index==0);

    /* Refresh replaces list storage and changes the retained ID's index. */
    CHECK(!libai_model_list_reset(&list));
    const char refreshed[]="{\"data\":[{\"id\":\"local/\\u010desk\\u00fd:q4\"},{\"id\":\"another\"}]}";
    CHECK(libai_llama_models_decode(refreshed,sizeof refreshed-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(!libai_model_list_select(&list,(ide_provider_text){previous,strlen(previous)},0,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==0 &&
        !strcmp(selection.id.data,names[1]));

    CHECK(!libai_model_list_reset(&list));
    const char sorting[]="{\"data\":[{\"id\":\"abc\"},{\"id\":\"ab\"},{\"id\":\"ABC\"},{\"id\":\"ab\"}]}";
    CHECK(libai_llama_models_decode(sorting,sizeof sorting-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(!verify_pages(&list,(ide_provider_text){0}));
    CHECK(!verify_pages(&list,(ide_provider_text){"ab",2}));
    CHECK(!verify_pages(&list,(ide_provider_text){"AB",2}));
    size_t page_index=SIZE_MAX,page_written=9,page_total=9;
    CHECK(libai_model_list_filter_page(NULL,(ide_provider_text){0},0,&page_index,1,&page_written,&page_total)==-1 && !page_written && !page_total && page_index==SIZE_MAX);
    CHECK(libai_model_list_filter_page(&list,(ide_provider_text){NULL,1},0,&page_index,1,&page_written,&page_total)==-1 && !page_written && !page_total && page_index==SIZE_MAX);
    CHECK(libai_model_list_filter_page(&list,(ide_provider_text){0},0,NULL,1,&page_written,&page_total)==-1 && !page_written && !page_total);
    CHECK(libai_model_list_filter_page(&list,(ide_provider_text){0},0,&page_index,1,&page_written,&page_written)==-1 && page_index==SIZE_MAX);
    CHECK(libai_model_list_filter_page(&list,(ide_provider_text){0},0,&page_index,1,NULL,&page_total)==-1);
    CHECK(libai_model_list_filter_page(&list,(ide_provider_text){0},0,&page_index,1,&page_written,NULL)==-1);
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){0},mapped,4,&mapping_count) &&
        mapping_count==4 && mapped[0]==2 && mapped[1]==1 && mapped[2]==3 && mapped[3]==0);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,3,&visible)==1 && visible==2);
    CHECK(libai_model_list_mapped_row(&list,mapped,mapping_count,1,&visible)==1 && visible==1);
    CHECK(!libai_model_list_select_mapped(&list,mapped,mapping_count,
        (ide_provider_text){"ab",2},0,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==1 &&
        visible==1 && !strcmp(selection.id.data,"ab"));
    CHECK(!libai_model_list_select_mapped(&list,mapped,mapping_count,
        (ide_provider_text){"absent",6},1,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_FIRST && selection.index==2 &&
        visible==0 && !strcmp(selection.id.data,"ABC"));
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){"abc",3},mapped,4,&mapping_count) &&
        mapping_count==1 && mapped[0]==0);
    CHECK(!libai_model_list_select_mapped(&list,mapped,mapping_count,
        (ide_provider_text){"ab",2},0,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_NONE && selection.index==SIZE_MAX &&
        visible==SIZE_MAX && !selection.id.data);
    CHECK(!libai_model_list_select_mapped(&list,mapped,mapping_count,
        (ide_provider_text){"ab",2},1,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_FIRST && selection.index==0 &&
        visible==0 && !strcmp(selection.id.data,"abc"));
    CHECK(!libai_model_list_select_mapped(&list,NULL,0,(ide_provider_text){0},1,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_NONE && visible==SIZE_MAX);
    CHECK(libai_model_list_select_mapped(&list,NULL,1,(ide_provider_text){0},1,&selection,&visible)==-1 &&
        selection.kind==LIBAI_MODEL_SELECTION_NONE && visible==SIZE_MAX);
    CHECK(!libai_model_list_sorted_indices(&list,(ide_provider_text){0},mapped,4,&mapping_count));
    CHECK(!libai_model_list_unique_map(&list,mapped,&mapping_count) &&
        mapping_count==3 && mapped[0]==2 && mapped[1]==1 && mapped[2]==0);
    CHECK(list.count==4 && !libai_model_list_get(&list,3,&view) && !strcmp(view.data,"ab"));
    CHECK(!libai_model_list_select_mapped(&list,mapped,mapping_count,
        (ide_provider_text){"ab",2},0,&selection,&visible));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_EXACT && selection.index==1 && visible==1);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){0},mapped,4,&mapping_count));
    CHECK(!libai_model_list_unique_map(&list,mapped,&mapping_count) &&
        mapping_count==3 && mapped[0]==0 && mapped[1]==1 && mapped[2]==2);
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){"ab",2},mapped,4,&mapping_count));
    CHECK(!libai_model_list_unique_map(&list,mapped,&mapping_count) &&
        mapping_count==2 && mapped[0]==0 && mapped[1]==1);
    mapping_count=0;
    CHECK(!libai_model_list_unique_map(&list,NULL,&mapping_count) && !mapping_count);
    CHECK(libai_model_list_sorted_indices(NULL,(ide_provider_text){0},mapped,4,&mapping_count)==-1 && !mapping_count);

    /* A caller-sized exact-fit store includes the terminating NUL. One
     * more ordinary entry is refused without pretending the list is complete. */
    char small[6];
    libai_model_list_entry one[1];
    list=libai_model_list_begin(small,sizeof small,one,1);
    const char fit[]="{\"data\":[{\"id\":\"abcde\"}]}";
    CHECK(libai_llama_models_decode(fit,sizeof fit-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(list.count==1 && list.text_used==sizeof small && !strcmp(small,"abcde"));
    CHECK(!libai_model_list_reset(&list));
    const char extra[]="{\"data\":[{\"id\":\"abcde\"},{\"id\":\"second\"}]}";
    CHECK(libai_llama_models_decode(extra,sizeof extra-1,libai_model_list_sink,&list)==IDE_PROVIDER_SINK);
    CHECK(list.count==1 && list.text_used==sizeof small && !strcmp(small,"abcde"));
    CHECK(!libai_model_list_reset(&list));
    const char empty[]="{\"data\":[]}";
    CHECK(libai_llama_models_decode(empty,sizeof empty-1,libai_model_list_sink,&list)==IDE_PROVIDER_OK);
    CHECK(!list.count && !list.text_used);
    CHECK(!verify_pages(&list,(ide_provider_text){0}));
    CHECK(!libai_model_list_filter_indices(&list,(ide_provider_text){0},NULL,0,&mapping_count) && !mapping_count);
    CHECK(libai_model_list_filter_index(&list,(ide_provider_text){0},0,&visible)==-1 && visible==SIZE_MAX);
    CHECK(!libai_model_list_filter_count(&list,(ide_provider_text){0},&rows) && !rows);
    CHECK(libai_model_list_filter_row(&list,(ide_provider_text){0},0,&match)==0 && match==SIZE_MAX);
    CHECK(libai_model_list_search(&list,(ide_provider_text){0},0,&match)==0 && match==SIZE_MAX);

    CHECK(!libai_model_list_select(&list,(ide_provider_text){0},1,&selection));
    CHECK(selection.kind==LIBAI_MODEL_SELECTION_NONE && selection.index==SIZE_MAX);

    size=(libai_model_list_size){0};
    CHECK(libai_llama_models_decode(empty,sizeof empty-1,libai_model_list_measure,&size)==IDE_PROVIDER_OK);
    CHECK(!size.entry_count && !size.text_bytes);
    CHECK(libai_llama_models_decode(fit,sizeof fit-1,libai_model_list_measure,&size)==IDE_PROVIDER_OK);
    CHECK(size.entry_count==1 && size.text_bytes==sizeof small);
    return 0;
}
