/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_PROVIDER_H
#define IDE_PROVIDER_H
#include <stddef.h>
#include "cancel.h"
#include "token_usage.h"
typedef struct { const char *data; size_t len; } ide_provider_text;
typedef enum { IDE_PROVIDER_SYSTEM, IDE_PROVIDER_USER, IDE_PROVIDER_ASSISTANT } ide_provider_role;
typedef struct { ide_provider_role role; ide_provider_text content; } ide_provider_message;
typedef enum { IDE_PROVIDER_OK, IDE_PROVIDER_INVALID, IDE_PROVIDER_UNSUPPORTED,
    IDE_PROVIDER_FAILED, IDE_PROVIDER_CANCELLED, IDE_PROVIDER_TRANSPORT,
    IDE_PROVIDER_HTTP_STATUS, IDE_PROVIDER_LIMIT, IDE_PROVIDER_PROTOCOL,
    IDE_PROVIDER_REMOTE, IDE_PROVIDER_SINK, IDE_PROVIDER_MEMORY,
    IDE_PROVIDER_TIMEOUT } ide_provider_result;
typedef struct {
    ide_provider_result code;
    long http_status; /* nonzero only for IDE_PROVIDER_HTTP_STATUS */
} ide_provider_error;
/* Fixed, non-sensitive diagnostic text; never contains server response data. */
const char *ide_provider_result_message(ide_provider_result);
typedef enum { IDE_PROVIDER_MODELS, IDE_PROVIDER_CHAT, IDE_PROVIDER_STREAM } ide_provider_operation;
typedef struct {
    ide_provider_operation operation;
    ide_provider_text model;
    const ide_provider_message *messages;
    size_t count;
    const ide_cancel *cancel; /* optional, borrowed until return */
    ide_provider_error *error; /* optional caller-owned output, reset each call */
    libai_token_usage *usage; /* optional caller-owned output, valid on success */
} ide_provider_request;
/* Ollama and llama.cpp adapters accept separated non-content metadata frames.
 * Only visible content is emitted; there is no reasoning event. */
#define LIBAI_HAVE_TEXT_METADATA_FRAMES 1
typedef enum { IDE_PROVIDER_MODEL, IDE_PROVIDER_CONTENT, IDE_PROVIDER_DONE } ide_provider_event;
typedef int (*ide_provider_sink)(ide_provider_event, ide_provider_text, void *);
typedef ide_provider_result (*ide_provider_run)(void *, const ide_provider_request *,
    ide_provider_sink, void *);
typedef struct {
    void *context;
    ide_provider_run models, chat, stream;
} ide_provider;
/* Synchronous explicit dispatch; no default provider or fallback.
 * All request/event storage is borrowed for the duration of the call.
 * Adapter must stop on nonzero sink result and report failure. Dispatch
 * does not forward further events after sink refusal or cancellation.
 * Cancellation observed before the adapter returns takes precedence over
 * its result. A reported success after sink refusal becomes SINK; other
 * explicit adapter failures are retained when not cancelled. Provisional
 * events already accepted cannot be retracted; usage is valid only on
 * successful return. No workspace or tool access is part of this interface. */
ide_provider_result ide_provider_execute(const ide_provider *, const ide_provider_request *,
    ide_provider_sink, void *);
#endif
