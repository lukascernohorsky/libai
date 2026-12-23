/* SPDX-License-Identifier: Apache-2.0 */
#include "ndjson.h"
void ide_ndjson_init(ide_ndjson *s, char *buffer, size_t capacity)
{
    if (!s) return;
    *s = (ide_ndjson){buffer, capacity, 0, 0, 0};
}
int ide_ndjson_feed(ide_ndjson *s, const char *data, size_t n,
                    ide_ndjson_record record, void *ctx)
{
    if (!s || s->failed || s->finished) return -1;
    if ((!data && n) || !record || (!s->buffer && s->capacity) || s->used > s->capacity) {
        s->failed = 1;
        return -1;
    }
    for (size_t i = 0; i < n; ++i) {
        if (data[i] == '\n') {
            size_t len = s->used;
            if (len && s->buffer[len-1] == '\r') --len;
            if (len && record(ctx, s->buffer, len)) {
                s->failed = 1;
                return -1;
            }
            s->used = 0;
        } else {
            if (s->used == s->capacity) {
                s->failed = 1;
                return -1;
            }
            s->buffer[s->used++] = data[i];
        }
    }
    return 0;
}
int ide_ndjson_finish(ide_ndjson *s)
{
    if (!s) return -1;
    if (s->used) s->failed = 1;
    s->finished = 1;
    return s->failed ? -1 : 0;
}
