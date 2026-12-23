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
    return 0;
}
