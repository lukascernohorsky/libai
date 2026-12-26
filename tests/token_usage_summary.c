/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_usage_summary summary={0};
    libai_token_usage complete;
    size_t total;
    CHECK(!libai_usage_summary_complete(&summary,&complete));
    CHECK(!complete.known && !complete.input && !complete.output);
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){100,25,3}));
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){120,0,3}));
    CHECK(summary.completions==2 && summary.input_measured==2 && summary.output_measured==2);
    CHECK(!libai_usage_summary_complete(&summary,&complete));
    CHECK(complete.known==3 && complete.input==220 && complete.output==25);
    CHECK(!libai_usage_total(complete,&total) && total==245);
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){150,999,LIBAI_USAGE_INPUT}));
    CHECK(summary.completions==3 && summary.input_measured==3 && summary.output_measured==2);
    CHECK(summary.input_tokens==370 && summary.output_tokens==25);
    CHECK(!libai_usage_summary_complete(&summary,&complete));
    CHECK(complete.known==LIBAI_USAGE_INPUT && complete.input==370 && !complete.output);
    CHECK(libai_usage_total(complete,&total)==-1 && !total);
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){999,15,LIBAI_USAGE_OUTPUT}));
    CHECK(summary.completions==4 && summary.input_measured==3 && summary.output_measured==3);
    CHECK(summary.input_tokens==370 && summary.output_tokens==40);
    CHECK(!libai_usage_summary_complete(&summary,&complete) && !complete.known);
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){999,999,0}));
    CHECK(summary.completions==5 && summary.input_measured==3 && summary.output_measured==3);
    CHECK(summary.input_tokens==370 && summary.output_tokens==40);

    /* A new accounting period has independent coverage. */
    summary=(libai_usage_summary){0};
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){99,0,LIBAI_USAGE_OUTPUT}));
    CHECK(!libai_usage_summary_complete(&summary,&complete));
    CHECK(complete.known==LIBAI_USAGE_OUTPUT && !complete.output);

    /* Preserve complete prior accounting when a field cannot be extended. */
    summary=(libai_usage_summary){1,1,1,SIZE_MAX-1,8};
    CHECK(libai_usage_summary_add(&summary,(libai_token_usage){2,1,3})==-1);
    CHECK(summary.completions==1 && summary.input_measured==1 && summary.output_measured==1 &&
        summary.input_tokens==SIZE_MAX-1 && summary.output_tokens==8);
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){1,7,3}));
    CHECK(!libai_usage_summary_complete(&summary,&complete));
    CHECK(complete.known==3 && complete.input==SIZE_MAX && complete.output==15);
    CHECK(libai_usage_total(complete,&total)==-1 && !total);
    summary=(libai_usage_summary){1,1,1,5,SIZE_MAX};
    CHECK(libai_usage_summary_add(&summary,(libai_token_usage){4,1,3})==-1);
    CHECK(summary.completions==1 && summary.input_tokens==5 && summary.output_tokens==SIZE_MAX);
    summary=(libai_usage_summary){SIZE_MAX,SIZE_MAX,0,0,0};
    CHECK(libai_usage_summary_add(&summary,(libai_token_usage){0})==-1);
    CHECK(summary.completions==SIZE_MAX);
    /* Caller-restored state must satisfy the same invariant for every
     * operation. Unknown fields never contribute tokens. */
    const libai_usage_summary invalid[]={
        {1,0,1,7,5}, {1,1,0,5,7}, {0,0,0,1,0}, {0,0,0,0,1},
        {1,2,1,0,0}, {1,1,2,0,0}
    };
    for (size_t i=0;i<sizeof invalid/sizeof invalid[0];++i) {
        const libai_usage_summary original=invalid[i];
        summary=original;
        CHECK(!libai_usage_summary_valid(&summary));
        CHECK(libai_usage_summary_add(&summary,(libai_token_usage){2,3,3})==-1);
        CHECK(summary.completions==original.completions &&
            summary.input_measured==original.input_measured &&
            summary.output_measured==original.output_measured &&
            summary.input_tokens==original.input_tokens &&
            summary.output_tokens==original.output_tokens);
        complete=(libai_token_usage){99,99,3};
        CHECK(libai_usage_summary_complete(&summary,&complete)==-1);
        CHECK(!complete.known && !complete.input && !complete.output);
        libai_usage_summary valid={1,1,1,0,0};
        CHECK(libai_usage_summary_merge(&valid,&summary)==-1);
        CHECK(valid.completions==1 && valid.input_measured==1 &&
            valid.output_measured==1 && !valid.input_tokens && !valid.output_tokens);
        CHECK(libai_usage_summary_merge(&summary,&valid)==-1);
        CHECK(summary.completions==original.completions &&
            summary.input_measured==original.input_measured &&
            summary.output_measured==original.output_measured &&
            summary.input_tokens==original.input_tokens &&
            summary.output_tokens==original.output_tokens);
    }
    summary=(libai_usage_summary){2,0,1,0,0};
    CHECK(libai_usage_summary_valid(&summary));
    CHECK(!libai_usage_summary_add(&summary,(libai_token_usage){2,3,3}));
    CHECK(summary.input_measured==1 && summary.input_tokens==2 &&
        summary.output_measured==2 && summary.output_tokens==3);
    CHECK(!libai_usage_summary_complete(&summary,&complete) && !complete.known);
    CHECK(!libai_usage_summary_valid(NULL));
    complete=(libai_token_usage){1,2,3};
    CHECK(libai_usage_summary_complete(NULL,&complete)==-1 && !complete.known &&
        !complete.input && !complete.output);
    return 0;
}
