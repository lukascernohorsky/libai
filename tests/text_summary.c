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

static int same_response(libai_response_summary a,libai_response_summary b)
{
    return equal(a.text,b.text) &&
        a.cache.usage.completions==b.cache.usage.completions &&
        a.cache.usage.input_measured==b.cache.usage.input_measured &&
        a.cache.usage.output_measured==b.cache.usage.output_measured &&
        a.cache.usage.input_tokens==b.cache.usage.input_tokens &&
        a.cache.usage.output_tokens==b.cache.usage.output_tokens &&
        a.cache.cached_measured==b.cache.cached_measured &&
        a.cache.cached_tokens==b.cache.cached_tokens &&
        a.cache.paired_measured==b.cache.paired_measured &&
        a.cache.paired_input_tokens==b.cache.paired_input_tokens &&
        a.cache.paired_cached_tokens==b.cache.paired_cached_tokens;
}

static void test_response_summary(void)
{
    fixture f={0};
    ide_provider provider={.context=&f,.chat=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_CHAT,.model={"model",5},
        .messages=&message,.count=1};
    libai_text_output output;
    libai_text_output_result result;
    libai_response_summary s={0},single[4]={0};
    const libai_completion_details details[]={
        {{10,2,3},4,1}, {{0,0,0},0,0}, {{0,0,3},0,1}, {{0,3,2},1,1}
    };
    const char *texts[]={"hello\n","","x","\n\n"};
    assert(!libai_text_output_init(&output,NULL,0,NULL,NULL));
    for (size_t i=0;i<4;i++) {
        size_t len=0; while (texts[i][len]) ++len;
        for (size_t split=0;split<=len;split++) {
            f=(fixture){texts[i],len,split,0};
            libai_response_summary once={0};
            assert(!libai_text_output_reset(&output));
            int status=libai_text_output_finish(&output,
                ide_provider_execute(&provider,&request,libai_text_output_sink,&output),&result);
            assert(!status && !libai_response_summary_add(&once,status,&result.metrics,&details[i]));
            assert(once.text.completions==1 && once.text.bytes==len &&
                once.cache.usage.completions==1);
            if (!split) single[i]=once;
            else assert(same_response(once,single[i]));
        }
        assert(!libai_response_summary_merge(&s,&single[i]));
    }
    assert(s.text.completions==4 && s.text.empty_completions==1 &&
        s.text.bytes==9 && s.text.lines==4 && s.text.lf_terminated==2);
    assert(s.cache.usage.input_measured==2 && s.cache.usage.output_measured==3 &&
        s.cache.usage.input_tokens==10 && s.cache.usage.output_tokens==5 &&
        s.cache.cached_measured==3 && s.cache.cached_tokens==5 &&
        s.cache.paired_measured==2 && s.cache.paired_cached_tokens==4);
    libai_cache_report report;
    assert(!libai_cache_summary_report(&s.cache,&report) && report.measured==2 &&
        report.input_tokens==10 && report.cached_tokens==4 &&
        report.uncached_tokens==6 && !report.complete);
    for(size_t split=0;split<=4;split++) {
        libai_response_summary a={0},b={0};
        for(size_t i=0;i<4;i++)
            assert(!libai_response_summary_merge(i<split?&a:&b,&single[i]));
        libai_response_summary before_b=b;
        assert(!libai_response_summary_merge(&a,&b) && same_response(a,s));
        assert(same_response(b,before_b));
    }
    libai_response_summary before=s, bad=s;
    ++bad.text.completions;
    assert(!libai_response_summary_valid(&bad));
    assert(libai_response_summary_merge(&s,&bad)==-1 && same_response(s,before));
    assert(libai_response_summary_merge(&s,&s)==-1 && same_response(s,before));
    assert(libai_response_summary_merge(&s,NULL)==-1 && same_response(s,before));
    const libai_text_metrics empty={0},invalid={0,0,1,0};
    const libai_completion_details unknown_bits={{0,0,4},0,0};
    const libai_completion_details bad_cache={{1,0,1},2,1};
    assert(libai_response_summary_add(&s,0,&empty,NULL)==-1 && same_response(s,before));
    assert(libai_response_summary_add(&s,0,&invalid,&details[0])==-1 && same_response(s,before));
    assert(libai_response_summary_add(&s,0,&empty,&unknown_bits)==-1 && same_response(s,before));
    assert(libai_response_summary_add(&s,0,&empty,&bad_cache)==-1 && same_response(s,before));
    for (int fail=1;fail<=2;fail++) {
        f=(fixture){"",0,0,fail};
        assert(!libai_text_output_reset(&output));
        int status=libai_text_output_finish(&output,
            ide_provider_execute(&provider,&request,libai_text_output_sink,&output),&result);
        assert(status==-1 && libai_response_summary_add(&s,status,&result.metrics,&details[0])==-1);
        assert(same_response(s,before));
    }
    /* A valid text addition must not commit when token arithmetic overflows. */
    libai_response_summary full={0};
    const libai_completion_details max_input={{SIZE_MAX,0,1},0,0};
    assert(!libai_response_summary_add(&full,0,&empty,&max_input));
    before=full;
    assert(libai_response_summary_add(&full,0,&empty,&details[0])==-1 &&
        same_response(full,before));
    assert(libai_response_summary_merge(&full,&single[0])==-1 && same_response(full,before));
    /* Likewise when text arithmetic overflows before updating usage. */
    full=single[1];
    full.text=(libai_text_summary){1,0,0,SIZE_MAX,0,1};
    before=full;
    assert(libai_response_summary_merge(&full,&single[0])==-1 && same_response(full,before));
}

int main(void)
{
    test_response_summary();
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
    before=zero;
    assert(libai_text_summary_merge(&zero,&zero)==-1 && equal(zero,before));
    return 0;
}
