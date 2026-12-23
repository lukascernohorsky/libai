/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_ESTIMATE_H
#define LIBAI_CONTEXT_ESTIMATE_H
#include <stddef.h>
/* Heuristic only: not a tokenizer or a guaranteed upper bound. */
static inline size_t libai_estimate_tokens(size_t bytes)
{
    return bytes/4 + (bytes%4 != 0);
}
#endif
