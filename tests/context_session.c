/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_context_session s=libai_context_session_begin(393216,32768);
    libai_context_report r;
    libai_context_append_plan p;
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_REQUESTED && !r.utilization_known);
    CHECK(!libai_context_session_plan(&s,4096,100,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_UNKNOWN);
    CHECK(!libai_context_session_observe_runtime(&s,32768));
    CHECK(!libai_context_session_observe_usage(&s,
        (libai_token_usage){14336,512,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.utilization_known && r.used_percent==50);
    CHECK(!libai_context_session_plan(&s,4096,16000,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_RECLAIM && p.reclaim_tokens==1664);
    /* Repeated observation is not a new conversation. */
    CHECK(!libai_context_session_observe_runtime(&s,32768));
    CHECK(s.usage.input==14336 && s.usage.output==512 && s.usage.known==3u);
    /* A newly requested preference is not an observed runtime change. */
    CHECK(!libai_context_session_request_runtime(&s,16384));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_DIFFERENT &&
        r.effective_capacity==32768 && r.utilization_known && r.used_percent==50);
    /* Once the new runtime is observed, old usage is no longer applicable. */
    CHECK(!libai_context_session_observe_runtime(&s,16384));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.effective_capacity==16384 &&
        r.input_budget==12288 && !r.utilization_known && !s.usage.known);
    CHECK(!libai_context_session_plan(&s,4096,100,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_UNKNOWN);
    CHECK(!libai_context_session_observe_usage(&s,(libai_token_usage){4096,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.utilization_known && r.used_percent==33 && r.input_remaining==8192);
    /* Latest measurements replace prior ones; a measured zero is known. */
    CHECK(!libai_context_session_observe_usage(&s,(libai_token_usage){99,7,LIBAI_USAGE_OUTPUT}));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(!r.utilization_known && !s.usage.input && s.usage.output==7);
    CHECK(!libai_context_session_observe_usage(&s,(libai_token_usage){0,99,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.utilization_known && !r.used_percent && r.input_remaining==12288 && !s.usage.output);
    CHECK(!libai_context_session_observe_runtime(&s,0));
    CHECK(!libai_context_session_report(&s,4096,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_REQUESTED && !r.effective_capacity && !s.usage.known);
    /* Switching to a new model/conversation must not inherit observations. */
    s=libai_context_session_begin(8192,0);
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_UNKNOWN && !r.effective_capacity && !r.utilization_known);
    CHECK(!libai_context_session_observe_runtime(&s,8192));
    CHECK(!libai_context_session_observe_usage(&s,(libai_token_usage){1024,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_REPORTED && r.used_percent==12 && r.input_remaining==7168);
    /* Editing local history invalidates measured usage without erasing a
     * known runtime or losing the caller's requested configuration. */
    CHECK(!libai_context_session_request_runtime(&s,4096));
    CHECK(!libai_context_session_invalidate_usage(&s));
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_DIFFERENT && r.effective_capacity==8192 &&
        !r.utilization_known && !s.usage.known);
    CHECK(!libai_context_session_plan(&s,0,100,&p));
    CHECK(p.status==LIBAI_CONTEXT_APPEND_UNKNOWN && p.input_budget==8192);
    /* A completion may include usage without a new runtime measurement. */
    CHECK(!libai_context_session_observe_completion(&s,0,
        (libai_token_usage){2048,17,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_DIFFERENT && r.effective_capacity==8192 &&
        r.utilization_known && r.used_percent==25 && s.usage.output==17);
    /* If both runtime and usage arrive together, the new measurement must
     * survive invalidation of the older window's measurement. */
    CHECK(!libai_context_session_observe_completion(&s,4096,
        (libai_token_usage){1024,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.effective_capacity==4096 &&
        r.utilization_known && r.used_percent==25 && r.input_remaining==3072);
    CHECK(!libai_context_session_observe_completion(&s,0,
        (libai_token_usage){0,0,LIBAI_USAGE_INPUT}));
    CHECK(!libai_context_session_report(&s,0,&r));
    CHECK(r.runtime_status==LIBAI_RUNTIME_MATCHED && r.utilization_known &&
        !r.used_percent && r.input_remaining==4096);
    /* A completion without runtime metadata can still contain measured
     * usage. A later explicit unavailable observation is different from
     * a completion that simply omits its runtime value. */
    s=libai_context_session_begin(393216,32768);
    CHECK(!libai_context_session_observe_completion(&s,0,
        (libai_token_usage){14336,512,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    CHECK(!s.metadata.reported_runtime_limit && s.usage.known==3u);
    CHECK(!libai_context_session_observe_runtime(&s,0));
    CHECK(!s.metadata.reported_runtime_limit && !s.usage.known &&
        !s.usage.input && !s.usage.output);
    CHECK(s.metadata.model_limit==393216 && s.metadata.requested_runtime_limit==32768);
    /* Future completions without metadata still retain their new usage. */
    CHECK(!libai_context_session_observe_completion(&s,0,
        (libai_token_usage){2,1,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}));
    CHECK(s.usage.input==2 && s.usage.output==1 && s.usage.known==3u);
    CHECK(!libai_context_session_observe_runtime(&s,0) && !s.usage.known);
    CHECK(libai_context_session_invalidate_usage(NULL)==-1);
    CHECK(libai_context_session_observe_completion(NULL,0,(libai_token_usage){0})==-1);
    CHECK(libai_context_session_request_runtime(NULL,1)==-1);
    CHECK(libai_context_session_observe_runtime(NULL,1)==-1);
    CHECK(libai_context_session_observe_usage(NULL,(libai_token_usage){0})==-1);
    CHECK(libai_context_session_report(NULL,0,&r)==-1);
    CHECK(libai_context_session_plan(NULL,0,0,&p)==-1);
    return 0;
}
