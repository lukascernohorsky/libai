/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_OLLAMA_TAGS_H
#define IDE_OLLAMA_TAGS_H
#include "provider_capabilities.h"
#include "ollama_request.h"
/* Explicit, borrowed full /api/tags and /api/chat URLs; caller initializes HTTP globally.
 * No requests until an operation is explicitly dispatched. */
typedef struct { const char *tags_url; long timeout_ms; const char *chat_url; } ide_ollama_config;
ide_provider ide_ollama_provider(ide_ollama_config *);
#define LIBAI_HAVE_OLLAMA_GENERATION_OPTIONS 1
typedef struct {
    ide_ollama_config transport;
    libai_ollama_generation_options generation;
} libai_ollama_generation_config;
/* Borrowed configuration, including optional generation preferences.
 * The legacy config and constructor remain unchanged. */
ide_provider libai_ollama_provider_generation(libai_ollama_generation_config *);
typedef struct {
    ide_ollama_config transport;
    libai_ollama_generation_options generation;
    libai_sampling_options sampling;
} libai_ollama_sampling_config;
/* Borrowed explicit sampling preferences. Models remain independent of
 * generation preferences. No validation request, fallback or defaults
 * are sent automatically. Invalid enabled preferences reject chat/stream. */
ide_provider libai_ollama_provider_sampling(libai_ollama_sampling_config *);
typedef struct {
    ide_ollama_config transport;
    libai_ollama_generation_options generation;
    libai_sampling_options sampling;
    libai_response_format format;
} libai_ollama_format_config;
/* Borrowed explicit format preferences. JSON_OBJECT validates a complete
 * object before emitting CONTENT (also in streaming transport); no action
 * execution, schema inference or fallback. Models remain independent. */
ide_provider libai_ollama_provider_format(libai_ollama_format_config *);
typedef struct {
    libai_ollama_format_config base;
    libai_stop_sequences stop;
} libai_ollama_stop_config;
/* Borrowed explicit request preferences. Models are independent of stop.
 * No client-side truncation, action execution, retry or fallback. Invalid
 * stop preferences reject chat/stream before provider contact. */
ide_provider libai_ollama_provider_stop(libai_ollama_stop_config *);
/* Explicit synchronous per-call details, no shared config output and no
 * additional provider requests. CHAT/STREAM only; details required and
 * reset before dispatch, valid only on success. Existing request usage
 * and error outputs retain their meaning. Both usage and details remain
 * zero until successful return; usage may point to details->usage.
 * Borrowed inputs through return. */
ide_provider_result libai_ollama_execute_detailed(const libai_ollama_stop_config *,
    const ide_provider_request *,libai_completion_details *,ide_provider_sink,void *);


/* Configured local operations, not a check of server availability or
 * remote model capabilities. Missing or empty endpoints disable an operation. */
static inline unsigned libai_ollama_config_capabilities(const ide_ollama_config *cfg)
{
    if (!cfg || cfg->timeout_ms<=0) return 0;
    return (cfg->tags_url && cfg->tags_url[0] ? LIBAI_CAP_MODELS : 0u) |
           (cfg->chat_url && cfg->chat_url[0] ? LIBAI_CAP_CHAT|LIBAI_CAP_STREAM : 0u);
}

/* Prefer each entry's name, or its model identifier when name is absent. */
ide_provider_result ide_ollama_tags_decode(const char *, size_t, ide_provider_sink, void *);
#define LIBAI_HAVE_OLLAMA_RUNTIME_CONTEXT 1
typedef struct {
    int loaded;         /* exact selected model appears in /api/ps */
    size_t runtime_limit; /* zero means absent or not reported */
} libai_ollama_runtime_context;
/* Offline /api/ps decoder. Full list is validated before publishing;
 * match the exact decoded name (model fallback only when name is absent).
 * Loaded-but-unreported and unloaded are successful observations; neither
 * implies a configured or model maximum. Output unchanged on failure. */
ide_provider_result libai_ollama_runtime_decode(const char *,size_t,
    ide_provider_text,libai_ollama_runtime_context *);
/* Explicit synchronous GET of a caller-selected full /api/ps URL. No
 * discovery, model load, retry or automatic polling. Borrowed model and
 * cancel until return; output unchanged on failure; error reset each call. */
ide_provider_result libai_ollama_runtime_query(const char *url,long timeout_ms,
    ide_provider_text,const ide_cancel *,libai_ollama_runtime_context *,
    ide_provider_error *);
#define LIBAI_HAVE_OLLAMA_MODEL_CONTEXT 1
typedef struct {
    size_t model_limit;   /* architecture maximum; zero if not reported */
    size_t serving_limit; /* server-reported per-request limit without load; zero if unknown */
} libai_ollama_model_context;
/* Decode an already received /api/show response. The architecture maximum
 * comes only from model_info's exact general.architecture-selected key;
 * serving_context_length is separate and neither is the active /api/ps
 * allocation. Missing/zero values are unknown, failures leave out unchanged. */
ide_provider_result libai_ollama_model_context_decode(const char *,size_t,
    libai_ollama_model_context *);
/* Explicit synchronous POST of the exact model ID to a caller-configured
 * full /api/show URL (verbose=false). No model load, discovery, retry or
 * polling; initialize HTTP as usual. On failure out is unchanged and error
 * describes the result; neither caller configuration nor runtime is changed. */
ide_provider_result libai_ollama_model_context_query(const char *url,long timeout_ms,
    ide_provider_text,const ide_cancel *,libai_ollama_model_context *,
    ide_provider_error *);
#endif
