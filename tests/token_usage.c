/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>
int main(void)
{
    size_t n=1;
    libai_token_usage u={0,0,0};
    assert(libai_usage_total(u,&n)==-1 && n==0);
    u.known=LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT;
    assert(libai_usage_total(u,&n)==0 && n==0);
    u.input=26000; u.output=100;
    assert(libai_usage_total(u,&n)==0 && n==26100);
    u.input=SIZE_MAX;
    assert(libai_usage_total(u,&n)==-1 && n==0);
    assert(libai_usage_total(u,NULL)==-1);
    /* Unknown fields may contain stale values, but flag bits must be defined. */
    for (unsigned flags=0;flags<256;++flags) {
        libai_token_usage value={9,4,flags};
        libai_usage_summary summary={0};
        libai_cache_summary cache={0};
        libai_response_summary response={0};
        const libai_completion_details details={value,3,1};
        const libai_text_metrics empty={0};
        int valid=flags<4;
        n=99;
        assert((libai_usage_total(value,&n)==0)==(flags==3));
        assert(n==(flags==3?13u:0u));
        n=99;
        assert((libai_completion_uncached_input(&details,&n)==0)==(valid && (flags&1u)));
        assert(n==(valid && (flags&1u)?6u:0u));
        assert((libai_usage_summary_add(&summary,value)==0)==valid);
        assert((libai_cache_summary_add(&cache,&details)==0)==valid);
        assert((libai_response_summary_add(&response,0,&empty,&details)==0)==valid);
        assert(summary.completions==(size_t)valid && cache.usage.completions==(size_t)valid && response.text.completions==(size_t)valid);
        assert(summary.input_tokens==(valid && (flags&1u)?9u:0u));
        assert(summary.output_tokens==(valid && (flags&2u)?4u:0u));
        assert(cache.cached_tokens==(valid?3u:0u));
        assert(libai_usage_summary_valid(&summary) && libai_cache_summary_valid(&cache) && libai_response_summary_valid(&response));
    }
    return 0;
}
