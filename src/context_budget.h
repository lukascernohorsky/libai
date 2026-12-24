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
/* Transactional update using provider-reported input token count. */
static inline int libai_context_set_used(libai_context_budget *b, size_t used)
{
    size_t remaining;
    if (!b) return -1;
    libai_context_budget next = *b;
    next.used = used;
    if (libai_context_remaining(next, &remaining)) return -1;
    *b = next;
    return 0;
}
/* Configure capacity and output reserve without discarding known usage. */
static inline int libai_context_configure(libai_context_budget *b,
    size_t capacity, size_t reserved)
{
    size_t remaining;
    if (!b) return -1;
    libai_context_budget next = {capacity, b->used, reserved};
    if (libai_context_remaining(next, &remaining)) return -1;
    *b = next;
    return 0;
}
/* Number of input tokens to reclaim before appending new input. */
static inline int libai_context_reclaim(libai_context_budget b,
    size_t incoming, size_t *out)
{
    size_t remaining;
    if (!out) return -1;
    *out = 0;
    if (libai_context_remaining(b, &remaining) ||
        incoming > b.capacity - b.reserved) return -1;
    if (incoming > remaining) *out = incoming - remaining;
    return 0;
}
/* Account for newly appended input without overflow or consuming reserve. */
static inline int libai_context_append(libai_context_budget *b, size_t tokens)
{
    if (!b || libai_context_can_append(*b,tokens)!=1) return -1;
    b->used += tokens;
    return 0;
}
/* Apply confirmed token reclamation; reject inconsistent provider counts. */
static inline int libai_context_release(libai_context_budget *b, size_t tokens)
{
    size_t remaining;
    if (!b || libai_context_remaining(*b,&remaining) || tokens>b->used) return -1;
    b->used -= tokens;
    return 0;
}
/* Atomically apply confirmed reclamation and new input accounting. */
static inline int libai_context_replace(libai_context_budget *b,
    size_t reclaimed, size_t incoming)
{
    if (!b) return -1;
    libai_context_budget next = *b;
    if (libai_context_release(&next,reclaimed) ||
        libai_context_append(&next,incoming)) return -1;
    *b = next;
    return 0;
}
/* Atomically apply a measured input count and changed runtime limits. */
static inline int libai_context_update(libai_context_budget *b,
    size_t capacity, size_t used, size_t reserved)
{
    size_t remaining;
    if (!b) return -1;
    libai_context_budget next = {capacity, used, reserved};
    if (libai_context_remaining(next, &remaining)) return -1;
    *b = next;
    return 0;
}
/* Maximum output budget after accounting for a prospective input addition.
 * The configured reserve is a minimum guaranteed headroom, not a hard cap. */
static inline int libai_context_output_budget(libai_context_budget b,
    size_t incoming, size_t *out)
{
    size_t remaining;
    if (!out) return -1;
    *out=0;
    if (libai_context_remaining(b,&remaining) || incoming>remaining) return -1;
    *out=b.capacity-b.used-incoming;
    return 0;
}
#endif
