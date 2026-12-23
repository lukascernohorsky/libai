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
    return 0;
}
