/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_SESSION_H
#define LIBAI_CONTEXT_SESSION_H
#include "context_policy.h"

#define LIBAI_HAVE_CONTEXT_SESSION 1
typedef struct {
    libai_context_metadata metadata;
    libai_token_usage usage;
} libai_context_session;

/* Begin a new model or conversation with no inherited observation. */
static inline libai_context_session libai_context_session_begin(
    size_t model_limit,size_t requested_runtime_limit)
{
    return (libai_context_session){{model_limit,requested_runtime_limit,0},{0,0,0}};
}
/* Merely requesting a change does not replace the last observed runtime.
 * The caller should begin a new session when switching conversations. */
static inline int libai_context_session_request_runtime(libai_context_session *s,
    size_t requested_runtime_limit)
{
    if (!s) return -1;
    s->metadata.requested_runtime_limit=requested_runtime_limit;
    return 0;
}
/* A local history edit or compaction invalidates the last measurement,
 * but not the observed runtime window or the requested configuration. */
#define LIBAI_HAVE_CONTEXT_SESSION_COMPLETION 1
static inline int libai_context_session_invalidate_usage(libai_context_session *s)
{
    if (!s) return -1;
    s->usage=(libai_token_usage){0,0,0};
    return 0;
}
/* A changed or explicitly unknown runtime invalidates old usage, even
 * when the previous window was already unknown. Repeated observation of
 * the same positive active window preserves the input measurement. */
static inline int libai_context_session_observe_runtime(libai_context_session *s,
    size_t reported_runtime_limit)
{
    if (!s) return -1;
    if (!reported_runtime_limit ||
        s->metadata.reported_runtime_limit!=reported_runtime_limit) {
        s->metadata.reported_runtime_limit=reported_runtime_limit;
        libai_context_session_invalidate_usage(s);
    }
    return 0;
}
/* Replace the measurement for the active context, not a cumulative sum.
 * Unknown fields are cleared while measured zeros remain known. */
static inline int libai_context_session_observe_usage(libai_context_session *s,
    libai_token_usage usage)
{
    if (!s || !libai_token_usage_valid(usage)) return -1;
    if (!(usage.known & LIBAI_USAGE_INPUT)) usage.input=0;
    if (!(usage.known & LIBAI_USAGE_OUTPUT)) usage.output=0;
    s->usage=usage;
    return 0;
}
/* Record a successful completion's replacement usage together with an
 * optional runtime observation. Zero here means no new runtime information,
 * not a reset of the last observed window. A positive reported change first
 * invalidates older measurements, then records this completion's counts.
 * Use observe_runtime(s,0) separately to explicitly invalidate the window. */
static inline int libai_context_session_observe_completion(libai_context_session *s,
    size_t reported_runtime_limit,libai_token_usage usage)
{
    if (!s || !libai_token_usage_valid(usage)) return -1;
    libai_context_session next=*s;
    if (reported_runtime_limit &&
        libai_context_session_observe_runtime(&next,reported_runtime_limit)) return -1;
    if (libai_context_session_observe_usage(&next,usage)) return -1;
    *s=next;
    return 0;
}
static inline int libai_context_session_report(const libai_context_session *s,
    size_t reserve,libai_context_report *out)
{
    if (!s) {
        if (out) *out=(libai_context_report){0};
        return -1;
    }
    return libai_context_make_report(s->metadata,s->usage,reserve,out);
}
static inline int libai_context_session_plan(const libai_context_session *s,
    size_t reserve,size_t incoming,libai_context_append_plan *out)
{
    if (!s) {
        if (out) *out=(libai_context_append_plan){0};
        return -1;
    }
    return libai_context_plan_append(s->metadata,s->usage,reserve,incoming,out);
}
#endif
