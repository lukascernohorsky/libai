/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TOKEN_USAGE_H
#define LIBAI_TOKEN_USAGE_H
#include <stddef.h>
#include <stdint.h>
enum { LIBAI_USAGE_INPUT=1u, LIBAI_USAGE_OUTPUT=2u };
typedef struct { size_t input, output; unsigned known; } libai_token_usage;
/* Only the two documented measurement bits are valid. Unknown values
 * themselves are ignored; a measured zero is still a measurement. */
static inline int libai_token_usage_valid(libai_token_usage usage)
{
    return !(usage.known & ~(LIBAI_USAGE_INPUT | LIBAI_USAGE_OUTPUT));
}
/* Unknown counts are distinct from measured zero. */
static inline int libai_usage_total(libai_token_usage u,size_t *total)
{
    if (!total) return -1;
    *total=0;
    if (u.known!=(LIBAI_USAGE_INPUT | LIBAI_USAGE_OUTPUT) || u.output>SIZE_MAX-u.input) return -1;
    *total=u.input+u.output;
    return 0;
}

#define LIBAI_HAVE_COMPLETION_CACHE_DETAILS 1
/* Total input/output are unchanged provider-reported usage. Cached input
 * is a subset of input, not additional tokens. An absent cache measurement
 * is different from an explicitly reported zero. */
typedef struct {
    libai_token_usage usage;
    size_t cached_input;
    unsigned cached_input_known;
} libai_completion_details;
/* Return -1/zero when either measurement is unknown or inconsistent.
 * Do not substitute a heuristic for actual uncached prompt work. */
static inline int libai_completion_uncached_input(const libai_completion_details *details,size_t *out)
{
    if(!out) return -1;
    *out=0;
    if(!details || !libai_token_usage_valid(details->usage) || details->cached_input_known!=1u ||
        !(details->usage.known & LIBAI_USAGE_INPUT) || details->cached_input>details->usage.input) return -1;
    *out=details->usage.input-details->cached_input;
    return 0;
}

#define LIBAI_HAVE_USAGE_SUMMARY 1
/* Caller-owned aggregate of successful completions, initially all zero.
 * The token sums cover only measured fields; missing counts are not zeros.
 * The measured-completion counts describe coverage independently per field.
 * This is cumulative accounting, not an estimate of active context size. */
typedef struct {
    size_t completions;
    size_t input_measured,output_measured;
    size_t input_tokens,output_tokens;
} libai_usage_summary;

/* Restored or caller-provided periods obey the same invariant as
 * periods built by add(): tokens require at least one measurement. */
static inline int libai_usage_summary_valid(const libai_usage_summary *summary)
{
    return summary && summary->input_measured<=summary->completions &&
        summary->output_measured<=summary->completions &&
        (summary->input_measured || !summary->input_tokens) &&
        (summary->output_measured || !summary->output_tokens);
}

/* Call exactly once per successful completion. A measured zero increases
 * coverage; an unknown field adds neither coverage nor tokens. An addition
 * that cannot be represented leaves the entire summary unchanged. */
static inline int libai_usage_summary_add(libai_usage_summary *summary,
    libai_token_usage usage)
{
    if (!libai_usage_summary_valid(summary) || !libai_token_usage_valid(usage) || summary->completions==SIZE_MAX) return -1;
    if ((usage.known & LIBAI_USAGE_INPUT) &&
        usage.input>SIZE_MAX-summary->input_tokens) return -1;
    if ((usage.known & LIBAI_USAGE_OUTPUT) &&
        usage.output>SIZE_MAX-summary->output_tokens) return -1;
    ++summary->completions;
    if (usage.known & LIBAI_USAGE_INPUT) {
        ++summary->input_measured;
        summary->input_tokens+=usage.input;
    }
    if (usage.known & LIBAI_USAGE_OUTPUT) {
        ++summary->output_measured;
        summary->output_tokens+=usage.output;
    }
    return 0;
}

/* Publish complete cumulative totals only for fields known on every
 * recorded completion. No completions means no measurement. For partially
 * measured totals the caller may display the measured sum and coverage
 * directly from the summary, labelling the sum accordingly. */
static inline int libai_usage_summary_complete(const libai_usage_summary *summary,
    libai_token_usage *out)
{
    if (!out) return -1;
    *out=(libai_token_usage){0};
    if (!libai_usage_summary_valid(summary)) return -1;
    if (!summary->completions) return 0;
    if (summary->input_measured==summary->completions) {
        out->known|=LIBAI_USAGE_INPUT;
        out->input=summary->input_tokens;
    }
    if (summary->output_measured==summary->completions) {
        out->known|=LIBAI_USAGE_OUTPUT;
        out->output=summary->output_tokens;
    }
    return 0;
}

#define LIBAI_HAVE_USAGE_SUMMARY_MERGE 1
/* Combine summaries of independent, non-overlapping accounting periods.
 * The caller is responsible for avoiding duplicate completions; summaries
 * do not track completion identities. Source remains unchanged, and an
 * empty period is the identity. Partial measurements retain their original
 * coverage. Return -1 without modifying either summary for inconsistent
 * counts, self-merge or an unrepresentable result. */
static inline int libai_usage_summary_merge(libai_usage_summary *destination,
    const libai_usage_summary *source)
{
    if (!libai_usage_summary_valid(destination) || !libai_usage_summary_valid(source) ||
        destination==source ||
        source->completions>SIZE_MAX-destination->completions ||
        source->input_tokens>SIZE_MAX-destination->input_tokens ||
        source->output_tokens>SIZE_MAX-destination->output_tokens)
        return -1;
    destination->completions+=source->completions;
    destination->input_measured+=source->input_measured;
    destination->output_measured+=source->output_measured;
    destination->input_tokens+=source->input_tokens;
    destination->output_tokens+=source->output_tokens;
    return 0;
}

