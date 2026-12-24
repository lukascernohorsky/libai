/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/model_context.h"
#include <assert.h>
int main(void)
{
    assert(libai_model_context_effective((libai_model_context){0,0})==0);
    assert(libai_model_context_effective((libai_model_context){393216,0})==0);
    assert(libai_model_context_effective((libai_model_context){393216,32768})==32768);
    assert(libai_model_context_effective((libai_model_context){16384,32768})==16384);
    assert(libai_model_context_effective((libai_model_context){0,32768})==32768);
    size_t free_tokens=0;
    assert(!libai_model_context_headroom((libai_model_context){0,32768},20000,4096,&free_tokens));
    assert(free_tokens==8672);
    assert(libai_model_context_headroom((libai_model_context){0,32768},30000,4096,&free_tokens)==-1);
    assert(free_tokens==0);
    assert(libai_model_context_headroom((libai_model_context){32768,0},0,0,&free_tokens)==-1);
    assert(libai_model_context_pressure((libai_model_context){0,0},0,0)==LIBAI_CONTEXT_UNKNOWN);
    assert(libai_model_context_pressure((libai_model_context){0,32768},28672,4096)==LIBAI_CONTEXT_FULL);
    assert(libai_model_context_pressure((libai_model_context){0,32768},28671,4096)==LIBAI_CONTEXT_AVAILABLE);
    for (size_t model=0;model<=16;++model)
        for (size_t runtime=0;runtime<=16;++runtime) {
            libai_model_context context={model,runtime};
            size_t cap=runtime && model && model<runtime ? model : runtime;
            assert(libai_model_context_effective(context)==cap);
            for (size_t reserve=0;reserve<=17;++reserve)
                for (size_t used=0;used<=17;++used) {
                    size_t remaining=99;
                    int valid=cap && used+reserve<=cap;
                    assert(libai_model_context_headroom(context,used,reserve,&remaining)==(valid?0:-1));
                    assert(remaining==(valid?cap-used-reserve:0));
                    libai_context_pressure expected=!cap?LIBAI_CONTEXT_UNKNOWN:
                        used+reserve>=cap?LIBAI_CONTEXT_FULL:LIBAI_CONTEXT_AVAILABLE;
                    assert(libai_model_context_pressure(context,used,reserve)==expected);
                }
        }
    assert(libai_model_context_headroom((libai_model_context){0,16},0,0,NULL)==-1);
    return 0;
}
