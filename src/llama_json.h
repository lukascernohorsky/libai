/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_LLAMA_JSON_H
#define IDE_LLAMA_JSON_H
#include "json.h"
#include "token_usage.h"
typedef struct {
    size_t content_len;
    int has_content, finished, truncated, remote_error;
    libai_token_usage usage;
    int usage_only;
} ide_llama_reply;
/* One text-only choice (index 0), full message or streaming delta.
 * Caller owns disjoint token/output buffers. No remote error text exposed.
 * Return -1 on invalid/unsupported protocol, 0 on valid reply or remote error.
 * An explicit nonempty compatible refusal is a remote error; associated
 * content, refusal text, reasoning and usage are not copied. Empty tool
 * lists and genuinely empty nonterminal deltas do not imply tool execution
 * or completion. Actual tool/function calls remain unsupported.
 * Streaming caller must separately validate finish state and SSE [DONE]. */
int ide_llama_decode(const char *,size_t,int streaming,ide_json_token *,size_t,
    char *,size_t,ide_llama_reply *);
/* Optional presence flag for nonempty reasoning_content metadata in a
 * valid full message or streaming delta. No metadata bytes are copied.
 * Null/missing/empty metadata leaves the flag zero; invalid types fail. */
int libai_llama_decode_frame(const char *,size_t,int,ide_json_token *,size_t,
    char *,size_t,ide_llama_reply *,int *ignored_metadata);
/* Optional per-frame cache accounting. Detailed output is cleared on
 * errors, refusal and truncation. Caller still validates stream completion. */
int libai_llama_decode_detailed_frame(const char *,size_t,int,ide_json_token *,size_t,
    char *,size_t,ide_llama_reply *,int *,libai_completion_details *);
#endif
