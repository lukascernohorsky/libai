/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TEXT_CAPTURE_H
#define LIBAI_TEXT_CAPTURE_H
#include "provider.h"
#include <string.h>

#define LIBAI_HAVE_TEXT_CAPTURE 1

/* Caller-owned buffer, valid until reset or the next capture. Length is
 * in bytes, excluding the convenience NUL. No allocation, decoding or
 * provider dispatch occurs here. Treat content as provisional until finish. */
typedef struct {
    char *data;
    size_t capacity,length;
    unsigned done,rejected;
} libai_text_capture;

/* A configured capture must describe a complete buffer and boolean
 * lifecycle state. The caller still owns valid backing storage. */
static inline int libai_text_capture_valid(const libai_text_capture *capture)
{
    return capture && capture->data && capture->capacity &&
        capture->done<=1u && capture->rejected<=1u &&
        capture->length<capture->capacity && !capture->data[capture->length];
}

static inline int libai_text_capture_init(libai_text_capture *capture,
    char *buffer,size_t capacity)
{
    if (!capture) return -1;
    *capture=(libai_text_capture){0};
    if (!buffer || !capacity) return -1;
    capture->data=buffer;
    capture->capacity=capacity;
    buffer[0]='\0';
    return 0;
}

static inline int libai_text_capture_reset(libai_text_capture *capture)
{
    if (!capture || !capture->data || !capture->capacity) return -1;
    capture->length=0;
    capture->done=capture->rejected=0;
    capture->data[0]='\0';
    return 0;
}

/* Standard synchronous chat/stream sink. Buffer and callback storage
 * must be disjoint; fragments are copied before the borrowed view expires.
 * Only CONTENT and one empty DONE are accepted. Overflow or another event
 * rejects the capture, never publishes a truncated response. */
static inline int libai_text_capture_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_capture *capture=arg;
    if (!capture || !capture->data || !capture->capacity) return -1;
    if (!libai_text_capture_valid(capture) || capture->rejected || capture->done) {
        capture->rejected=1;
        return -1;
    }
    if (event==IDE_PROVIDER_DONE && !text.len) {
        capture->done=1;
        return 0;
    }
    if (event!=IDE_PROVIDER_CONTENT || (!text.data && text.len) ||
        text.len>=capture->capacity-capture->length) {
        capture->rejected=1;
        return -1;
    }
    if (text.len) memcpy(capture->data+capture->length,text.data,text.len);
    capture->length+=text.len;
    capture->data[capture->length]='\0';
    return 0;
}

/* Call only after synchronous provider return, with the actual result.
 * Successful DONE alone is not sufficient. Failed or incomplete captures
 * discard their content and return no view; successful empty text is a
 * valid zero-length view. A failed operation requires reset before reuse. */
static inline int libai_text_capture_finish(libai_text_capture *capture,
    ide_provider_result result,ide_provider_text *out)
{
    if (!out) return -1;
    *out=(ide_provider_text){0};
    if (!capture || !capture->data || !capture->capacity) return -1;
    if (!libai_text_capture_valid(capture) || result!=IDE_PROVIDER_OK ||
        !capture->done || capture->rejected) {
        capture->length=0;
        capture->data[0]='\0';
        capture->rejected=1;
        return -1;
    }
    *out=(ide_provider_text){capture->data,capture->length};
    return 0;
}
#define LIBAI_HAVE_TEXT_CAPTURE_TEE 1
/* Deliver the same accepted visible content to the application's live
 * display sink while retaining a final copy. Both are synchronous and
 * the observer still treats events as provisional until provider return.
 * If either sink rejects, the capture cannot publish a successful view. */
typedef struct {
    libai_text_capture *capture;
    ide_provider_sink observer;
    void *observer_context;
} libai_text_capture_tee;

static inline int libai_text_capture_tee_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_capture_tee *tee=arg;
    if (!tee || !tee->capture) return -1;
    if (!tee->observer) {
        tee->capture->rejected=1;
        return -1;
    }
    if (libai_text_capture_sink(event,text,tee->capture)) return -1;
    if (tee->observer(event,text,tee->observer_context)) {
        tee->capture->rejected=1;
        return -1;
    }
    return 0;
}
#endif
