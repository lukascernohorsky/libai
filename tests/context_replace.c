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
    for (size_t cap=1;cap<=16;cap++)
        for (size_t reserve=0;reserve<=cap;reserve++)
            for (size_t used=0;used<=cap-reserve;used++)
                for (size_t reclaim=0;reclaim<=used+1;reclaim++)
                    for (size_t incoming=0;incoming<=cap+1;incoming++) {
                        b=(libai_context_budget){cap,used,reserve};
                        int valid=reclaim<=used &&
                            incoming<=cap-reserve-(used-reclaim);
                        int rc=libai_context_replace(&b,reclaim,incoming);
                        assert(rc==(valid?0:-1));
                        assert(b.capacity==cap && b.reserved==reserve);
                        assert(b.used==(valid?used-reclaim+incoming:used));
                    }
    const size_t max=(size_t)-1;
    b=(libai_context_budget){max,max-1,1};
    assert(libai_context_replace(&b,max-1,max-1)==0);
    assert(libai_context_replace(&b,0,1)==-1 && b.used==max-1);
    assert(libai_context_replace(&b,max,max)==-1 && b.used==max-1);
    assert(libai_context_replace(&b,max-1,max)==-1 && b.used==max-1);
    b=(libai_context_budget){0,0,0};
    assert(libai_context_replace(&b,0,0)==-1 && b.capacity==0);
    b=(libai_context_budget){8,8,1};
    assert(libai_context_replace(&b,1,0)==-1 && b.used==8);
    b=(libai_context_budget){8,0,9};
    assert(libai_context_replace(&b,0,0)==-1 && b.reserved==9);
    return 0;
}
