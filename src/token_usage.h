/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TOKEN_USAGE_H
#define LIBAI_TOKEN_USAGE_H
#include <stddef.h>
#include <stdint.h>
enum { LIBAI_USAGE_INPUT=1u, LIBAI_USAGE_OUTPUT=2u };
typedef struct { size_t input, output; unsigned known; } libai_token_usage;
/* Unknown counts are distinct from measured zero. */
static inline int libai_usage_total(libai_token_usage u,size_t *total)
{
    if (!total) return -1;
    *total=0;
    if ((u.known & 3u)!=3u || u.output>SIZE_MAX-u.input) return -1;
    *total=u.input+u.output;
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

/* Call exactly once per successful completion. A measured zero increases
 * coverage; an unknown field adds neither coverage nor tokens. An addition
 * that cannot be represented leaves the entire summary unchanged. */
static inline int libai_usage_summary_add(libai_usage_summary *summary,
    libai_token_usage usage)
{
    if (!summary || summary->completions==SIZE_MAX ||
        summary->input_measured>summary->completions ||
        summary->output_measured>summary->completions) return -1;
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
    if (!summary || summary->input_measured>summary->completions ||
        summary->output_measured>summary->completions) return -1;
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
    if (!destination || !source || destination==source ||
        destination->input_measured>destination->completions ||
        destination->output_measured>destination->completions ||
        source->input_measured>source->completions ||
        source->output_measured>source->completions ||
        (!destination->input_measured && destination->input_tokens) ||
        (!destination->output_measured && destination->output_tokens) ||
        (!source->input_measured && source->input_tokens) ||
        (!source->output_measured && source->output_tokens) ||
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
#endif
