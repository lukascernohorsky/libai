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
#endif
