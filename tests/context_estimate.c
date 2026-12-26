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
    assert(!libai_estimate_calibrated(SIZE_MAX,40,12,&out) &&
        out==SIZE_MAX/40*12+((SIZE_MAX%40)*12+39)/40);
    assert(!libai_estimate_calibrated(480000,480000,128000,&out) && out==128000);
    assert(!libai_estimate_calibrated(SIZE_MAX/2+1,2,2,&out) && out==SIZE_MAX/2+1);
    assert(!libai_estimate_calibrated(SIZE_MAX,SIZE_MAX,SIZE_MAX,&out) && out==SIZE_MAX);
    assert(!libai_estimate_calibrated(2,4,SIZE_MAX,&out) && out==SIZE_MAX/2+1);
    assert(libai_estimate_calibrated(SIZE_MAX,1,2,&out)==-1 && out==0);
    assert(libai_estimate_calibrated(SIZE_MAX-1,SIZE_MAX-2,SIZE_MAX-1,&out)==-1 && out==0);
    /* Products on both sides of SIZE_MAX, with exact cancellation or a
     * tiny residual. Exercise both remainder carry branches on either
     * integer width, without relying on a double-width compiler type. */
    for (size_t d=2;d<=1024;++d) {
        assert(!libai_estimate_calibrated(SIZE_MAX,d,d,&out) && out==SIZE_MAX);
        assert(!libai_estimate_calibrated(SIZE_MAX,d,d-1,&out) && out==SIZE_MAX-SIZE_MAX/d);
        assert(!libai_estimate_calibrated(SIZE_MAX-1,SIZE_MAX,d,&out) && out==d);
    }
    assert(libai_estimate_calibrated(100,0,12,&out)==-1);
    assert(libai_estimate_calibrated(100,40,0,&out)==-1 && out==0);
    assert(libai_estimate_calibrated(100,40,12,NULL)==-1);
    for (size_t sample_bytes=1;sample_bytes<=32;++sample_bytes)
        for (size_t sample_tokens=1;sample_tokens<=32;++sample_tokens)
            for (size_t bytes=0;bytes<=64;++bytes) {
                size_t expected=(bytes*sample_tokens+sample_bytes-1)/sample_bytes;
                assert(!libai_estimate_calibrated(bytes,sample_bytes,sample_tokens,&out));
                assert(out==expected);
            }
    return 0;
}
