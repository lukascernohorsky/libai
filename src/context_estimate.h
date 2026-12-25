/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_ESTIMATE_H
#define LIBAI_CONTEXT_ESTIMATE_H
#include <stddef.h>
#include "token_usage.h"
/* Heuristic only: not a tokenizer or a guaranteed upper bound. */
static inline size_t libai_estimate_tokens(size_t bytes)
{
    return bytes/4 + (bytes%4 != 0);
}
/* Scale by observed tokens/bytes; zero sample means unavailable.
 * Reject overflow rather than reporting a misleading estimate. */
static inline int libai_estimate_calibrated(size_t bytes,size_t sample_bytes,
    size_t sample_tokens,size_t *out)
{
    if (!out) return -1;
    *out=0;
    if (!sample_bytes || !sample_tokens || bytes>((size_t)-1)/sample_tokens) return -1;
    size_t product=bytes*sample_tokens;
    *out=product/sample_bytes+(product%sample_bytes!=0);
    return 0;
}

#define LIBAI_HAVE_CONTEXT_CALIBRATION 1
/* Caller-owned observations for one model and comparable prompt format.
 * The caller supplies text byte counts corresponding to measured input
 * tokens; zero initialize (or reset) when the model or format changes. */
typedef struct {
    size_t samples,text_bytes,input_tokens;
} libai_context_calibration;

/* Return 1 when a sample is incorporated, 0 when a measurement is
 * unavailable or the sample contains no text, and -1 for invalid input
 * or unrepresentable cumulative counts. Only measured input counts are
 * used; measured zero is an observation, while output tokens are ignored.
 * Skipped or rejected samples do not change the calibration. */
static inline int libai_context_calibration_observe(libai_context_calibration *cal,
    size_t text_bytes,libai_token_usage usage)
{
    if (!cal) return -1;
    if (!(usage.known & LIBAI_USAGE_INPUT) || !text_bytes) return 0;
    if (cal->samples==SIZE_MAX || text_bytes>SIZE_MAX-cal->text_bytes ||
        usage.input>SIZE_MAX-cal->input_tokens) return -1;
    ++cal->samples;
    cal->text_bytes+=text_bytes;
    cal->input_tokens+=usage.input;
    return 1;
}

/* Estimate using the ratio of summed measured tokens to summed bytes,
 * not an average of per-sample percentages. No positive calibration
 * gives -1, as does unrepresentable intermediate arithmetic; no estimate is
 * substituted. This is a heuristic, not a tokenizer, an upper bound or a
 * provider measurement. */
static inline int libai_context_calibration_estimate(
    const libai_context_calibration *cal,size_t text_bytes,size_t *out)
{
    if (!out) return -1;
    *out=0;
    if (!cal || !cal->samples) return -1;
    return libai_estimate_calibrated(text_bytes,cal->text_bytes,cal->input_tokens,out);
}
#endif
