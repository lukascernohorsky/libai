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
#define LIBAI_HAVE_CONTEXT_USED_PERCENT 1
/* Floor percentage of the effective input budget used, clamped to 100.
 * Output reserve is excluded. Unknown capacity or no input budget returns -1.
 * Percent thresholds avoid multiplying large token counts by 100. */
static inline int libai_context_used_percent(libai_model_context c,
    size_t used,size_t reserve,unsigned *out)
{
    size_t cap=libai_model_context_effective(c);
    if (!out) return -1;
    *out=0;
    if (!cap || reserve>=cap) return -1;
    if (used>=cap-reserve) {
        *out=100;
        return 0;
    }
    unsigned low=0,high=100;
    while (high-low>1) {
        unsigned mid=low+(high-low)/2;
        if (libai_context_warn(c,used,reserve,mid)==1) low=mid;
        else high=mid;
    }
    *out=low;
    return 0;
}
#endif
