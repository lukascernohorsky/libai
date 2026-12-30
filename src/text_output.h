/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TEXT_OUTPUT_H
#define LIBAI_TEXT_OUTPUT_H
#include "text_capture.h"
#include "text_metrics.h"

#define LIBAI_HAVE_TEXT_OUTPUT 1

/* One synchronous operation with exact metrics, optional final copy and
 * optional live display observer. All storage is owned by the caller.
 * The observer receives borrowed fragments only for the callback lifetime. */
typedef struct {
    libai_text_capture capture;
    libai_text_meter meter;
    ide_provider_sink observer;
    void *observer_context;
    unsigned initialized;
} libai_text_output;

typedef struct {
    ide_provider_text text; /* NULL when capture was not requested */
    libai_text_metrics metrics;
    unsigned has_text;
} libai_text_output_result;

/* Pass NULL,0 for metrics/display without retained text, or a non-null
 * buffer with capacity including the terminating NUL. The observer may
 * be NULL. No allocation, request dispatch or text interpretation. */
static inline int libai_text_output_init(libai_text_output *output,
    char *buffer,size_t capacity,ide_provider_sink observer,void *context)
{
    if (!output) return -1;
    *output=(libai_text_output){0};
    if ((buffer!=NULL)!=(capacity!=0)) return -1;
    if (buffer && libai_text_capture_init(&output->capture,buffer,capacity)) return -1;
    output->observer=observer;
    output->observer_context=context;
    output->initialized=1;
    return 0;
}

/* Capture and metering describe the same accepted stream. Metrics-only
 * sessions have no capture configuration or capture state. */
static inline int libai_text_output_valid(const libai_text_output *output)
{
    if (!output || output->initialized!=1u || !libai_text_meter_valid(&output->meter))
        return 0;
    const libai_text_capture *c=&output->capture;
    if (!c->data) return !c->capacity && !c->length && !c->done && !c->rejected;
    return libai_text_capture_valid(c) && c->length==output->meter.bytes &&
        c->done==output->meter.done && c->rejected==output->meter.rejected;
}

/* Retain configuration and invalidate the preceding output view. The
 * application's observer is responsible for resetting its own state. */
static inline int libai_text_output_reset(libai_text_output *output)
{
    if (!output || output->initialized!=1u) return -1;
    if (output->capture.data) {
        if (libai_text_capture_reset(&output->capture)) return -1;
    } else {
        if (output->capture.capacity) return -1;
        output->capture=(libai_text_capture){0};
    }
    return libai_text_meter_reset(&output->meter);
}

/* Both collectors accept before forwarding to the observer. On refusal,
 * neither completed metrics nor captured text will be published, although
 * the observer may already have displayed earlier provisional content. */
static inline int libai_text_output_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_output *output=arg;
    if (!output || output->initialized!=1u) return -1;
    if (!libai_text_output_valid(output) || output->meter.rejected ||
        (output->capture.data &&
        libai_text_capture_sink(event,text,&output->capture)) ||
        libai_text_meter_sink(event,text,&output->meter) ||
        (output->observer &&
        output->observer(event,text,output->observer_context))) {
        output->meter.rejected=1;
        if (output->capture.data) output->capture.rejected=1;
        return -1;
    }
    return 0;
}

/* Publish both results together only after actual successful provider
 * return and DONE. Failed results are all zero, never partial totals.
 * Successful capture of empty text has has_text=1 and a non-null view;
 * metrics-only success has has_text=0 even when bytes were observed. */
static inline int libai_text_output_finish(libai_text_output *output,
    ide_provider_result result,libai_text_output_result *out)
{
    if (!out) return -1;
    *out=(libai_text_output_result){0};
    if (!output || output->initialized!=1u) return -1;
    libai_text_output_result completed={0};
    int failed=!libai_text_output_valid(output) || libai_text_meter_finish(&output->meter,result,&completed.metrics);
    if (output->capture.data) {
        if (libai_text_capture_finish(&output->capture,
            failed?IDE_PROVIDER_FAILED:result,&completed.text))
            failed=-1;
        else {
            completed.has_text=1;
            if (completed.text.len!=completed.metrics.bytes) failed=-1;
        }
    }
    if (failed) {
        output->meter.rejected=1;
        if (output->capture.data) {
            ide_provider_text ignored;
            (void)libai_text_capture_finish(&output->capture,IDE_PROVIDER_FAILED,&ignored);
        }
        return -1;
    }
    *out=completed;
    return 0;
}
#endif
