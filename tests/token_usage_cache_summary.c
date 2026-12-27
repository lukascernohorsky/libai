/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage.h"
#include <assert.h>

static int same(libai_cache_summary a,libai_cache_summary b)
{
    return a.usage.completions==b.usage.completions &&
        a.usage.input_measured==b.usage.input_measured &&
        a.usage.output_measured==b.usage.output_measured &&
        a.usage.input_tokens==b.usage.input_tokens &&
        a.usage.output_tokens==b.usage.output_tokens &&
        a.cached_measured==b.cached_measured && a.cached_tokens==b.cached_tokens &&
        a.paired_measured==b.paired_measured &&
        a.paired_input_tokens==b.paired_input_tokens && a.paired_cached_tokens==b.paired_cached_tokens;
}
int main(void)
{
    const libai_completion_details details[]={
        {{42,7,3},30,1},{{0,0,3},0,1},{{100,3,3},999,0},
        {{999,1,2},7,1},{{999,999,0},999,0}
    };
    libai_cache_summary all={0},left={0},right={0},empty={0};
    libai_completion_details out;
    size_t uncached;
    assert(!libai_cache_summary_complete(&all,&out) && !out.usage.known && !out.cached_input_known);
    for(size_t i=0;i<5;i++){
        assert(!libai_cache_summary_add(&all,&details[i]));
        assert(libai_cache_summary_valid(&all));
        assert(!libai_cache_summary_add(i<2?&left:&right,&details[i]));
    }
    assert(!libai_cache_summary_complete(&left,&out));
    assert(out.usage.known==3 && out.usage.input==42 && out.usage.output==7);
    assert(out.cached_input_known==1 && out.cached_input==30);
    assert(!libai_completion_uncached_input(&out,&uncached) && uncached==12);
    assert(all.usage.completions==5 && all.usage.input_measured==3 &&
        all.usage.input_tokens==142 && all.usage.output_measured==4 &&
        all.usage.output_tokens==11 && all.cached_measured==3 &&
        all.cached_tokens==37 && all.paired_measured==2 &&
        all.paired_input_tokens==42 && all.paired_cached_tokens==30);
    assert(!libai_cache_summary_complete(&all,&out) && !out.usage.known && !out.cached_input_known);
    libai_cache_summary prior=right;
    assert(!libai_cache_summary_merge(&left,&right) && same(left,all) && same(right,prior));
    assert(!libai_cache_summary_merge(&left,&empty) && same(left,all));
    assert(!libai_cache_summary_merge(&empty,&all) && same(empty,all));
    assert(libai_cache_summary_merge(&all,&all)==-1 && same(all,left));
    const libai_completion_details impossible={{3,0,1},4,1},flag={{3,0,1},0,2};
    assert(libai_cache_summary_add(&all,&impossible)==-1 && same(all,left));
    assert(libai_cache_summary_add(&all,&flag)==-1 && same(all,left));
    libai_cache_summary invalid=all;
    invalid.paired_measured=0;
    assert(!libai_cache_summary_valid(&invalid));
    assert(libai_cache_summary_merge(&all,&invalid)==-1 && same(all,left));
    assert(libai_cache_summary_complete(&invalid,&out)==-1 && !out.cached_input_known && !out.usage.known);
    libai_cache_summary huge={0},one={0};
    const libai_completion_details max={{0,0,0},SIZE_MAX,1},small={{0,0,0},1,1};
    assert(!libai_cache_summary_add(&huge,&max));
    assert(!libai_cache_summary_add(&one,&small));
    prior=huge;
    assert(libai_cache_summary_add(&huge,&small)==-1 && same(huge,prior));
    assert(libai_cache_summary_merge(&huge,&one)==-1 && same(huge,prior));
    assert(!libai_cache_summary_complete(&huge,&out) && out.cached_input_known==1 &&
        out.cached_input==SIZE_MAX && !out.usage.known);
    assert(libai_completion_uncached_input(&out,&uncached)==-1 && !uncached);
    /* All 4^4 patterns of independent input and cache coverage.
     * Each split's merge must equal the direct accumulation. */
    for(unsigned mask=0;mask<256;mask++){
        libai_cache_summary direct={0},parts[2]={0};
        for(unsigned i=0;i<4;i++){
            unsigned bits=(mask>>(2*i))&3u;
            libai_completion_details d={{i+2,1,(bits&1u)|LIBAI_USAGE_OUTPUT},i,bits>>1};
            assert(!libai_cache_summary_add(&direct,&d));
            assert(!libai_cache_summary_add(&parts[i/2],&d));
        }
        assert(!libai_cache_summary_merge(&parts[0],&parts[1]));
        assert(same(direct,parts[0]) && libai_cache_summary_valid(&direct));
    }
    return 0;
}
