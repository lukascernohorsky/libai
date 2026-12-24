/* SPDX-License-Identifier: Apache-2.0 */
#include "sse.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static const char *const expected[] = {
    u8"Příliš žluťoučký kůň", u8"日本語\nこんにちは", u8"Hello 😀"
};
static int record(void *arg, const char *p, size_t n)
{
    size_t *count = arg;
    if (*count >= sizeof expected / sizeof expected[0]) return 1;
    if (n != strlen(expected[*count]) || memcmp(p,expected[*count],n)) return 1;
    ++*count;
    return 0;
}
int main(void)
{
    const char wire[] = u8"data: Příliš žluťoučký kůň\r\n\r\n"
        u8"data: 日本語\ndata: こんにちは\n\n"
        u8"data: Hello 😀\r\n\r\n"
        "data: [DONE]\n\n";
    const size_t n = strlen(wire);
    char line[128], event[128];
    ide_sse s;
    for (size_t chunk = 1; chunk <= n; ++chunk) {
        size_t count = 0;
        ide_sse_init(&s,line,sizeof line,event,sizeof event);
        for (size_t pos = 0; pos < n;) {
            size_t take = chunk < n-pos ? chunk : n-pos;
            CHECK(!ide_sse_feed(&s,wire+pos,take,record,&count));
            pos += take;
        }
        CHECK(!ide_sse_finish(&s) && s.done && count == sizeof expected / sizeof expected[0]);
    }
    return 0;
}
