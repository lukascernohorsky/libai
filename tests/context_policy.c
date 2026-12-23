#include "../src/context_policy.h"
#include <assert.h>
int main(void) {
    libai_model_context c={0,32768};
    assert(libai_context_warn(c,22937,4096,80)==0);
    assert(libai_context_warn(c,22938,4096,80)==1);
    assert(libai_context_warn(c,0,4096,101)==-1);
    return 0;
}
