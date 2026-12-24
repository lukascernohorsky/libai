#include "context_budget.h"
#include <assert.h>
#include <stdint.h>
int main(void)
{
    libai_context_budget b = {100, 10, 20};
    assert(libai_context_set_used(&b, 80) == 0);
    assert(b.used == 80);
    assert(libai_context_set_used(&b, 81) == -1);
    assert(b.used == 80);
    assert(libai_context_set_used(NULL, 0) == -1);
    assert(libai_context_set_used(&b, 0) == 0);
    assert(libai_context_configure(&b, 32768, 4096) == 0);
    assert(b.capacity == 32768 && b.reserved == 4096);
    assert(libai_context_configure(&b, 100, 101) == -1);
    assert(b.capacity == 32768);
    assert(libai_context_set_used(&b, 28672) == 0);
    assert(libai_context_configure(&b, 32768, 4097) == -1);
    assert(b.used == 28672 && b.reserved == 4096);
    size_t left;
    assert(!libai_context_update(&b,16384,10000,4096));
    assert(!libai_context_remaining(b,&left) && left==2288);
    assert(libai_context_update(&b,8192,10000,4096)==-1);
    assert(b.capacity==16384 && b.used==10000 && b.reserved==4096);
    assert(libai_context_update(&b,0,0,0)==-1);
    assert(libai_context_update(&b,1,0,2)==-1);
    assert(!libai_context_update(&b,SIZE_MAX,SIZE_MAX-1,1));
    assert(!libai_context_remaining(b,&left) && left==0);
    assert(libai_context_update(NULL,1,0,0)==-1);
    /* Provider-reported usage and changed runtime limits are one update.
     * Invalid combinations must leave every prior field intact. */
    for (size_t cap=0;cap<=16;cap++)
        for (size_t used=0;used<=17;used++)
            for (size_t reserved=0;reserved<=17;reserved++) {
                b=(libai_context_budget){32,12,4};
                int valid=cap!=0 && reserved<=cap && used<=cap-reserved;
                int rc=libai_context_update(&b,cap,used,reserved);
                assert(rc==(valid?0:-1));
                assert(b.capacity==(valid?cap:32));
                assert(b.used==(valid?used:12));
                assert(b.reserved==(valid?reserved:4));
                assert(libai_context_remaining(b,&left)==0);
                assert(left==(valid?cap-used-reserved:16));
            }
    return 0;
}
