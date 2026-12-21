/* SPDX-License-Identifier: Apache-2.0 */
#include "ndjson.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)
struct capture { int count; };
static int collect(void *ctx, const char *p, size_t n)
{
    struct capture *c = ctx;
    const char *expected[] = {"{\"text\":\"\xc4\x8d\"}", "{\"done\":true}"};
    if (c->count >= 2 || strlen(expected[c->count]) != n ||
        memcmp(expected[c->count], p, n)) return 1;
    ++c->count;
    return 0;
}
static int reject(void *ctx, const char *p, size_t n)
{
    (void)ctx; (void)p; (void)n; return 1;
}
int main(void)
{
    const char stream[] = "{\"text\":\"\xc4\x8d\"}\r\n\n{\"done\":true}\n";
    char buf[64];
    ide_ndjson s;
    for (size_t split = 0; split < sizeof stream; ++split) {
        struct capture c = {0};
        ide_ndjson_init(&s, buf, sizeof buf);
        CHECK(!ide_ndjson_feed(&s, stream, split, collect, &c));
        CHECK(!ide_ndjson_feed(&s, stream+split, sizeof stream-1-split, collect, &c));
        CHECK(c.count == 2 && !ide_ndjson_finish(&s));
        CHECK(ide_ndjson_feed(&s, "", 0, collect, &c) == -1);
    }
    ide_ndjson_init(&s, buf, 2);
    CHECK(ide_ndjson_feed(&s, "abc", 3, reject, NULL) == -1);
    CHECK(ide_ndjson_finish(&s) == -1);
    ide_ndjson_init(&s, buf, sizeof buf);
    CHECK(!ide_ndjson_feed(&s, "{}", 2, reject, NULL));
    CHECK(ide_ndjson_finish(&s) == -1);
    ide_ndjson_init(&s, buf, sizeof buf);
    CHECK(ide_ndjson_feed(&s, "{}\n", 3, reject, NULL) == -1);
    CHECK(ide_ndjson_feed(&s, "", 0, reject, NULL) == -1);
    return 0;
}
