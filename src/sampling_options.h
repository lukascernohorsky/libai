/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_SAMPLING_OPTIONS_H
#define LIBAI_SAMPLING_OPTIONS_H
#include <stddef.h>
#include <limits.h>
#define LIBAI_HAVE_SAMPLING_OPTIONS 1
#define LIBAI_SAMPLING_TEMPERATURE 1u
#define LIBAI_SAMPLING_TOP_P 2u
#define LIBAI_SAMPLING_TOP_K 4u
#define LIBAI_SAMPLING_SEED 8u
/* Optional portable common subset. Thousandths represent decimal numbers
 * without locale-dependent floating-point conversion. A set flag sends
 * the value (including zero where allowed); an unset flag ignores its
 * field and leaves the server default untouched. */
typedef struct {
    unsigned enabled;
    unsigned temperature_milli; /* 0..2000 (0.000 .. 2.000) */
    unsigned top_p_milli;       /* 0..1000 (0.000 .. 1.000) */
    size_t top_k;               /* 1..INT_MAX */
    size_t seed;                /* 0..INT_MAX; request, not a determinism guarantee */
} libai_sampling_options;
/* Nonzero if every enabled preference is within the common wire subset. */
static inline int libai_sampling_options_valid(libai_sampling_options opts)
{
    const unsigned all=LIBAI_SAMPLING_TEMPERATURE|LIBAI_SAMPLING_TOP_P|
        LIBAI_SAMPLING_TOP_K|LIBAI_SAMPLING_SEED;
    return !(opts.enabled & ~all) &&
        (!(opts.enabled & LIBAI_SAMPLING_TEMPERATURE) || opts.temperature_milli<=2000u) &&
        (!(opts.enabled & LIBAI_SAMPLING_TOP_P) || opts.top_p_milli<=1000u) &&
        (!(opts.enabled & LIBAI_SAMPLING_TOP_K) || (opts.top_k>0 && opts.top_k<=INT_MAX)) &&
        (!(opts.enabled & LIBAI_SAMPLING_SEED) || opts.seed<=INT_MAX);
}
#endif
