/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_context_metadata m={393216,32768,0};
    libai_token_usage u={14336,0,LIBAI_USAGE_INPUT};
    libai_context_append_plan p;
    CHECK(!libai_context_plan_append(m,u,4096,100,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_UNKNOWN && !p.input_budget);
    m.reported_runtime_limit=32768;
    CHECK(!libai_context_plan_append(m,u,4096,100,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_FITS && p.input_budget==28672 &&
        p.remaining_after==14236 && !p.reclaim_tokens);
    CHECK(!libai_context_plan_append(m,u,4096,14336,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_FITS && !p.remaining_after);
    CHECK(!libai_context_plan_append(m,u,4096,16000,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_RECLAIM && p.reclaim_tokens==1664);
    CHECK(!libai_context_plan_append(m,u,4096,30000,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_TOO_LARGE && !p.reclaim_tokens);
    CHECK(!libai_context_plan_append(m,(libai_token_usage){0,7,LIBAI_USAGE_OUTPUT},4096,1,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_UNKNOWN && p.input_budget==28672);
    CHECK(!libai_context_plan_append(m,(libai_token_usage){0,7,LIBAI_USAGE_OUTPUT},4096,30000,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_TOO_LARGE);
    CHECK(!libai_context_plan_append(m,(libai_token_usage){0,0,LIBAI_USAGE_INPUT},4096,28672,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_FITS && !p.remaining_after);
    CHECK(!libai_context_plan_append(m,u,32768,1,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_NO_BUDGET);
    m.reported_runtime_limit=8192;
    CHECK(!libai_context_plan_append(m,u,4096,0,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_RECLAIM && p.reclaim_tokens==10240);
    m.model_limit=4096;
    CHECK(!libai_context_plan_append(m,u,4096,1,&p) && p.status==LIBAI_CONTEXT_APPEND_NO_BUDGET);
    CHECK(libai_context_plan_append(m,u,0,0,NULL)==-1);
    /* Independent ordinary-budget arithmetic covers fits, reclaim and
     * impossible single turns, including an already full input window. */
    for (size_t cap=1;cap<=16;++cap)
        for (size_t reserve=0;reserve<cap;++reserve)
            for (size_t used=0;used<=cap+2;++used)
                for (size_t incoming=0;incoming<=cap+2;++incoming) {
                    size_t budget=cap-reserve;
                    m=(libai_context_metadata){cap*2,cap,cap};
                    u=(libai_token_usage){used,0,LIBAI_USAGE_INPUT};
                    CHECK(!libai_context_plan_append(m,u,reserve,incoming,&p));
                    CHECK(p.input_budget==budget);
                    if (incoming>budget)
                        CHECK(p.status==LIBAI_CONTEXT_APPEND_TOO_LARGE &&
                            !p.reclaim_tokens && !p.remaining_after);
                    else if (used+incoming>budget)
                        CHECK(p.status==LIBAI_CONTEXT_APPEND_RECLAIM &&
                            p.reclaim_tokens==used+incoming-budget && !p.remaining_after);
                    else
                        CHECK(p.status==LIBAI_CONTEXT_APPEND_FITS &&
                            p.remaining_after==budget-used-incoming && !p.reclaim_tokens);
                }
    return 0;
}
