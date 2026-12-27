/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_OLLAMA_REQUEST_H
#define IDE_OLLAMA_REQUEST_H
#include "chat_request.h"
typedef ide_chat_text ide_ollama_text;
typedef ide_chat_role ide_ollama_role;
typedef ide_chat_message ide_ollama_message;
#define IDE_OLLAMA_SYSTEM IDE_CHAT_SYSTEM
#define IDE_OLLAMA_USER IDE_CHAT_USER
#define IDE_OLLAMA_ASSISTANT IDE_CHAT_ASSISTANT
/* Compatibility wrapper; same bounds and ownership as ide_chat_request. */
int ide_ollama_request(ide_ollama_text, const ide_ollama_message *, size_t,
    int, char *, size_t, size_t *);
typedef struct {
    size_t context_tokens; /* num_ctx, zero keeps server default */
    size_t output_tokens;  /* num_predict, zero keeps server default */
} libai_ollama_generation_options;
/* Explicit optional positive limits; each must fit a positive int.
 * Zeroed options produce the same bytes as ide_ollama_request.
 * NULL/0 sizing mode includes the options object. */
int libai_ollama_request_options(ide_ollama_text, const ide_ollama_message *,
    size_t, int, libai_ollama_generation_options, char *, size_t, size_t *);

/* Opt-in sampling preferences in the same options object as num_ctx and
 * num_predict. With zero sampling flags the legacy request bytes are
 * unchanged. NULL/0 sizing includes every explicitly enabled field. */
int libai_ollama_request_sampling(ide_ollama_text,const ide_ollama_message *,
    size_t,int,libai_ollama_generation_options,libai_sampling_options,char *,size_t,size_t *);

/* Explicit response format with all existing generation/sampling options.
 * TEXT leaves the request unchanged; JSON_OBJECT requests only an object.
 * NULL/0 sizing includes format, still capped at 1 MiB. */
int libai_ollama_request_format(ide_ollama_text,const ide_ollama_message *,size_t,
    int,libai_ollama_generation_options,libai_sampling_options,libai_response_format,
    char *,size_t,size_t *);

/* Explicit stop sequences alongside generation, sampling and format.
 * Count zero is byte-identical to request_format(). NULL/0 sizing includes
 * escaped stop sequences; request limits and ownership remain unchanged. */
int libai_ollama_request_stop(ide_ollama_text,const ide_ollama_message *,size_t,
    int,libai_ollama_generation_options,libai_sampling_options,libai_response_format,
    libai_stop_sequences,char *,size_t,size_t *);

#endif
