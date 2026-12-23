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
    size_t out;
    assert(!libai_estimate_calibrated(100,40,12,&out) && out==30);
    assert(!libai_estimate_calibrated(1,40,12,&out) && out==1);
    assert(libai_estimate_calibrated(SIZE_MAX,40,12,&out)==-1 && out==0);
    assert(libai_estimate_calibrated(100,0,12,&out)==-1);
    return 0;
}
