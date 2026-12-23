/* SPDX-License-Identifier: Apache-2.0 */
#include "context_budget.h"
#include <assert.h>
int main(void)
{
    libai_context_budget b = {32,24,8};
    assert(libai_context_replace(&b,8,8)==0 && b.used==24);
    assert(libai_context_replace(&b,8,9)==-1 && b.used==24);
    assert(libai_context_replace(&b,25,0)==-1 && b.used==24);
    assert(libai_context_replace(&b,24,0)==0 && b.used==0);
    assert(libai_context_replace(&b,0,24)==0 && b.used==24);
    assert(libai_context_replace(0,0,0)==-1);
    return 0;
}
