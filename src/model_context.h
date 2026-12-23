/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_MODEL_CONTEXT_H
#define LIBAI_MODEL_CONTEXT_H
#include <stddef.h>
typedef struct {
    size_t model_limit; /* zero means unknown */
    size_t runtime_limit; /* zero means unknown */
} libai_model_context;
/* A model maximum alone does not establish the active runtime window. */
static inline size_t libai_model_context_effective(libai_model_context c)
{
    if (!c.runtime_limit) return 0;
    if (c.model_limit && c.model_limit < c.runtime_limit) return c.model_limit;
    return c.runtime_limit;
}
/* Return -1 for unknown capacity or impossible reservation. */
static inline int libai_model_context_headroom(libai_model_context c,
    size_t used, size_t reserve, size_t *out)
{
    if (!out) return -1;
    *out=0;
    size_t capacity=libai_model_context_effective(c);
    if (!capacity || reserve>capacity || used>capacity-reserve) return -1;
    *out=capacity-reserve-used;
    return 0;
}
typedef enum {
    LIBAI_CONTEXT_UNKNOWN, LIBAI_CONTEXT_AVAILABLE, LIBAI_CONTEXT_FULL
} libai_context_pressure;
static inline libai_context_pressure libai_model_context_pressure(
    libai_model_context c,size_t used,size_t reserve)
{
    size_t capacity=libai_model_context_effective(c);
    if (!capacity) return LIBAI_CONTEXT_UNKNOWN;
    if (reserve>=capacity || used>=capacity-reserve) return LIBAI_CONTEXT_FULL;
    return LIBAI_CONTEXT_AVAILABLE;
}
#endif
