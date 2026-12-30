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

#define LIBAI_HAVE_TEXT_COMPLETION_EXECUTE 1
/* One complete UTF-8 reply with its provider-reported token counts. The
 * optional view borrows the collector's capture buffer. Failure clears
 * text, metrics and token counts while retaining the provider error. */
typedef struct {
    libai_text_output_result output;
    size_t scalars;
    libai_token_usage usage;
    ide_provider_error error;
} libai_text_completion;

typedef struct {
    libai_text_output *output;
    libai_utf8_meter unicode;
} libai_text_completion_state;

static inline int libai_text_completion_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_text_completion_state *state=arg;
    if (libai_utf8_meter_sink(event,text,&state->unicode)) return -1;
    return libai_text_output_sink(event,text,state->output);
}

/* Execute exactly one explicit CHAT or STREAM. The collector, request
 * input, capture buffer, and result must be independent; optional request
 * usage/error mirrors may refer to completion.usage/completion.error.
 * The live observer may see provisional fragments before failure. */
static inline ide_provider_result libai_text_completion_execute(
    const ide_provider *provider,const ide_provider_request *request,
    libai_text_output *output,libai_text_completion *completion)
{
    libai_text_completion next={0};
    ide_provider_result result=IDE_PROVIDER_INVALID;
    if (completion) *completion=next;
    if (request && request->usage) *request->usage=(libai_token_usage){0};
    if (request && request->error) *request->error=(ide_provider_error){IDE_PROVIDER_INVALID,0};
    if (!completion || !output || libai_text_output_reset(output)) goto done;
    if (!request || (request->operation!=IDE_PROVIDER_CHAT &&
        request->operation!=IDE_PROVIDER_STREAM)) goto done;
    ide_provider_request local=*request;
    local.usage=&next.usage;
    local.error=&next.error;
    libai_text_completion_state state={.output=output};
    result=ide_provider_execute(provider,&local,libai_text_completion_sink,&state);
    if (ide_cancelled(request->cancel)) result=IDE_PROVIDER_CANCELLED;
    if (result==IDE_PROVIDER_OK || result==IDE_PROVIDER_SINK) {
        if (state.unicode.text.rejected) result=IDE_PROVIDER_PROTOCOL;
        else if (result==IDE_PROVIDER_OK && output->meter.rejected) result=IDE_PROVIDER_SINK;
    }
    libai_utf8_metrics unicode={0};
    if (result==IDE_PROVIDER_OK &&
        (!libai_token_usage_valid(next.usage) ||
         libai_utf8_meter_finish(&state.unicode,result,&unicode))) result=IDE_PROVIDER_PROTOCOL;
    if (libai_text_output_finish(output,result,&next.output) &&
        result==IDE_PROVIDER_OK) result=IDE_PROVIDER_PROTOCOL;
    if (result==IDE_PROVIDER_OK) {
        next.scalars=unicode.scalars;
        if (!(next.usage.known & LIBAI_USAGE_INPUT)) next.usage.input=0;
        if (!(next.usage.known & LIBAI_USAGE_OUTPUT)) next.usage.output=0;
    }
done:
    if (result!=IDE_PROVIDER_OK) {
        next.output=(libai_text_output_result){0};
        next.scalars=0;
        next.usage=(libai_token_usage){0};
    }
    next.error.code=result;
    if (result!=IDE_PROVIDER_HTTP_STATUS) next.error.http_status=0;
    if (completion) *completion=next;
    if (request && request->usage) *request->usage=next.usage;
    if (request && request->error) *request->error=next.error;
    return result;
}

#define LIBAI_HAVE_TEXT_COMPLETION_SUMMARY 1
/* A caller-owned, zero-initialized period containing the same successful
 * completions in both halves. Accounting never retains response text. */
typedef struct {
    libai_utf8_summary unicode;
    libai_usage_summary usage;
} libai_text_completion_summary;

static inline int libai_text_completion_summary_valid(
    const libai_text_completion_summary *summary)
{
    return summary && libai_utf8_summary_valid(&summary->unicode) &&
        libai_usage_summary_valid(&summary->usage) &&
        summary->unicode.text.completions==summary->usage.completions;
}

/* Supply the actual execute return value, not just the error field (a
 * zero-initialized completion is not evidence that a call succeeded).
 * Consume each successful result once before resetting its collector.
 * Validate the borrowed view's shape, but do not read its data. Unknown
 * token counts remain distinct from measured zero. Commit both halves
 * or neither; malformed input and arithmetic overflow leave the prior
 * period unchanged. */
