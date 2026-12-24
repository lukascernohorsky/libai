/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_LLAMA_PROVIDER_H
#define IDE_LLAMA_PROVIDER_H
#include "provider_capabilities.h"
typedef struct { const char *models_url; long timeout_ms; const char *chat_url; } ide_llama_config;
/* Borrowed explicit endpoints; no automatic network access or fallback. */
ide_provider ide_llama_provider(ide_llama_config *);
/* Configured local operations, not a check of server availability or
 * remote model capabilities. Missing or empty endpoints disable an operation. */
static inline unsigned libai_llama_config_capabilities(const ide_llama_config *cfg)
{
    if (!cfg || cfg->timeout_ms<=0) return 0;
    return (cfg->models_url && cfg->models_url[0] ? LIBAI_CAP_MODELS : 0u) |
           (cfg->chat_url && cfg->chat_url[0] ? LIBAI_CAP_CHAT|LIBAI_CAP_STREAM : 0u);
}

#endif