#define LIBAI_HAVE_CACHE_SUMMARY 1
/* Caller-owned aggregate, initially all zero. Partial cache measurements
 * and paired (known input and cache on the SAME completion) measurements
 * have independent coverage. Never subtract independently measured totals. */
typedef struct {
    libai_usage_summary usage;
    size_t cached_measured,cached_tokens;
    size_t paired_measured,paired_input_tokens,paired_cached_tokens;
} libai_cache_summary;

static inline int libai_cache_summary_valid(const libai_cache_summary *s)
{
    if (!s || !libai_usage_summary_valid(&s->usage)) return 0;
    return s->cached_measured<=s->usage.completions &&
        s->paired_measured<=s->cached_measured &&
        s->paired_measured<=s->usage.input_measured &&
        s->usage.input_measured-s->paired_measured<=s->usage.completions-s->cached_measured &&
        (s->cached_measured || !s->cached_tokens) &&
        (s->paired_measured || (!s->paired_input_tokens && !s->paired_cached_tokens)) &&
        s->paired_input_tokens<=s->usage.input_tokens &&
        s->paired_cached_tokens<=s->cached_tokens &&
        s->paired_cached_tokens<=s->paired_input_tokens &&
        (s->paired_measured!=s->cached_measured || s->paired_cached_tokens==s->cached_tokens) &&
        (s->paired_measured!=s->usage.input_measured || s->paired_input_tokens==s->usage.input_tokens);
}

/* Record exactly once per successful completion. Invalid values or
 * arithmetic overflow leave the prior summary unchanged. */
static inline int libai_cache_summary_add(libai_cache_summary *s,
    const libai_completion_details *details)
{
    if (!libai_cache_summary_valid(s) || !details || details->cached_input_known>1u)
        return -1;
    libai_cache_summary next=*s;
    if (libai_usage_summary_add(&next.usage,details->usage)) return -1;
    if (details->cached_input_known) {
        if (details->cached_input>SIZE_MAX-next.cached_tokens) return -1;
        ++next.cached_measured;
        next.cached_tokens+=details->cached_input;
        if (details->usage.known & LIBAI_USAGE_INPUT) {
            if (details->cached_input>details->usage.input ||
                details->usage.input>SIZE_MAX-next.paired_input_tokens ||
                details->cached_input>SIZE_MAX-next.paired_cached_tokens) return -1;
            ++next.paired_measured;
            next.paired_input_tokens+=details->usage.input;
            next.paired_cached_tokens+=details->cached_input;
        }
    }
    *s=next;
    return 0;
}

/* Source and destination represent independent non-overlapping periods.
 * Self-merge is invalid; source and failed destination remain unchanged. */
static inline int libai_cache_summary_merge(libai_cache_summary *s,
    const libai_cache_summary *other)
{
    if (!libai_cache_summary_valid(s) || !libai_cache_summary_valid(other) ||
        s==other || other->cached_tokens>SIZE_MAX-s->cached_tokens ||
        other->paired_input_tokens>SIZE_MAX-s->paired_input_tokens ||
        other->paired_cached_tokens>SIZE_MAX-s->paired_cached_tokens) return -1;
    libai_cache_summary next=*s;
    if (libai_usage_summary_merge(&next.usage,&other->usage)) return -1;
    next.cached_measured+=other->cached_measured;
    next.cached_tokens+=other->cached_tokens;
    next.paired_measured+=other->paired_measured;
    next.paired_input_tokens+=other->paired_input_tokens;
    next.paired_cached_tokens+=other->paired_cached_tokens;
    *s=next;
    return 0;
}

/* Complete totals are published only for fields known for every
 * completion. An empty period has no measurement. For a partially
 * observed period, report paired coverage and paired sums separately. */
static inline int libai_cache_summary_complete(const libai_cache_summary *s,
    libai_completion_details *out)
{
    if (!out) return -1;
    *out=(libai_completion_details){0};
    if (!libai_cache_summary_valid(s) || libai_usage_summary_complete(&s->usage,&out->usage))
        return -1;
    if (s->usage.completions && s->cached_measured==s->usage.completions) {
        out->cached_input=s->cached_tokens;
        out->cached_input_known=1u;
    }
    return 0;
}
#define LIBAI_HAVE_CACHE_REPORT 1
/* Display-ready accounting for paired observations. The exact cache
 * fraction is cached_tokens/input_tokens; it is undefined for zero
 * cumulative input, even when that zero was measured. Coverage counts
 * describe observations, not a statistical estimate for missing data. */
typedef struct {
    size_t completions,measured;
    size_t input_tokens,cached_tokens,uncached_tokens;
    unsigned measured_known,complete,ratio_known;
} libai_cache_report;

static inline int libai_cache_summary_report(const libai_cache_summary *s,
    libai_cache_report *out)
{
    if (!out) return -1;
    *out=(libai_cache_report){0};
    if (!libai_cache_summary_valid(s)) return -1;
    out->completions=s->usage.completions;
    out->measured=s->paired_measured;
    if (!s->paired_measured) return 0;
    out->measured_known=1u;
    out->complete=s->paired_measured==s->usage.completions;
    out->input_tokens=s->paired_input_tokens;
    out->cached_tokens=s->paired_cached_tokens;
    out->uncached_tokens=s->paired_input_tokens-s->paired_cached_tokens;
    out->ratio_known=s->paired_input_tokens!=0;
    return 0;
}
#endif
