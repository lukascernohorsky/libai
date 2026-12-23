/* SPDX-License-Identifier: Apache-2.0 */
#include "context_budget.h"
#include <assert.h>
#include <stdint.h>
int main(void)
{
    libai_context_budget b={32768,26000,4096};
    size_t n=99;
    assert(libai_context_reclaim(b,2672,&n)==0 && n==0);
    assert(libai_context_reclaim(b,2673,&n)==0 && n==1);
    assert(libai_context_reclaim(b,28672,&n)==0 && n==26000);
    assert(libai_context_reclaim(b,28673,&n)==-1 && n==0);
    assert(libai_context_reclaim(b,SIZE_MAX,&n)==-1 && n==0);
    assert(libai_context_reclaim(b,1,NULL)==-1);
    assert(libai_context_append(&b,2672)==0 && b.used==28672);
    assert(libai_context_append(&b,1)==-1 && b.used==28672);
    assert(libai_context_append(NULL,1)==-1);
    assert(libai_context_release(&b,4096)==0 && b.used==24576);
    assert(libai_context_release(&b,24577)==-1 && b.used==24576);
    assert(libai_context_release(&b,24576)==0 && b.used==0);
    assert(libai_context_release(NULL,1)==-1);
    b.capacity=0;
    assert(libai_context_reclaim(b,1,&n)==-1 && n==0);
    return 0;
}
