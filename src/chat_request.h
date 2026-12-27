/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_CHAT_REQUEST_H
#define IDE_CHAT_REQUEST_H
#include <stddef.h>
#include "sampling_options.h"
#include "response_format.h"
typedef struct { const char *data; size_t len; } ide_chat_text;
#define LIBAI_HAVE_STOP_SEQUENCES 1
#define LIBAI_STOP_MAX_COUNT 4u
#define LIBAI_STOP_MAX_BYTES 256u
/* Explicit borrowed UTF-8 stop sequences, in caller order. Count zero
 * omits the preference (does not clear the server's own defaults). */
typedef struct { const ide_chat_text *items; size_t count; } libai_stop_sequences;
/* Each item must be 1..256 bytes, valid UTF-8, no NUL/DEL/other ASCII
 * controls except TAB, LF and CR; identical byte sequences are rejected.
 * Do not normalize/trim or interpret any stop sequence. */
int libai_stop_sequences_valid(libai_stop_sequences);
typedef enum { IDE_CHAT_SYSTEM, IDE_CHAT_USER, IDE_CHAT_ASSISTANT } ide_chat_role;
typedef struct { ide_chat_role role; ide_chat_text content; } ide_chat_message;
/* Shared text-only JSON request for Ollama /api/chat and llama-server
 * /v1/chat/completions. Explicit nonempty model, 1..1024 messages.
 * Disjoint caller-owned input/output; length excludes NUL.
 * With out==NULL and cap==0, validate and report the exact encoded size
 * without writing or allocating. The usual 1 MiB limit still applies.
 * On failure length is zero and output must be discarded.
 * Maximum JSON size 1 MiB. No tools, credentials or provider defaults. */
#define LIBAI_HAVE_CHAT_REQUEST_MEASURE 1
int ide_chat_request(ide_chat_text, const ide_chat_message *, size_t,
    int, char *, size_t, size_t *);
typedef struct {
    size_t output_tokens; /* max_tokens, zero keeps server default */
} libai_llama_generation_options;
/* Explicit optional output limit fitting a positive int. Zero produces
 * the ordinary request unchanged. The same NULL/0 sizing mode includes
 * max_tokens. No runtime context override is assumed. */
int libai_llama_request_options(ide_chat_text, const ide_chat_message *, size_t,
    int, libai_llama_generation_options, char *, size_t, size_t *);

/* Opt-in sampling preferences at the llama.cpp compatible request's top
 * level, alongside the existing optional max_tokens. With zero sampling
 * flags this is byte-identical to libai_llama_request_options. The same
 * NULL/0 sizing and bounds apply; no provider contact. */
int libai_llama_request_sampling(ide_chat_text,const ide_chat_message *,size_t,
    int,libai_llama_generation_options,libai_sampling_options,char *,size_t,size_t *);

/* Explicit response format with all existing generation/sampling options.
 * TEXT leaves the request unchanged; JSON_OBJECT requests only an object.
 * NULL/0 sizing includes format, still capped at 1 MiB. */
int libai_llama_request_format(ide_chat_text,const ide_chat_message *,size_t,
    int,libai_llama_generation_options,libai_sampling_options,libai_response_format,
    char *,size_t,size_t *);

/* Explicit stop sequences alongside generation, sampling and format.
 * Count zero is byte-identical to request_format(). NULL/0 sizing includes
 * escaped stop sequences; request limits and ownership remain unchanged. */
int libai_llama_request_stop(ide_chat_text,const ide_chat_message *,size_t,
    int,libai_llama_generation_options,libai_sampling_options,libai_response_format,
    libai_stop_sequences,char *,size_t,size_t *);

#endif
