/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_OLLAMA_TAGS_H
#define IDE_OLLAMA_TAGS_H
#include "provider.h"
/* Explicit, borrowed full /api/tags and /api/chat URLs; caller initializes HTTP globally.
 * No requests until an operation is explicitly dispatched. */
typedef struct { const char *tags_url; long timeout_ms; const char *chat_url; } ide_ollama_config;
ide_provider ide_ollama_provider(ide_ollama_config *);
/* Prefer each entry's name, or its model identifier when name is absent. */
ide_provider_result ide_ollama_tags_decode(const char *, size_t, ide_provider_sink, void *);
#endif
