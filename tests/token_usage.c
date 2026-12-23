/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage.h"
#include <assert.h>
int main(void)
{
    size_t n=1;
    libai_token_usage u={0,0,0};
    assert(libai_usage_total(u,&n)==-1 && n==0);
    u.known=LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT;
    assert(libai_usage_total(u,&n)==0 && n==0);
    u.input=26000; u.output=100;
    assert(libai_usage_total(u,&n)==0 && n==26100);
    u.input=SIZE_MAX;
    assert(libai_usage_total(u,&n)==-1 && n==0);
    assert(libai_usage_total(u,NULL)==-1);
    return 0;
}
