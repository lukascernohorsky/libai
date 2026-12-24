/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_POLICY_H
#define LIBAI_CONTEXT_POLICY_H
#include "model_context.h"
/* Threshold in percent of input budget. For a known nonzero input budget,
 * zero disables early warning; invalid capacity, reserve or percent returns -1. */
static inline int libai_context_warn(libai_model_context c,size_t used,size_t reserve,unsigned percent)
{
    size_t cap=libai_model_context_effective(c);
    if (!cap || reserve>=cap || percent>100) return -1;
    if (!percent) return 0;
    size_t budget=cap-reserve;
    size_t threshold=(budget/100)*percent+((budget%100)*percent+99)/100;
    return used>=threshold;
}
#endif
