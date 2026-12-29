/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

typedef struct {
    const char *text;
    size_t len,split;
    int fail;
} fixture;

static ide_provider_result run(void *arg,const ide_provider_request *r,
    ide_provider_sink sink,void *ctx)
{
    fixture *f=arg;
    assert(r->operation==IDE_PROVIDER_CHAT);
    if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text,f->split},ctx) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text+f->split,f->len-f->split},ctx))
        return IDE_PROVIDER_SINK;
    if (f->fail==1) return IDE_PROVIDER_OK;
    if (sink(IDE_PROVIDER_DONE,(ide_provider_text){0},ctx)) return IDE_PROVIDER_SINK;
    return f->fail==2?IDE_PROVIDER_FAILED:IDE_PROVIDER_OK;
}

static int equal(libai_text_summary a,libai_text_summary b)
{
    return a.completions==b.completions &&
        a.empty_completions==b.empty_completions &&
        a.lf_terminated==b.lf_terminated && a.bytes==b.bytes &&
        a.line_breaks==b.line_breaks && a.lines==b.lines;
}

int main(void)
{
    static const char *const text[]={"","a","\n","a\n","a\r\nb","Žluťoučký","\r","\n\n","x\0y"};
    static const size_t lens[]={0,1,1,2,4,sizeof("Žluťoučký")-1,1,2,3};
    libai_text_summary period={0}, reference={0}, before;
    libai_text_summary single[sizeof(text)/sizeof(text[0])]={0};
    fixture f={0};
    ide_provider provider={.context=&f,.chat=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_CHAT,.model={"model",5},.messages=&message,.count=1};
    libai_text_output output;
    libai_text_output_result result;
    assert(!libai_text_output_init(&output,NULL,0,NULL,NULL));
    for (size_t i=0;i<sizeof(text)/sizeof(text[0]);++i) {
        size_t breaks=0, len=lens[i];
        unsigned last_lf=len && text[i][len-1]=='\n';
        for(size_t j=0;j<len;++j) breaks+=text[i][j]=='\n';
        libai_text_summary expected={1,len==0,last_lf,len,breaks,breaks+(len&&!last_lf)};
        for(size_t split=0;split<=len;++split) {
            f=(fixture){text[i],len,split,0};
            libai_text_summary once={0};
            assert(!libai_text_output_reset(&output));
            int status=libai_text_output_finish(&output,
                ide_provider_execute(&provider,&request,libai_text_output_sink,&output),&result);
            assert(!status && !libai_text_summary_add(&once,status,&result.metrics));
            assert(equal(once,expected));
        }
        single[i]=expected;
        assert(!libai_text_summary_merge(&period,&single[i]));
        reference.completions++;
        reference.empty_completions+=len==0;
        reference.lf_terminated+=last_lf;
        reference.bytes+=len;
        reference.line_breaks+=breaks;
        reference.lines+=breaks+(len&&!last_lf);
    }
    assert(equal(period,reference));
    for(size_t split=0;split<=sizeof(single)/sizeof(single[0]);++split) {
        libai_text_summary first={0},second={0};
        for(size_t i=0;i<sizeof(single)/sizeof(single[0]);++i)
            assert(!libai_text_summary_merge(i<split?&first:&second,&single[i]));
        assert(!libai_text_summary_merge(&first,&second));
        assert(equal(first,period));
    }

    /* A failed provider completion is not an empty response, including
     * an otherwise empty success without DONE and a failure after DONE. */
    before=period;
    for(int fail=1;fail<=2;++fail) {
        f=(fixture){"",0,0,fail};
        assert(!libai_text_output_reset(&output));
        int status=libai_text_output_finish(&output,
            ide_provider_execute(&provider,&request,libai_text_output_sink,&output),&result);
        assert(status==-1 && libai_text_summary_add(&period,status,&result.metrics)==-1);
        assert(equal(period,before));
    }
    const libai_text_metrics invalid[]={
        {0,0,1,0},{0,1,1,0},{0,0,0,1},{1,0,1,2},
        {2,3,3,1},{1,1,2,0},{2,1,1,0},{2,1,2,1}
    };
    for(size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        assert(libai_text_summary_add(&period,0,&invalid[i])==-1);
        assert(equal(period,before));
    }
    const libai_text_summary bad[]={
        {0,1,0,0,0,0},{1,1,1,0,0,0},{0,0,0,1,0,1},
        {2,0,0,1,0,1},{1,0,1,1,0,1},{1,0,0,1,1,1},
        {1,0,0,1,0,2},{1,0,0,2,1,1}
    };
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        assert(libai_text_summary_merge(&period,&bad[i])==-1);
        assert(equal(period,before));
    }
    libai_text_summary full={SIZE_MAX,SIZE_MAX,0,0,0,0};
    before=full;
    assert(libai_text_summary_merge(&full,&single[0])==-1 && equal(full,before));
    full=(libai_text_summary){1,0,0,SIZE_MAX,0,1}; before=full;
    assert(libai_text_summary_merge(&full,&single[1])==-1 && equal(full,before));
    libai_text_summary zero={0};
    assert(!libai_text_summary_merge(&zero,&period) && equal(zero,period));
    assert(!libai_text_summary_merge(&zero,&(libai_text_summary){0}) && equal(zero,period));
    assert(libai_text_summary_add(NULL,0,&result.metrics)==-1);
    assert(libai_text_summary_merge(&zero,NULL)==-1);
    return 0;
}
