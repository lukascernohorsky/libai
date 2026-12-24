/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_LLAMA_PROVIDER_H
#define IDE_LLAMA_PROVIDER_H
#include "provider_capabilities.h"
#include "chat_request.h"
typedef struct { const char *models_url; long timeout_ms; const char *chat_url; } ide_llama_config;
/* Borrowed explicit endpoints; no automatic network access or fallback. */
ide_provider ide_llama_provider(ide_llama_config *);
#define LIBAI_HAVE_LLAMA_GENERATION_OPTIONS 1
typedef struct {
    ide_llama_config transport;
    libai_llama_generation_options generation;
} libai_llama_generation_config;
/* Borrowed explicit endpoints with optional generation preferences.
 * The legacy config and constructor remain unchanged. */
ide_provider libai_llama_provider_generation(libai_llama_generation_config *);

/* Configured local operations, not a check of server availability or
 * remote model capabilities. Missing or empty endpoints disable an operation. */
static inline unsigned libai_llama_config_capabilities(const ide_llama_config *cfg)
{
    if (!cfg || cfg->timeout_ms<=0) return 0;
    return (cfg->models_url && cfg->models_url[0] ? LIBAI_CAP_MODELS : 0u) |
           (cfg->chat_url && cfg->chat_url[0] ? LIBAI_CAP_CHAT|LIBAI_CAP_STREAM : 0u);
}

#endif
