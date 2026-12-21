/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_JSON_H
#define IDE_JSON_H
#include <stddef.h>
#define IDE_JSON_MAX_BYTES (1024u * 1024u)
#define IDE_JSON_MAX_DEPTH 32u
typedef enum { IDE_JSON_OBJECT, IDE_JSON_ARRAY, IDE_JSON_STRING,
    IDE_JSON_NUMBER, IDE_JSON_TRUE, IDE_JSON_FALSE, IDE_JSON_NULL } ide_json_kind;
typedef struct {
    ide_json_kind kind;
    size_t start, end, next;
} ide_json_token;
/* Borrowed byte spans [start,end), including quotes; next skips subtree.
 * On failure count is zero and tokens must not be used. No allocations.
 * Duplicate keys are syntactically valid; consumers must reject ambiguity. */
int ide_json_parse(const char *, size_t, ide_json_token *, size_t, size_t *);
#endif
