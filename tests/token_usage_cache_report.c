/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage.h"
#include <assert.h>

static void add(libai_cache_summary *s, size_t in, unsigned in_known,
    size_t cached, unsigned cache_known)
{
    libai_completion_details d={{in,0,in_known},cached,cache_known};
    assert(!libai_cache_summary_add(s,&d));
}

int main(void)
{
    libai_cache_summary s={0};
    libai_cache_report r;
    assert(!libai_cache_summary_report(&s,&r));
    assert(!r.completions && !r.measured && !r.measured_known && !r.complete && !r.ratio_known);
    add(&s,100,LIBAI_USAGE_INPUT,0,0);
    add(&s,0,0,25,1);
    assert(!libai_cache_summary_report(&s,&r));
    assert(r.completions==2 && !r.measured && !r.measured_known && !r.ratio_known);
    add(&s,0,LIBAI_USAGE_INPUT,0,1);
    assert(!libai_cache_summary_report(&s,&r));
    assert(r.measured_known && !r.complete && !r.ratio_known && r.measured==1);
    assert(!r.input_tokens && !r.cached_tokens && !r.uncached_tokens);
    add(&s,100,LIBAI_USAGE_INPUT,75,1);
    assert(!libai_cache_summary_report(&s,&r));
    assert(r.completions==4 && r.measured==2 && r.measured_known && !r.complete && r.ratio_known);
    assert(r.input_tokens==100 && r.cached_tokens==75 && r.uncached_tokens==25);

    libai_cache_summary zero={0},large={0};
    add(&zero,0,LIBAI_USAGE_INPUT,0,1);
    assert(!libai_cache_summary_report(&zero,&r) && r.complete && r.measured_known && !r.ratio_known);
    add(&large,SIZE_MAX,LIBAI_USAGE_INPUT,SIZE_MAX-1,1);
    assert(!libai_cache_summary_report(&large,&r) && r.complete && r.ratio_known);
    assert(r.input_tokens==SIZE_MAX && r.cached_tokens==SIZE_MAX-1 && r.uncached_tokens==1);
    assert(!libai_cache_summary_merge(&large,&zero));
    assert(!libai_cache_summary_report(&large,&r) && r.complete && r.measured==2 && r.completions==2);
    assert(r.input_tokens==SIZE_MAX && r.cached_tokens==SIZE_MAX-1 && r.uncached_tokens==1);

    /* Each of the 4^4 coverage patterns: compare the report with a
     * straightforward reference over only jointly observed completions. */
    for(unsigned mask=0;mask<256;mask++) {
        libai_cache_summary period={0};
        size_t paired=0,input=0,cached=0;
        for(unsigned i=0;i<4;i++) {
            unsigned bits=(mask>>(2*i))&3u;
            add(&period,i+1,bits&1u,i,bits>>1);
            if(bits==3u) { ++paired; input+=i+1; cached+=i; }
        }
        assert(!libai_cache_summary_report(&period,&r));
        assert(r.completions==4 && r.measured==paired);
        assert(r.measured_known==(paired!=0) && r.complete==(paired==4) && r.ratio_known==(input!=0));
        assert(r.input_tokens==input && r.cached_tokens==cached && r.uncached_tokens==input-cached);
    }
    large.paired_cached_tokens=SIZE_MAX;
    assert(libai_cache_summary_report(&large,&r)==-1 && !r.completions && !r.measured && !r.input_tokens &&
        !r.cached_tokens && !r.uncached_tokens && !r.measured_known && !r.complete && !r.ratio_known);
    assert(libai_cache_summary_report(NULL,&r)==-1);
    assert(libai_cache_summary_report(&s,NULL)==-1);
    return 0;
}
