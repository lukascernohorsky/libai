/* SPDX-License-Identifier: Apache-2.0 */
#include "context_budget.h"
#include <stdint.h>
#define CHECK(x) do {if (!(x)) return __LINE__;} while (0)
int main(void)
{
    size_t out;
    for (size_t cap=1;cap<=16;cap++)
        for (size_t reserve=0;reserve<=cap;reserve++)
            for (size_t used=0;used<=cap-reserve;used++)
                for (size_t incoming=0;incoming<=cap+1;incoming++) {
                    libai_context_budget b={cap,used,reserve};
                    int fits=incoming<=cap-reserve-used;
                    out=99;
                    CHECK(libai_context_output_budget(b,incoming,&out)==(fits?0:-1));
                    CHECK(out==(fits?cap-used-incoming:0));
                }
    libai_context_budget b={SIZE_MAX,SIZE_MAX-1,1};
    CHECK(!libai_context_output_budget(b,0,&out) && out==1);
    CHECK(libai_context_output_budget(b,1,&out)==-1 && !out);
    CHECK(libai_context_output_budget(b,0,NULL)==-1);
    b.capacity=0;
    CHECK(libai_context_output_budget(b,0,&out)==-1 && !out);
    b=(libai_context_budget){16,15,2};
    CHECK(libai_context_output_budget(b,0,&out)==-1 && !out);
    b=(libai_context_budget){16,0,17};
    CHECK(libai_context_output_budget(b,0,&out)==-1 && !out);
    b=(libai_context_budget){SIZE_MAX,0,0};
    CHECK(!libai_context_output_budget(b,SIZE_MAX,&out) && out==0);
    CHECK(!libai_context_output_budget(b,0,&out) && out==SIZE_MAX);
    b=(libai_context_budget){SIZE_MAX,0,SIZE_MAX};
    CHECK(!libai_context_output_budget(b,0,&out) && out==SIZE_MAX);
    CHECK(libai_context_output_budget(b,1,&out)==-1 && !out);
    b=(libai_context_budget){SIZE_MAX,SIZE_MAX,0};
    CHECK(!libai_context_output_budget(b,0,&out) && !out);
    CHECK(libai_context_output_budget(b,1,&out)==-1 && !out);
    return 0;
}
