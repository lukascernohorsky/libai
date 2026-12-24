/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_HTTP_H
#define IDE_HTTP_H
#include <stddef.h>
#include "cancel.h"
typedef int (*ide_http_sink)(const char *,size_t,void *);
typedef enum { IDE_HTTP_OK, IDE_HTTP_INVALID, IDE_HTTP_TRANSPORT,
    IDE_HTTP_STATUS, IDE_HTTP_LIMIT, IDE_HTTP_SINK, IDE_HTTP_CANCELLED, IDE_HTTP_TIMEOUT } ide_http_result;
/* Initialize once before starting threads; cleanup after all requests.
 * Requests are synchronous; use a worker for GUI integration.
 * NULL body selects GET; non-NULL selects POST with JSON content type.
 * Sink receives arbitrary successful-response chunks; non-2xx bodies are discarded.
 * Discard partial data on failure. No redirects, proxies or retries. */
int ide_http_init(void);
void ide_http_cleanup(void);
/* Borrowed runtime TLS backend description; NULL if unavailable. */
const char *ide_http_tls_backend(void);
ide_http_result ide_http_request(const char *url,const char *body,size_t len,
    long timeout_ms,size_t max_response,ide_http_sink sink,void *arg,long *status);
ide_http_result ide_http_request_cancel(const char *url,const char *body,size_t len,
    long timeout_ms,size_t max_response,ide_http_sink sink,void *arg,long *status,
    const ide_cancel *cancel);
#endif
