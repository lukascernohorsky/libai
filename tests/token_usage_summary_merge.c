/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_usage_summary first={0},second={0},third={0},combined={0},empty={0};
    libai_token_usage complete;
    CHECK(!libai_usage_summary_add(&first,(libai_token_usage){20,5,3}));
    CHECK(!libai_usage_summary_add(&first,(libai_token_usage){10,0,3}));
    CHECK(!libai_usage_summary_merge(&combined,&first));
    CHECK(combined.completions==2 && combined.input_tokens==30 && combined.output_tokens==5);
    CHECK(!libai_usage_summary_complete(&combined,&complete) &&
        complete.known==3 && complete.input==30 && complete.output==5);
    CHECK(first.completions==2 && first.input_measured==2 && first.output_measured==2);

    /* A separate period with a missing output count retains complete input
     * coverage, but its measured output sum is not treated as a full total. */
    CHECK(!libai_usage_summary_add(&second,(libai_token_usage){0,99,LIBAI_USAGE_INPUT}));
    CHECK(!libai_usage_summary_merge(&combined,&second));
    CHECK(combined.completions==3 && combined.input_measured==3 && combined.output_measured==2);
    CHECK(combined.input_tokens==30 && combined.output_tokens==5);
    CHECK(!libai_usage_summary_complete(&combined,&complete) &&
        complete.known==LIBAI_USAGE_INPUT && complete.input==30 && !complete.output);
    CHECK(second.completions==1 && second.input_measured==1 && !second.output_measured);
    /* Another period had output but not input coverage. */
    CHECK(!libai_usage_summary_add(&third,(libai_token_usage){999,7,LIBAI_USAGE_OUTPUT}));
    CHECK(!libai_usage_summary_add(&third,(libai_token_usage){999,999,0}));
    CHECK(!libai_usage_summary_merge(&combined,&third));
    CHECK(combined.completions==5 && combined.input_measured==3 && combined.output_measured==3);
    CHECK(combined.input_tokens==30 && combined.output_tokens==12);
    CHECK(!libai_usage_summary_complete(&combined,&complete) && !complete.known);
    CHECK(!libai_usage_summary_merge(&combined,&empty));
    CHECK(combined.completions==5 && combined.output_tokens==12);
    CHECK(libai_usage_summary_merge(&combined,&combined)==-1 && combined.completions==5);
    /* Regrouping the same disjoint periods produces identical accounting. */
    libai_usage_summary other={0};
    CHECK(!libai_usage_summary_merge(&other,&second));
    CHECK(!libai_usage_summary_merge(&other,&third));
    CHECK(!libai_usage_summary_merge(&other,&first));
    CHECK(other.completions==combined.completions &&
        other.input_measured==combined.input_measured && other.output_measured==combined.output_measured &&
        other.input_tokens==combined.input_tokens && other.output_tokens==combined.output_tokens);
    /* Ordinary finite counters must not silently lose a completed period. */
    libai_usage_summary large={SIZE_MAX,0,0,0,0};
    CHECK(libai_usage_summary_merge(&combined,&large)==-1);
    CHECK(combined.completions==5 && combined.input_tokens==30 && combined.output_tokens==12);
    large=(libai_usage_summary){1,1,1,SIZE_MAX,1};
    CHECK(libai_usage_summary_merge(&combined,&large)==-1);
    CHECK(combined.completions==5 && combined.input_tokens==30 && combined.output_tokens==12);
    large=(libai_usage_summary){1,1,1,1,SIZE_MAX};
    CHECK(libai_usage_summary_merge(&combined,&large)==-1);
    CHECK(combined.completions==5 && combined.input_tokens==30 && combined.output_tokens==12);
    CHECK(libai_usage_summary_merge(NULL,&first)==-1);
    CHECK(libai_usage_summary_merge(&combined,NULL)==-1 && combined.completions==5);
    return 0;
}
