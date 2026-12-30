/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_POLICY_H
#define LIBAI_CONTEXT_POLICY_H
#include "model_context.h"
#include "token_usage.h"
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
#define LIBAI_HAVE_CONTEXT_REPORT 1
typedef struct {
    libai_runtime_status runtime_status;
    libai_context_pressure pressure;
    size_t effective_capacity;
    size_t input_budget;
    size_t input_remaining;
    unsigned used_percent;
    int utilization_known;
} libai_context_report;
/* Snapshot for a context indicator. Input usage must describe the same
 * active context; an absent input measurement is not a measured zero.
 * No capacity is inferred from requested settings or the model maximum.
 * For a full/over-budget input, remaining is zero and percentage is 100.
 * When utilization_known is false, remaining and used_percent are unknown. */
static inline int libai_context_make_report(libai_context_metadata metadata,
    libai_token_usage usage,size_t reserve,libai_context_report *out)
{
    if (!out) return -1;
    *out=(libai_context_report){0};
    if (!libai_token_usage_valid(usage)) return -1;
    out->runtime_status=libai_context_runtime_status(metadata);
    libai_model_context context=libai_context_reported_model(metadata);
    out->effective_capacity=libai_model_context_effective(context);
    if (!out->effective_capacity) return 0;
    if (reserve>=out->effective_capacity) {
        out->pressure=LIBAI_CONTEXT_FULL;
        return 0;
    }
    out->input_budget=out->effective_capacity-reserve;
    if (!(usage.known & LIBAI_USAGE_INPUT)) return 0;
    if (libai_context_used_percent(context,usage.input,reserve,&out->used_percent))
        return -1;
    out->pressure=libai_model_context_pressure(context,usage.input,reserve);
    out->input_remaining=usage.input<out->input_budget?
        out->input_budget-usage.input:0;
    out->utilization_known=1;
    return 0;
}
#define LIBAI_HAVE_CONTEXT_APPEND_PLAN 1
typedef enum {
    LIBAI_CONTEXT_APPEND_UNKNOWN,
    LIBAI_CONTEXT_APPEND_FITS,
    LIBAI_CONTEXT_APPEND_RECLAIM,
    LIBAI_CONTEXT_APPEND_TOO_LARGE,
    LIBAI_CONTEXT_APPEND_NO_BUDGET
} libai_context_append_status;
typedef struct {
    libai_context_append_status status;
    size_t input_budget;
    size_t reclaim_tokens;
    size_t remaining_after;
} libai_context_append_plan;
/* Assess prospective input without changing accounting or reclaiming history.
 * A known runtime window and measured input are needed to say that input
 * fits or needs reclamation. An incoming turn exceeding the entire input
 * budget can be refused even before measuring current input. Remaining is
 * meaningful for FITS; reclaim_tokens is meaningful for RECLAIM. */
static inline int libai_context_plan_append(libai_context_metadata metadata,
    libai_token_usage usage,size_t reserve,size_t incoming,
    libai_context_append_plan *out)
{
    if (!out) return -1;
    *out=(libai_context_append_plan){0};
    if (!libai_token_usage_valid(usage)) return -1;
    size_t capacity=libai_model_context_effective(libai_context_reported_model(metadata));
    if (!capacity) return 0;
    if (reserve>=capacity) {
        out->status=LIBAI_CONTEXT_APPEND_NO_BUDGET;
        return 0;
    }
    out->input_budget=capacity-reserve;
    if (incoming>out->input_budget) {
        out->status=LIBAI_CONTEXT_APPEND_TOO_LARGE;
        return 0;
    }
    if (!(usage.known & LIBAI_USAGE_INPUT)) return 0;
    size_t allowed=out->input_budget-incoming;
    if (usage.input>allowed) {
        out->status=LIBAI_CONTEXT_APPEND_RECLAIM;
        out->reclaim_tokens=usage.input-allowed;
    } else {
        out->status=LIBAI_CONTEXT_APPEND_FITS;
        out->remaining_after=allowed-usage.input;
    }
    return 0;
}
#endif
