/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_ESTIMATE_H
#define LIBAI_CONTEXT_ESTIMATE_H
#include <stddef.h>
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
#endif
