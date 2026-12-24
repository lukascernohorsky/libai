#include "../src/context_policy.h"
#include <assert.h>
#include <stdint.h>
int main(void) {
    libai_model_context c={0,32768};
    assert(libai_context_warn(c,22937,4096,80)==0);
    assert(libai_context_warn(c,22938,4096,80)==1);
    assert(libai_context_warn(c,0,4096,101)==-1);
    assert(libai_context_warn(c,0,4096,0)==0);
    assert(libai_context_warn(c,28672,4096,0)==0);
    assert(libai_context_warn(c,28671,4096,100)==0);
    assert(libai_context_warn(c,28672,4096,100)==1);
    assert(libai_context_warn(c,0,32768,0)==-1);
    assert(libai_context_warn((libai_model_context){32768,0},0,0,0)==-1);
    c=(libai_model_context){100,1000};
    assert(libai_context_warn(c,39,20,50)==0);
    assert(libai_context_warn(c,40,20,50)==1);
    c=(libai_model_context){0,SIZE_MAX};
    assert(libai_context_warn(c,SIZE_MAX-2,1,100)==0);
    assert(libai_context_warn(c,SIZE_MAX-1,1,100)==1);
    assert(libai_context_warn(c,SIZE_MAX-1,1,0)==0);
    /* Compare the exact warning boundary against simple integer arithmetic
     * for ordinary small capacities, reserves, and every valid percentage. */
    for (size_t cap=1;cap<=64;cap++)
        for (size_t reserve=0;reserve<cap;reserve++)
            for (unsigned percent=0;percent<=100;percent++) {
                c=(libai_model_context){0,cap};
                size_t budget=cap-reserve;
                size_t threshold=(budget*percent+99)/100;
                if (!percent) {
                    assert(libai_context_warn(c,0,reserve,percent)==0);
                    assert(libai_context_warn(c,budget,reserve,percent)==0);
                } else {
                    assert(libai_context_warn(c,threshold-1,reserve,percent)==0);
                    assert(libai_context_warn(c,threshold,reserve,percent)==1);
                }
            }
    unsigned used_percent=99;
    c=(libai_model_context){393216,32768};
    assert(!libai_context_used_percent(c,14336,4096,&used_percent) && used_percent==50);
    assert(!libai_context_used_percent(c,28671,4096,&used_percent) && used_percent==99);
    assert(!libai_context_used_percent(c,28672,4096,&used_percent) && used_percent==100);
    assert(!libai_context_used_percent(c,32768,4096,&used_percent) && used_percent==100);
    assert(libai_context_used_percent((libai_model_context){32768,0},0,0,&used_percent)==-1 && !used_percent);
    assert(libai_context_used_percent(c,0,32768,&used_percent)==-1 && !used_percent);
    assert(libai_context_used_percent(c,0,4096,NULL)==-1);
    /* Reference percentages use small budgets so direct multiplication is
     * independent of the threshold-based implementation. */
    for (size_t cap=1;cap<=64;++cap)
        for (size_t reserve=0;reserve<cap;++reserve)
            for (size_t used=0;used<=cap+1;++used) {
                size_t budget=cap-reserve;
                unsigned expected=used>=budget?100:(unsigned)(used*100/budget);
                c=(libai_model_context){0,cap};
                assert(!libai_context_used_percent(c,used,reserve,&used_percent));
                assert(used_percent==expected);
            }
    c=(libai_model_context){0,SIZE_MAX};
    assert(!libai_context_used_percent(c,(SIZE_MAX-1)/2,1,&used_percent) && used_percent==50);
    assert(!libai_context_used_percent(c,(SIZE_MAX-1)/2-1,1,&used_percent) && used_percent==49);
    assert(!libai_context_used_percent(c,SIZE_MAX-2,1,&used_percent) && used_percent==99);
    assert(!libai_context_used_percent(c,SIZE_MAX-1,1,&used_percent) && used_percent==100);
    return 0;
}
