/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_LLAMA_PROVIDER_H
#define IDE_LLAMA_PROVIDER_H
#include "provider.h"
typedef struct { const char *models_url; long timeout_ms; const char *chat_url; } ide_llama_config;
/* Borrowed explicit endpoints; no automatic network access or fallback. */
ide_provider ide_llama_provider(ide_llama_config *);
#endif
