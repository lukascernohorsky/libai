/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_BUDGET_H
#define LIBAI_CONTEXT_BUDGET_H
#include <stddef.h>

typedef struct {
    size_t capacity;
    size_t used;
    size_t reserved;
} libai_context_budget;

/* All quantities are tokens supplied by the caller, not byte estimates.
 * Zero capacity means unknown. Return -1 for unknown or invalid budgets. */
static inline int libai_context_remaining(libai_context_budget b, size_t *out)
{
    if (!out) return -1;
    *out = 0;
    if (!b.capacity || b.reserved > b.capacity ||
        b.used > b.capacity - b.reserved) return -1;
    *out = b.capacity - b.reserved - b.used;
    return 0;
}
/* Return 1 when remaining tokens are below the caller's threshold,
 * 0 otherwise, and -1 when the budget is unknown or invalid. */
static inline int libai_context_needs_compaction(libai_context_budget b,
    size_t threshold)
{
    size_t remaining;
    if (libai_context_remaining(b, &remaining)) return -1;
    return remaining < threshold;
}
/* Check whether additional input fits without consuming output reserve. */
static inline int libai_context_can_append(libai_context_budget b, size_t tokens)
{
    size_t remaining;
    if (libai_context_remaining(b, &remaining)) return -1;
    return tokens <= remaining;
}
#endif
