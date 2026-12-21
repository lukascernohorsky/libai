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
#endif
