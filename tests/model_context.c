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
    return 0;
}
