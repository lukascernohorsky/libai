/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TOKEN_USAGE_H
#define LIBAI_TOKEN_USAGE_H
#include <stddef.h>
#include <stdint.h>
enum { LIBAI_USAGE_INPUT=1u, LIBAI_USAGE_OUTPUT=2u };
typedef struct { size_t input, output; unsigned known; } libai_token_usage;
/* Unknown counts are distinct from measured zero. */
static inline int libai_usage_total(libai_token_usage u,size_t *total)
{
    if (!total) return -1;
    *total=0;
    if ((u.known & 3u)!=3u || u.output>SIZE_MAX-u.input) return -1;
    *total=u.input+u.output;
    return 0;
}
#endif
