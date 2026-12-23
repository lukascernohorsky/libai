/* SPDX-License-Identifier: Apache-2.0 */
#include "context_budget.h"
#include <stdint.h>
int main(void)
{
    size_t n = 0;
    if (libai_context_remaining((libai_context_budget){32768, 16000, 4096}, &n) || n != 12672) return 1;
    if (libai_context_remaining((libai_context_budget){32768, 28672, 4096}, &n) || n) return 2;
    if (!libai_context_remaining((libai_context_budget){32768, 28673, 4096}, &n) || n) return 3;
    if (!libai_context_remaining((libai_context_budget){0, 0, 0}, &n)) return 4;
    if (!libai_context_remaining((libai_context_budget){1, 0, 2}, &n)) return 5;
    if (!libai_context_remaining((libai_context_budget){SIZE_MAX, SIZE_MAX, 1}, &n)) return 6;
    if (!libai_context_remaining((libai_context_budget){1, 0, 0}, NULL)) return 7;
    if (libai_context_needs_compaction((libai_context_budget){100,80,10},11)!=1) return 8;
    if (libai_context_needs_compaction((libai_context_budget){100,80,10},10)!=0) return 9;
    if (libai_context_needs_compaction((libai_context_budget){0,0,0},10)!=-1) return 10;
    if (libai_context_can_append((libai_context_budget){100,80,10},10)!=1) return 11;
    if (libai_context_can_append((libai_context_budget){100,80,10},11)!=0) return 12;
    if (libai_context_can_append((libai_context_budget){0,0,0},0)!=-1) return 13;
    return 0;
}
