/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    libai_context_calibration cal={0};
    size_t estimate=99;
    CHECK(libai_context_calibration_estimate(&cal,40,&estimate)==-1 && !estimate);
    CHECK(libai_context_calibration_observe(&cal,100,
        (libai_token_usage){999,27,LIBAI_USAGE_OUTPUT})==0);
    CHECK(!cal.samples && !cal.text_bytes && !cal.input_tokens);
    CHECK(libai_context_calibration_observe(&cal,0,
        (libai_token_usage){16,4,3})==0 && !cal.samples);
    CHECK(libai_context_calibration_observe(&cal,100,
        (libai_token_usage){25,4,3})==1);
    CHECK(!libai_context_calibration_estimate(&cal,40,&estimate) && estimate==10);
    CHECK(libai_context_calibration_observe(&cal,200,
        (libai_token_usage){80,0,LIBAI_USAGE_INPUT})==1);
    CHECK(cal.samples==2 && cal.text_bytes==300 && cal.input_tokens==105);
    /* A byte-weighted ratio differs from averaging the per-sample ratios. */
    CHECK(!libai_context_calibration_estimate(&cal,100,&estimate) && estimate==35);
    CHECK(!libai_context_calibration_estimate(&cal,1,&estimate) && estimate==1);
    CHECK(!libai_context_calibration_estimate(&cal,0,&estimate) && estimate==0);
    CHECK(libai_context_calibration_observe(&cal,20,
        (libai_token_usage){0,99,LIBAI_USAGE_INPUT})==1);
    CHECK(cal.samples==3 && cal.text_bytes==320 && cal.input_tokens==105);
    CHECK(!libai_context_calibration_estimate(&cal,100,&estimate) && estimate==33);
    CHECK(libai_context_calibration_observe(&cal,100,
        (libai_token_usage){999,999,0})==0 && cal.samples==3);
    /* A different model or prompt format starts an independent calibration. */
    cal=(libai_context_calibration){0};
    CHECK(libai_context_calibration_observe(&cal,10,
        (libai_token_usage){0,0,LIBAI_USAGE_INPUT})==1);
    CHECK(cal.samples==1 && cal.text_bytes==10 && !cal.input_tokens);
    CHECK(libai_context_calibration_estimate(&cal,40,&estimate)==-1 && !estimate);
    CHECK(libai_context_calibration_observe(&cal,10,
        (libai_token_usage){5,0,LIBAI_USAGE_INPUT})==1);
    CHECK(!libai_context_calibration_estimate(&cal,40,&estimate) && estimate==10);
    /* Denote unrepresentable arithmetic without changing prior observations. */
    cal=(libai_context_calibration){1,SIZE_MAX-1,15};
    CHECK(libai_context_calibration_observe(&cal,2,
        (libai_token_usage){1,0,LIBAI_USAGE_INPUT})==-1);
    CHECK(cal.samples==1 && cal.text_bytes==SIZE_MAX-1 && cal.input_tokens==15);
    cal=(libai_context_calibration){1,4,SIZE_MAX};
    CHECK(libai_context_calibration_observe(&cal,2,
        (libai_token_usage){1,0,LIBAI_USAGE_INPUT})==-1);
    CHECK(cal.samples==1 && cal.text_bytes==4 && cal.input_tokens==SIZE_MAX);
    CHECK(!libai_context_calibration_estimate(&cal,2,&estimate) && estimate==SIZE_MAX/2+1);
    CHECK(libai_context_calibration_estimate(&cal,5,&estimate)==-1 && !estimate);
    cal=(libai_context_calibration){1,480000,128000};
    CHECK(!libai_context_calibration_estimate(&cal,480000,&estimate) && estimate==128000);
    CHECK(libai_context_calibration_observe(NULL,2,(libai_token_usage){0})==-1);
    CHECK(libai_context_calibration_estimate(NULL,2,&estimate)==-1 && !estimate);
    CHECK(libai_context_calibration_estimate(&cal,2,NULL)==-1);
    return 0;
}
