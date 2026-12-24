/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_CHAT_REQUEST_H
#define IDE_CHAT_REQUEST_H
#include <stddef.h>
typedef struct { const char *data; size_t len; } ide_chat_text;
typedef enum { IDE_CHAT_SYSTEM, IDE_CHAT_USER, IDE_CHAT_ASSISTANT } ide_chat_role;
typedef struct { ide_chat_role role; ide_chat_text content; } ide_chat_message;
/* Shared text-only JSON request for Ollama /api/chat and llama-server
 * /v1/chat/completions. Explicit nonempty model, 1..1024 messages.
 * Disjoint caller-owned input/output; length excludes NUL.
 * On failure length is zero and output must be discarded.
 * Maximum JSON size 1 MiB. No tools, credentials or provider defaults. */
int ide_chat_request(ide_chat_text, const ide_chat_message *, size_t,
    int, char *, size_t, size_t *);
typedef struct {
    size_t output_tokens; /* max_tokens, zero keeps server default */
} libai_llama_generation_options;
/* Explicit optional output limit fitting a positive int. Zero produces
 * the ordinary request unchanged. No runtime context override is assumed. */
int libai_llama_request_options(ide_chat_text, const ide_chat_message *, size_t,
    int, libai_llama_generation_options, char *, size_t, size_t *);

#endif
