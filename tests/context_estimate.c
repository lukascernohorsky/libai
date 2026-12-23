/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/context_estimate.h"
#include <assert.h>
#include <stdint.h>
int main(void)
{
    assert(libai_estimate_tokens(0)==0);
    assert(libai_estimate_tokens(1)==1);
    assert(libai_estimate_tokens(4)==1);
    assert(libai_estimate_tokens(5)==2);
    assert(libai_estimate_tokens(SIZE_MAX)==SIZE_MAX/4+1);
    return 0;
}