static inline int libai_text_completion_summary_add(
    libai_text_completion_summary *summary,ide_provider_result result,
    const libai_text_completion *completion)
{
    if (!libai_text_completion_summary_valid(summary) ||
        result!=IDE_PROVIDER_OK || !completion ||
        completion->error.code!=IDE_PROVIDER_OK ||
        completion->error.http_status || completion->output.has_text>1u)
        return -1;
    const libai_text_output_result *output=&completion->output;
    if (output->has_text) {
        if (!output->text.data || output->text.len!=output->metrics.bytes)
            return -1;
    } else if (output->text.data || output->text.len) return -1;
    const libai_utf8_metrics metrics={output->metrics,completion->scalars};
    libai_text_completion_summary next=*summary;
    if (libai_utf8_summary_add(&next.unicode,0,&metrics) ||
        libai_usage_summary_add(&next.usage,completion->usage) ||
        !libai_text_completion_summary_valid(&next))
        return -1;
    *summary=next;
    return 0;
}

/* Merge disjoint periods only. No completion identity or provider identity
 * is inferred. The source remains unchanged; neither half changes if
 * the merge cannot be represented, including on self-merge. */
static inline int libai_text_completion_summary_merge(
    libai_text_completion_summary *destination,
    const libai_text_completion_summary *source)
{
    if (!libai_text_completion_summary_valid(destination) ||
        !libai_text_completion_summary_valid(source) || destination==source)
        return -1;
    libai_text_completion_summary next=*destination;
    if (libai_utf8_summary_merge(&next.unicode,&source->unicode) ||
        libai_usage_summary_merge(&next.usage,&source->usage) ||
        !libai_text_completion_summary_valid(&next))
        return -1;
    *destination=next;
    return 0;
}

#define LIBAI_HAVE_TEXT_COMPLETION_SNAPSHOT 1
typedef enum {
    LIBAI_TEXT_SNAPSHOT_OK, LIBAI_TEXT_SNAPSHOT_INVALID,
    LIBAI_TEXT_SNAPSHOT_UNCAPTURED, LIBAI_TEXT_SNAPSHOT_SHORT
} libai_text_snapshot_status;

/* Retain a successful completion independently of its reusable collector.
 * Call while source->output.text references live readable bytes. Source
 * including its captured bytes, destination, buffer and optional required
 * storage must be independent. Destination and buffer are unchanged on
 * refusal. NULL,0 with an independent destination queries capacity including
 * a convenience NUL; required is zero on invalid/uncaptured completion.
 * No request dispatch; the destination borrows only the supplied buffer. */
static inline libai_text_snapshot_status libai_text_completion_snapshot(
    ide_provider_result result,const libai_text_completion *source,
    char *buffer,size_t capacity,libai_text_completion *destination,size_t *required)
{
    if (required) *required=0;
    if (result!=IDE_PROVIDER_OK || !source || !destination || source==destination ||
        (!buffer && capacity) || source->error.code!=IDE_PROVIDER_OK ||
        source->error.http_status || source->output.has_text>1u ||
        !libai_token_usage_valid(source->usage))
        return LIBAI_TEXT_SNAPSHOT_INVALID;
    const libai_text_output_result *o=&source->output;
    const libai_utf8_metrics declared={o->metrics,source->scalars};
    if (!libai_utf8_metrics_valid(&declared)) return LIBAI_TEXT_SNAPSHOT_INVALID;
    if (!o->has_text) return (o->text.data || o->text.len)?
        LIBAI_TEXT_SNAPSHOT_INVALID:LIBAI_TEXT_SNAPSHOT_UNCAPTURED;
    if (!o->text.data || o->text.len!=o->metrics.bytes || o->text.len==SIZE_MAX)
        return LIBAI_TEXT_SNAPSHOT_INVALID;
    libai_utf8_meter meter={0};
    libai_utf8_metrics measured;
    if (libai_utf8_meter_sink(IDE_PROVIDER_CONTENT,o->text,&meter) ||
        libai_utf8_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&meter) ||
        libai_utf8_meter_finish(&meter,IDE_PROVIDER_OK,&measured) ||
        measured.scalars!=declared.scalars || measured.text.bytes!=declared.text.bytes ||
        measured.text.lines!=declared.text.lines ||
        measured.text.line_breaks!=declared.text.line_breaks ||
        measured.text.ends_with_lf!=declared.text.ends_with_lf)
        return LIBAI_TEXT_SNAPSHOT_INVALID;
    const size_t need=o->text.len+1;
    if (required) *required=need;
    if (capacity<need) return LIBAI_TEXT_SNAPSHOT_SHORT;
    libai_text_completion next=*source;
    if (!(next.usage.known & LIBAI_USAGE_INPUT)) next.usage.input=0;
    if (!(next.usage.known & LIBAI_USAGE_OUTPUT)) next.usage.output=0;
    if (o->text.len) memcpy(buffer,o->text.data,o->text.len);
    buffer[o->text.len]='\0';
    next.output.text.data=buffer;
    *destination=next;
    return LIBAI_TEXT_SNAPSHOT_OK;
}
#endif
