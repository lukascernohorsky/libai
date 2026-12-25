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
    return 0;
}
