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
/* Like the original decoder, with an optional presence flag for nonempty
 * message.thinking metadata. This metadata is never copied into output.
 * Null/missing/empty metadata leaves the flag zero; invalid types fail. */
int libai_ollama_decode_frame(const char *,size_t,ide_json_token *,size_t,
    char *,size_t,char *,size_t,ide_ollama_reply *,int *ignored_metadata);
/* Optional per-frame cache accounting. Detailed output is cleared on
 * errors and truncation; Ollama completion accounting uses the done frame. */
int libai_ollama_decode_detailed_frame(const char *,size_t,ide_json_token *,size_t,
    char *,size_t,char *,size_t,ide_ollama_reply *,int *,libai_completion_details *);
#endif
