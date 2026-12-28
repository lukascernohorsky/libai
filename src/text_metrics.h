/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TEXT_METRICS_H
#define LIBAI_TEXT_METRICS_H
#include "provider.h"
#include <stdint.h>

#define LIBAI_HAVE_TEXT_METRICS 1

/* Exact byte and LF counts; CRLF has one LF, lone CR has none.
 * Lines count LF-terminated lines plus a final nonempty unterminated
 * line. Neither Unicode graphemes, display rows nor tokens are inferred.
 * Zeroed state is ready for one synchronous chat or stream. */
typedef struct {
    size_t bytes,line_breaks;
    unsigned ends_with_lf,done,rejected;
} libai_text_meter;

typedef struct {
    size_t bytes,line_breaks,lines;
    unsigned ends_with_lf;
} libai_text_metrics;

static inline int libai_text_meter_reset(libai_text_meter *meter)
{
    if (!meter) return -1;
    *meter=(libai_text_meter){0};
    return 0;
}

static inline int libai_text_meter_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_meter *meter=arg;
    if (!meter) return -1;
    if (meter->rejected || meter->done) {
        meter->rejected=1;
        return -1;
    }
    if (event==IDE_PROVIDER_DONE && !text.len) {
        meter->done=1;
        return 0;
    }
    if (event!=IDE_PROVIDER_CONTENT || (!text.data && text.len) ||
        text.len>SIZE_MAX-meter->bytes || meter->line_breaks>meter->bytes) {
        meter->rejected=1;
        return -1;
    }
    size_t breaks=0;
    for (size_t i=0;i<text.len;++i) if (text.data[i]=='\n') ++breaks;
    meter->bytes+=text.len;
    meter->line_breaks+=breaks;
    if (text.len) meter->ends_with_lf=text.data[text.len-1]=='\n';
    return 0;
}

/* Return only complete measurements from a successful provider operation.
 * A known empty response has zero metrics. No text is retained. */
static inline int libai_text_meter_finish(const libai_text_meter *meter,
    ide_provider_result result,libai_text_metrics *out)
{
    if (!out) return -1;
    *out=(libai_text_metrics){0};
    if (!meter || result!=IDE_PROVIDER_OK || !meter->done || meter->rejected ||
        meter->line_breaks>meter->bytes ||
        (meter->ends_with_lf && !meter->line_breaks) ||
        (!meter->ends_with_lf && meter->bytes && meter->line_breaks==meter->bytes))
        return -1;
    out->bytes=meter->bytes;
    out->line_breaks=meter->line_breaks;
    out->lines=meter->line_breaks+(meter->bytes && !meter->ends_with_lf);
    out->ends_with_lf=meter->ends_with_lf;
    return 0;
}
#endif
