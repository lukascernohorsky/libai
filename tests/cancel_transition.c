/* SPDX-License-Identifier: Apache-2.0 */
#include "cancel.h"
#define CHECK(x) do {if (!(x)) return __LINE__;} while (0)
int main(void)
{
    ide_cancel a,b;
    ide_cancel_init(&a);
    ide_cancel_init(&b);
    CHECK(!ide_cancelled(&a) && !ide_cancelled(&b));
    CHECK(ide_cancel_request_once(&a));
    CHECK(!ide_cancel_request_once(&a));
    CHECK(ide_cancelled(&a) && !ide_cancelled(&b));
    ide_cancel_request(&b);
    CHECK(!ide_cancel_request_once(&b) && ide_cancelled(&b));
    CHECK(!ide_cancel_request_once(0) && !ide_cancelled(0));
    for (unsigned i=0;i<1024;i++) {
        ide_cancel_init(&a);
        CHECK(!ide_cancelled(&a));
        CHECK(ide_cancel_request_once(&a));
        ide_cancel_request(&a);
        CHECK(ide_cancelled(&a) && !ide_cancel_request_once(&a));
        CHECK(ide_cancelled(&b));
    }
    return 0;
}
