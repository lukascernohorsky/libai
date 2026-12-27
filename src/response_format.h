/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_RESPONSE_FORMAT_H
#define LIBAI_RESPONSE_FORMAT_H
#include "provider.h"
#define LIBAI_HAVE_JSON_OBJECT_RESPONSE 1
/* Text is zero/default and leaves the existing request and event behavior
 * unchanged. JSON_OBJECT is opt-in and requests a complete JSON object. */
typedef enum { LIBAI_RESPONSE_TEXT, LIBAI_RESPONSE_JSON_OBJECT } libai_response_format;
static inline int libai_response_format_valid(libai_response_format format)
{
    return format==LIBAI_RESPONSE_TEXT || format==LIBAI_RESPONSE_JSON_OBJECT;
}
#define LIBAI_JSON_OBJECT_MAX_TOKENS 1024u
/* Validate only an already-received, complete JSON object (no execution or
 * schema inference): 1 MiB, existing depth limit, 1024 parser tokens, and
 * no duplicate decoded keys at any depth. Preserve caller bytes. Invalid
 * syntax/shape or token/depth exhaustion is PROTOCOL; overlarge input is
 * LIMIT, NULL is INVALID, allocation failure is MEMORY. */
ide_provider_result libai_json_object_validate(ide_provider_text);
#endif
