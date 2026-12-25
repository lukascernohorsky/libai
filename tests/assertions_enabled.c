/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#ifdef NDEBUG
#error Native qualification tests must not disable assertions
#endif

int main(void)
{
    int observed=0;
    assert(++observed==1);
    return observed!=1;
}
