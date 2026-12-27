/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_LLAMA_PROVIDER_H
#define IDE_LLAMA_PROVIDER_H
#include "provider_capabilities.h"
#include "chat_request.h"
typedef struct { const char *models_url; long timeout_ms; const char *chat_url; } ide_llama_config;
/* Borrowed explicit endpoints; no automatic network access or fallback. */
ide_provider ide_llama_provider(ide_llama_config *);
#define LIBAI_HAVE_LLAMA_MODELS_DECODE 1
/* Decode a caller-provided model list without making a network request.
 * Emit borrowed model IDs in server order as IDE_PROVIDER_MODEL events;
 * consumers copy the text if retaining it beyond the callback. */
ide_provider_result libai_llama_models_decode(const char *,size_t,
    ide_provider_sink,void *);

#define LIBAI_HAVE_LLAMA_GENERATION_OPTIONS 1
typedef struct {
    ide_llama_config transport;
    libai_llama_generation_options generation;
} libai_llama_generation_config;
/* Borrowed explicit endpoints with optional generation preferences.
 * The legacy config and constructor remain unchanged. */
ide_provider libai_llama_provider_generation(libai_llama_generation_config *);
typedef struct {
    ide_llama_config transport;
    libai_llama_generation_options generation;
    libai_sampling_options sampling;
} libai_llama_sampling_config;
/* Same explicit sampling semantics as the Ollama constructor. The
 * provider does not discover or promise remote model capabilities. */
ide_provider libai_llama_provider_sampling(libai_llama_sampling_config *);
typedef struct {
    ide_llama_config transport;
    libai_llama_generation_options generation;
    libai_sampling_options sampling;
    libai_response_format format;
} libai_llama_format_config;
/* Borrowed explicit format preferences. JSON_OBJECT validates a complete
 * object before emitting CONTENT (also in streaming transport); no action
 * execution, schema inference or fallback. Models remain independent. */
ide_provider libai_llama_provider_format(libai_llama_format_config *);
typedef struct {
    libai_llama_format_config base;
    libai_stop_sequences stop;
} libai_llama_stop_config;
/* Borrowed explicit request preferences. Models are independent of stop.
 * No client-side truncation, action execution, retry or fallback. Invalid
 * stop preferences reject chat/stream before provider contact. */
ide_provider libai_llama_provider_stop(libai_llama_stop_config *);
/* Explicit synchronous per-call details, no shared config output and no
 * additional provider requests. CHAT/STREAM only; details required and
 * reset before dispatch, valid only on success. Existing request usage
 * and error outputs retain their meaning. Both usage and details remain
 * zero until successful return; usage may point to details->usage.
 * Borrowed inputs through return. */
ide_provider_result libai_llama_execute_detailed(const libai_llama_stop_config *,
    const ide_provider_request *,libai_completion_details *,ide_provider_sink,void *);


/* Configured local operations, not a check of server availability or
 * remote model capabilities. Missing or empty endpoints disable an operation. */
static inline unsigned libai_llama_config_capabilities(const ide_llama_config *cfg)
{
    if (!cfg || cfg->timeout_ms<=0) return 0;
    return (cfg->models_url && cfg->models_url[0] ? LIBAI_CAP_MODELS : 0u) |
           (cfg->chat_url && cfg->chat_url[0] ? LIBAI_CAP_CHAT|LIBAI_CAP_STREAM : 0u);
}

#endif
