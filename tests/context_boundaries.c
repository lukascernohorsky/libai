/* SPDX-License-Identifier: Apache-2.0 */
#include "context_budget.h"
#include <stdint.h>
#include <assert.h>
int main(void)
{
    size_t remaining;
    libai_context_budget b = {SIZE_MAX, SIZE_MAX-1, 1};
    assert(libai_context_remaining(b,&remaining)==0 && remaining==0);
    assert(libai_context_append(&b,1)==-1 && b.used==SIZE_MAX-1);
    assert(libai_context_release(&b,SIZE_MAX)==-1 && b.used==SIZE_MAX-1);
    assert(libai_context_release(&b,1)==0);
    assert(libai_context_append(&b,1)==0);
    for(size_t cap=1;cap<=32;cap++)
        for(size_t reserve=0;reserve<=cap;reserve++)
            for(size_t used=0;used<=cap-reserve;used++) {
                b=(libai_context_budget){cap,used,reserve};
                assert(libai_context_remaining(b,&remaining)==0);
                assert(remaining==cap-reserve-used);
                assert(libai_context_can_append(b,remaining)==1);
                assert(libai_context_can_append(b,remaining+1)==0);
                assert(libai_context_append(&b,remaining+1)==-1);
                assert(b.used==used && b.capacity==cap && b.reserved==reserve);
                assert(libai_context_append(&b,remaining)==0);
                assert(b.used==cap-reserve);
            }
    return 0;
}
