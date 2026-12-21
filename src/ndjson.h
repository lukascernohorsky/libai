/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_NDJSON_H
#define IDE_NDJSON_H
#include <stddef.h>
/* Caller owns buffer; callback receives borrowed bytes, not a C string.
 * Nonzero callback result, oversized record or truncated EOF is terminal.
 * Blank lines are ignored. JSON validation belongs to the provider decoder. */
typedef struct {
    char *buffer;
    size_t capacity, used;
    int failed, finished;
} ide_ndjson;
typedef int (*ide_ndjson_record)(void *, const char *, size_t);
void ide_ndjson_init(ide_ndjson *, char *, size_t);
int ide_ndjson_feed(ide_ndjson *, const char *, size_t, ide_ndjson_record, void *);
int ide_ndjson_finish(ide_ndjson *);
#endif
