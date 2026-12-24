/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_context_metadata m={393216,32768,0};
    libai_token_usage u={14336,0,LIBAI_USAGE_INPUT};
    libai_context_report r;
    CHECK(!libai_context_make_report(m,u,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_REQUESTED && r.pressure==LIBAI_CONTEXT_UNKNOWN &&
        !r.effective_capacity && !r.utilization_known);
    m.reported_runtime_limit=32768;
    CHECK(!libai_context_make_report(m,u,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.pressure==LIBAI_CONTEXT_AVAILABLE &&
        r.effective_capacity==32768 && r.input_budget==28672 && r.input_remaining==14336 &&
        r.utilization_known && r.used_percent==50);
    m.reported_runtime_limit=16384;
    CHECK(!libai_context_make_report(m,u,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_DIFFERENT && r.pressure==LIBAI_CONTEXT_FULL &&
        r.effective_capacity==16384 && r.input_budget==12288 && !r.input_remaining &&
        r.utilization_known && r.used_percent==100);
    m.requested_runtime_limit=0;
    CHECK(!libai_context_make_report(m,(libai_token_usage){0,7,LIBAI_USAGE_OUTPUT},4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_REPORTED && r.pressure==LIBAI_CONTEXT_UNKNOWN &&
        r.input_budget==12288 && !r.utilization_known && !r.used_percent && !r.input_remaining);
    CHECK(!libai_context_make_report(m,(libai_token_usage){0,7,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT},4096,&r));
    CHECK(r.pressure==LIBAI_CONTEXT_AVAILABLE && r.utilization_known &&
        !r.used_percent && r.input_remaining==12288);
    m.model_limit=8192;
    CHECK(!libai_context_make_report(m,u,8192,&r));
    CHECK(r.effective_capacity==8192 && r.pressure==LIBAI_CONTEXT_FULL && !r.input_budget &&
        !r.utilization_known);
    m.reported_runtime_limit=0;
    CHECK(!libai_context_make_report(m,u,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_UNKNOWN && !r.effective_capacity && !r.utilization_known);
    CHECK(libai_context_make_report(m,u,0,NULL)==-1);
    /* A large model maximum is not the active context, and for ordinary
     * known budgets the report agrees with direct arithmetic. */
    for (size_t cap=1;cap<=32;++cap)
        for (size_t reserve=0;reserve<cap;++reserve)
            for (size_t used=0;used<=cap+1;++used) {
                size_t budget=cap-reserve;
                m=(libai_context_metadata){cap*2,cap,cap};
                u=(libai_token_usage){used,0,LIBAI_USAGE_INPUT};
                CHECK(!libai_context_make_report(m,u,reserve,&r));
                CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.effective_capacity==cap &&
                    r.input_budget==budget && r.utilization_known);
                CHECK(r.pressure==(used>=budget?LIBAI_CONTEXT_FULL:LIBAI_CONTEXT_AVAILABLE));
                CHECK(r.used_percent==(used>=budget?100u:(unsigned)(used*100/budget)));
                CHECK(r.input_remaining==(used>=budget?0:budget-used));
            }
    return 0;
}
