#include "context_budget.h"
#include <assert.h>
int main(void)
{
    libai_context_budget b = {100, 10, 20};
    assert(libai_context_set_used(&b, 80) == 0);
    assert(b.used == 80);
    assert(libai_context_set_used(&b, 81) == -1);
    assert(b.used == 80);
    assert(libai_context_set_used(NULL, 0) == -1);
    assert(libai_context_set_used(&b, 0) == 0);
    assert(libai_context_configure(&b, 32768, 4096) == 0);
    assert(b.capacity == 32768 && b.reserved == 4096);
    assert(libai_context_configure(&b, 100, 101) == -1);
    assert(b.capacity == 32768);
    assert(libai_context_set_used(&b, 28672) == 0);
    assert(libai_context_configure(&b, 32768, 4097) == -1);
    assert(b.used == 28672 && b.reserved == 4096);
    return 0;
}
