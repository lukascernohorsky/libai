/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TEXT_METRICS_H
#define LIBAI_TEXT_METRICS_H
#include "provider.h"
#include "token_usage.h"
#include <stdint.h>

#define LIBAI_HAVE_TEXT_METRICS 1

/* Exact byte and LF counts; CRLF has one LF, lone CR has none.
 * Lines count LF-terminated lines plus a final nonempty unterminated
 * line. Neither Unicode graphemes, display rows nor tokens are inferred.
 * Zeroed state is ready for one synchronous chat or stream. */
typedef struct {
    size_t bytes,line_breaks;
    unsigned ends_with_lf,done,rejected;
} libai_text_meter;

typedef struct {
    size_t bytes,line_breaks,lines;
    unsigned ends_with_lf;
} libai_text_metrics;

/* Validate restored/caller-provided state using the same byte and LF
 * invariants as a measured result, before every event and finish. */
static inline int libai_text_meter_valid(const libai_text_meter *meter)
{
    return meter && meter->ends_with_lf<=1u && meter->done<=1u &&
        meter->rejected<=1u && meter->line_breaks<=meter->bytes &&
        (!meter->ends_with_lf || meter->line_breaks) &&
        (meter->ends_with_lf || !meter->bytes || meter->line_breaks<meter->bytes);
}

static inline int libai_text_meter_reset(libai_text_meter *meter)
{
    if (!meter) return -1;
    *meter=(libai_text_meter){0};
    return 0;
}

static inline int libai_text_meter_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_meter *meter=arg;
    if (!meter) return -1;
    if (!libai_text_meter_valid(meter) || meter->rejected || meter->done) {
        meter->rejected=1;
        return -1;
    }
    if (event==IDE_PROVIDER_DONE && !text.len) {
        meter->done=1;
        return 0;
    }
    if (event!=IDE_PROVIDER_CONTENT || (!text.data && text.len) ||
        text.len>SIZE_MAX-meter->bytes) {
        meter->rejected=1;
        return -1;
    }
    size_t breaks=0;
    for (size_t i=0;i<text.len;++i) if (text.data[i]=='\n') ++breaks;
    meter->bytes+=text.len;
    meter->line_breaks+=breaks;
    if (text.len) meter->ends_with_lf=text.data[text.len-1]=='\n';
    return 0;
}

/* Return only complete measurements from a successful provider operation.
 * A known empty response has zero metrics. No text is retained. */
static inline int libai_text_meter_finish(const libai_text_meter *meter,
    ide_provider_result result,libai_text_metrics *out)
{
    if (!out) return -1;
    *out=(libai_text_metrics){0};
    if (!libai_text_meter_valid(meter) || result!=IDE_PROVIDER_OK ||
        !meter->done || meter->rejected)
        return -1;
    out->bytes=meter->bytes;
    out->line_breaks=meter->line_breaks;
    out->lines=meter->line_breaks+(meter->bytes && !meter->ends_with_lf);
    out->ends_with_lf=meter->ends_with_lf;
    return 0;
}

#define LIBAI_HAVE_TEXT_SUMMARY 1

/* Exact metrics for a period of completed responses, not a concatenated
 * transcript. Each nonempty unterminated response contributes its own final
 * logical line. Empty completions remain distinguishable from no data. */
typedef struct {
    size_t completions,empty_completions,lf_terminated;
    size_t bytes,line_breaks,lines;
} libai_text_summary;

static inline int libai_text_metrics_valid(const libai_text_metrics *m)
{
    if (!m || m->ends_with_lf>1u || m->line_breaks>m->bytes)
        return 0;
    if (!m->bytes)
        return !m->line_breaks && !m->lines && !m->ends_with_lf;
    if (m->ends_with_lf)
        return m->line_breaks && m->lines==m->line_breaks;
    return m->line_breaks<m->bytes && m->lines==m->line_breaks+1;
}

