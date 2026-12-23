/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_OLLAMA_JSON_H
#define IDE_OLLAMA_JSON_H
#include "json.h"
#include "token_usage.h"
typedef struct {
    size_t content_len, error_len;
    int has_content, has_error, has_done, done, truncated;
    libai_token_usage usage;
} ide_ollama_reply;
/* Caller-owned disjoint buffers and token workspace. Lengths exclude NUL.
 * Embedded NUL is supported. On failure discard all output. */
int ide_ollama_decode(const char *, size_t, ide_json_token *, size_t,
    char *, size_t, char *, size_t, ide_ollama_reply *);
#endif