static inline int libai_text_summary_valid(const libai_text_summary *s)
{
    if (!s || s->empty_completions>s->completions)
        return 0;
    const size_t nonempty=s->completions-s->empty_completions;
    if (s->lf_terminated>nonempty || s->bytes<nonempty ||
        s->line_breaks<s->lf_terminated || s->line_breaks>s->bytes ||
        s->lines>s->bytes)
        return 0;
    if (!nonempty)
        return !s->bytes && !s->line_breaks && !s->lines;
    const size_t unterminated=nonempty-s->lf_terminated;
    return s->lines>=s->line_breaks &&
        s->lines-s->line_breaks==unterminated;
}

/* Combine disjoint periods. A zero-initialized period is the identity.
 * Refusal leaves the destination unchanged, including on overflow. */
static inline int libai_text_summary_merge(libai_text_summary *s,
    const libai_text_summary *other)
{
    if (!libai_text_summary_valid(s) || !libai_text_summary_valid(other) ||
        s==other ||
        other->completions>SIZE_MAX-s->completions ||
        other->empty_completions>SIZE_MAX-s->empty_completions ||
        other->lf_terminated>SIZE_MAX-s->lf_terminated ||
        other->bytes>SIZE_MAX-s->bytes ||
        other->line_breaks>SIZE_MAX-s->line_breaks ||
        other->lines>SIZE_MAX-s->lines)
        return -1;
    const libai_text_summary next={
        s->completions+other->completions,
        s->empty_completions+other->empty_completions,
        s->lf_terminated+other->lf_terminated,
        s->bytes+other->bytes,
        s->line_breaks+other->line_breaks,
        s->lines+other->lines
    };
    if (!libai_text_summary_valid(&next)) return -1;
    *s=next;
    return 0;
}

/* Pass the actual status from libai_text_meter_finish() or
 * libai_text_output_finish(), and add each completed response once.
 * A failed finish is never mistaken for a measured empty response. */
static inline int libai_text_summary_add(libai_text_summary *s,
    int finish_status,const libai_text_metrics *m)
{
    if (finish_status || !libai_text_metrics_valid(m)) return -1;
    const libai_text_summary one={
        1, m->bytes==0, m->ends_with_lf, m->bytes,
        m->line_breaks,m->lines
    };
    return libai_text_summary_merge(s,&one);
}

#define LIBAI_HAVE_RESPONSE_SUMMARY 1
/* A single accounting period for completed responses, including text
 * metrics and provider-reported token/cache measurements. Both halves
 * count the same completed operations. Initialize to all zero. */
typedef struct {
    libai_text_summary text;
    libai_cache_summary cache;
} libai_response_summary;

static inline int libai_response_summary_valid(const libai_response_summary *s)
{
    return s && libai_text_summary_valid(&s->text) &&
        libai_cache_summary_valid(&s->cache) &&
        s->text.completions==s->cache.usage.completions;
}

/* Add a completed response exactly once. Pass the real finish status
 * and its text metrics, plus provider-reported completion details;
 * use zero-initialized details when usage is unavailable. Neither
 * half changes on failure, inconsistent data, or overflow. */
static inline int libai_response_summary_add(libai_response_summary *s,
    int finish_status,const libai_text_metrics *m,
    const libai_completion_details *details)
{
    if (!libai_response_summary_valid(s) || !details ||
        !libai_token_usage_valid(details->usage))
        return -1;
    libai_response_summary next=*s;
    if (libai_text_summary_add(&next.text,finish_status,m) ||
        libai_cache_summary_add(&next.cache,details) ||
        !libai_response_summary_valid(&next))
        return -1;
    *s=next;
    return 0;
}

/* Combine disjoint periods; no completion identities are inferred.
 * Self-merge is invalid. All-or-nothing on either accounting side. */
static inline int libai_response_summary_merge(libai_response_summary *s,
    const libai_response_summary *other)
{
    if (!libai_response_summary_valid(s) ||
        !libai_response_summary_valid(other) || s==other)
        return -1;
    libai_response_summary next=*s;
    if (libai_text_summary_merge(&next.text,&other->text) ||
        libai_cache_summary_merge(&next.cache,&other->cache) ||
        !libai_response_summary_valid(&next))
        return -1;
    *s=next;
    return 0;
}
#endif
