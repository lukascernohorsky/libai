/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TEXT_METRICS_H
#define LIBAI_TEXT_METRICS_H
#include "provider.h"
#include "token_usage.h"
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

/* Validate restored/caller-provided state using the same byte and LF
 * invariants as a measured result, before every event and finish. */
static inline int libai_text_meter_valid(const libai_text_meter *meter)
{
    return meter && meter->ends_with_lf<=1u && meter->done<=1u &&
        meter->rejected<=1u && meter->line_breaks<=meter->bytes &&
        (!meter->ends_with_lf || meter->line_breaks) &&
        (meter->ends_with_lf || !meter->bytes || meter->line_breaks<meter->bytes);
}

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
    if (!libai_text_meter_valid(meter) || meter->rejected || meter->done) {
        meter->rejected=1;
        return -1;
    }
    if (event==IDE_PROVIDER_DONE && !text.len) {
        meter->done=1;
        return 0;
    }
    if (event!=IDE_PROVIDER_CONTENT || (!text.data && text.len) ||
        text.len>SIZE_MAX-meter->bytes) {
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
    if (!libai_text_meter_valid(meter) || result!=IDE_PROVIDER_OK ||
        !meter->done || meter->rejected)
        return -1;
    out->bytes=meter->bytes;
    out->line_breaks=meter->line_breaks;
    out->lines=meter->line_breaks+(meter->bytes && !meter->ends_with_lf);
    out->ends_with_lf=meter->ends_with_lf;
    return 0;
}

#define LIBAI_HAVE_TEXT_SUMMARY 1

/* Exact metrics for a period of completed responses, not a concatenated
 * transcript. Each nonempty unterminated response contributes its own final
 * logical line. Empty completions remain distinguishable from no data. */
typedef struct {
    size_t completions,empty_completions,lf_terminated;
    size_t bytes,line_breaks,lines;
} libai_text_summary;

static inline int libai_text_metrics_valid(const libai_text_metrics *m)
{
    if (!m || m->ends_with_lf>1u || m->line_breaks>m->bytes)
        return 0;
    if (!m->bytes)
        return !m->line_breaks && !m->lines && !m->ends_with_lf;
    if (m->ends_with_lf)
        return m->line_breaks && m->lines==m->line_breaks;
    return m->line_breaks<m->bytes && m->lines==m->line_breaks+1;
}

static inline int libai_text_summary_valid(const libai_text_summary *s)
{
    if (!s || s->empty_completions>s->completions)
        return 0;
    const size_t nonempty=s->completions-s->empty_completions;
    if (s->lf_terminated>nonempty || s->bytes<nonempty ||
        s->line_breaks<s->lf_terminated || s->line_breaks>s->bytes ||
        s->lines>s->bytes)
        return 0;
    if (!nonempty)
        return !s->bytes && !s->line_breaks && !s->lines;
    const size_t unterminated=nonempty-s->lf_terminated;
    return s->lines>=s->line_breaks &&
        s->lines-s->line_breaks==unterminated;
}

/* Combine disjoint periods. A zero-initialized period is the identity.
 * Refusal leaves the destination unchanged, including on overflow. */
static inline int libai_text_summary_merge(libai_text_summary *s,
    const libai_text_summary *other)
{
    if (!libai_text_summary_valid(s) || !libai_text_summary_valid(other) ||
        s==other ||
        other->completions>SIZE_MAX-s->completions ||
        other->empty_completions>SIZE_MAX-s->empty_completions ||
        other->lf_terminated>SIZE_MAX-s->lf_terminated ||
        other->bytes>SIZE_MAX-s->bytes ||
        other->line_breaks>SIZE_MAX-s->line_breaks ||
        other->lines>SIZE_MAX-s->lines)
        return -1;
    const libai_text_summary next={
        s->completions+other->completions,
        s->empty_completions+other->empty_completions,
        s->lf_terminated+other->lf_terminated,
        s->bytes+other->bytes,
        s->line_breaks+other->line_breaks,
        s->lines+other->lines
    };
    if (!libai_text_summary_valid(&next)) return -1;
    *s=next;
    return 0;
}

/* Pass the actual status from libai_text_meter_finish() or
 * libai_text_output_finish(), and add each completed response once.
 * A failed finish is never mistaken for a measured empty response. */
static inline int libai_text_summary_add(libai_text_summary *s,
    int finish_status,const libai_text_metrics *m)
{
    if (finish_status || !libai_text_metrics_valid(m)) return -1;
    const libai_text_summary one={
        1, m->bytes==0, m->ends_with_lf, m->bytes,
        m->line_breaks,m->lines
    };
    return libai_text_summary_merge(s,&one);
}

#define LIBAI_HAVE_RESPONSE_SUMMARY 1
/* A single accounting period for completed responses, including text
 * metrics and provider-reported token/cache measurements. Both halves
 * count the same completed operations. Initialize to all zero. */
typedef struct {
    libai_text_summary text;
    libai_cache_summary cache;
} libai_response_summary;

static inline int libai_response_summary_valid(const libai_response_summary *s)
{
    return s && libai_text_summary_valid(&s->text) &&
        libai_cache_summary_valid(&s->cache) &&
        s->text.completions==s->cache.usage.completions;
}

/* Add a completed response exactly once. Pass the real finish status
 * and its text metrics, plus provider-reported completion details;
 * use zero-initialized details when usage is unavailable. Neither
 * half changes on failure, inconsistent data, or overflow. */
static inline int libai_response_summary_add(libai_response_summary *s,
    int finish_status,const libai_text_metrics *m,
    const libai_completion_details *details)
{
    if (!libai_response_summary_valid(s) || !details ||
        !libai_token_usage_valid(details->usage))
        return -1;
    libai_response_summary next=*s;
    if (libai_text_summary_add(&next.text,finish_status,m) ||
        libai_cache_summary_add(&next.cache,details) ||
        !libai_response_summary_valid(&next))
        return -1;
    *s=next;
    return 0;
}

/* Combine disjoint periods; no completion identities are inferred.
 * Self-merge is invalid. All-or-nothing on either accounting side. */
static inline int libai_response_summary_merge(libai_response_summary *s,
    const libai_response_summary *other)
{
    if (!libai_response_summary_valid(s) ||
        !libai_response_summary_valid(other) || s==other)
        return -1;
    libai_response_summary next=*s;
    if (libai_text_summary_merge(&next.text,&other->text) ||
        libai_cache_summary_merge(&next.cache,&other->cache) ||
        !libai_response_summary_valid(&next))
        return -1;
    *s=next;
    return 0;
}

#define LIBAI_HAVE_UTF8_METRICS 1
/* Opt-in strict UTF-8 scalar measurement, not a grapheme or token count.
 * A zero-initialized meter accepts arbitrary byte fragmentation. Incomplete
 * scalars remain provisional; malformed UTF-8 rejects the whole operation.
 * Existing byte/LF accounting remains independent of text encoding. */
typedef struct {
    libai_text_meter text;
    size_t scalars;
    unsigned partial,pending,lower,upper;
} libai_utf8_meter;

typedef struct {
    libai_text_metrics text;
    size_t scalars;
} libai_utf8_metrics;

/* Each LF consumes one byte and one scalar; all remaining scalars take
 * between one and four bytes. Subtraction/division avoids multiplication
 * overflow even for restored large totals. */
static inline int libai_utf8_counts_valid(size_t bytes,size_t breaks,size_t scalars)
{
    if (breaks>scalars || scalars>bytes) return 0;
    bytes-=breaks;
    scalars-=breaks;
    return bytes/4+(bytes%4!=0)<=scalars;
}

static inline int libai_utf8_meter_valid(const libai_utf8_meter *meter)
{
    if (!meter || !libai_text_meter_valid(&meter->text) ||
        meter->partial>3u || meter->pending>3u ||
        meter->partial>meter->text.bytes ||
        meter->text.line_breaks>meter->text.bytes-meter->partial ||
        !libai_utf8_counts_valid(meter->text.bytes-meter->partial,
            meter->text.line_breaks,meter->scalars)) return 0;
    if (!meter->pending)
        return !meter->partial && !meter->lower && !meter->upper;
    if (!meter->partial || meter->partial+meter->pending>4u ||
        meter->text.done || meter->text.ends_with_lf) return 0;
    if (meter->lower==0x80u && meter->upper==0xbfu) return 1;
    if (meter->partial!=1u) return 0;
    if (meter->pending==2u)
        return (meter->lower==0xa0u && meter->upper==0xbfu) ||
            (meter->lower==0x80u && meter->upper==0x9fu);
    if (meter->pending==3u)
        return (meter->lower==0x90u && meter->upper==0xbfu) ||
            (meter->lower==0x80u && meter->upper==0x8fu);
    return 0;
}

static inline int libai_utf8_meter_reset(libai_utf8_meter *meter)
{
    if (!meter) return -1;
    *meter=(libai_utf8_meter){0};
    return 0;
}

/* Validate all bytes in an event before incorporating it. Reject overlong
 * encodings, surrogates, out-of-range scalars and unfinished sequences at
 * DONE. Embedded NUL is a valid scalar. No normalization is performed. */
static inline int libai_utf8_meter_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_utf8_meter *meter=arg;
    if (!meter) return -1;
    if (!libai_utf8_meter_valid(meter) || meter->text.done || meter->text.rejected ||
        (!text.data && text.len) || text.len>SIZE_MAX-meter->text.bytes)
        goto reject;
    libai_utf8_meter next=*meter;
    if (event==IDE_PROVIDER_DONE) {
        if (next.pending || text.len) goto reject;
        next.text.done=1;
    } else if (event==IDE_PROVIDER_CONTENT) {
        for (size_t i=0;i<text.len;++i) {
            unsigned ch=(unsigned char)text.data[i];
            if (next.pending) {
                if (ch<next.lower || ch>next.upper) goto reject;
                if (--next.pending) {
                    ++next.partial;
                    next.lower=0x80u;
                    next.upper=0xbfu;
                } else {
                    next.partial=next.lower=next.upper=0;
                    ++next.scalars;
                }
            } else if (ch<=0x7fu) {
                ++next.scalars;
                if (ch==10u) ++next.text.line_breaks;
            } else {
                next.partial=1;
                next.lower=0x80u;
                next.upper=0xbfu;
                if (ch>=0xc2u && ch<=0xdfu) next.pending=1;
                else if (ch>=0xe0u && ch<=0xefu) {
                    next.pending=2;
                    if (ch==0xe0u) next.lower=0xa0u;
                    if (ch==0xedu) next.upper=0x9fu;
                } else if (ch>=0xf0u && ch<=0xf4u) {
                    next.pending=3;
                    if (ch==0xf0u) next.lower=0x90u;
                    if (ch==0xf4u) next.upper=0x8fu;
                } else goto reject;
            }
        }
        next.text.bytes+=text.len;
        if (text.len) next.text.ends_with_lf=text.data[text.len-1]=='\n';
    } else goto reject;
    if (!libai_utf8_meter_valid(&next)) goto reject;
    *meter=next;
    return 0;
reject:
    meter->text.rejected=1;
    return -1;
}

static inline int libai_utf8_metrics_valid(const libai_utf8_metrics *metrics)
{
    return metrics && libai_text_metrics_valid(&metrics->text) &&
        libai_utf8_counts_valid(metrics->text.bytes,metrics->text.line_breaks,
            metrics->scalars);
}

static inline int libai_utf8_meter_finish(const libai_utf8_meter *meter,
    ide_provider_result result,libai_utf8_metrics *out)
{
    if (!out) return -1;
    *out=(libai_utf8_metrics){0};
    if (!libai_utf8_meter_valid(meter) || meter->pending ||
        libai_text_meter_finish(&meter->text,result,&out->text)) return -1;
    out->scalars=meter->scalars;
    return 0;
}

#define LIBAI_HAVE_UTF8_MEASURE 1
/* Measure a complete caller-owned UTF-8 byte view in one pass. Input
 * and result storage must not overlap. NULL with length zero is empty.
 * No bytes are retained and no provider is contacted. Refusal zeroes out. */
static inline int libai_utf8_measure(ide_provider_text text,libai_utf8_metrics *out)
{
    if (!out) return -1;
    *out=(libai_utf8_metrics){0};
    libai_utf8_meter meter={0};
    if (libai_utf8_meter_sink(IDE_PROVIDER_CONTENT,text,&meter) ||
        libai_utf8_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&meter))
        return -1;
    return libai_utf8_meter_finish(&meter,IDE_PROVIDER_OK,out);
}

#define LIBAI_HAVE_UTF8_PAGES 1
/* Incremental byte-budgeted presentation of a complete immutable UTF-8
 * response. The iterator borrows the caller's bytes and never owns or
 * copies them. Reinitialize if the response changes; the caller must keep
 * the backing bytes readable and unchanged through the iterator and all
 * returned views. Use begin before next and do not edit the cursor. */
typedef struct {
    ide_provider_text source;
    libai_utf8_metrics total;
    size_t byte_offset,scalar_offset;
    unsigned initialized;
} libai_utf8_page_iterator;

typedef struct {
    ide_provider_text text; /* borrowed length-delimited view, not a C string */
    libai_utf8_metrics metrics; /* measures this page, not the whole response */
    size_t byte_offset,scalar_offset;
    int last;
} libai_utf8_page;

typedef enum {
    LIBAI_UTF8_PAGE_OK, LIBAI_UTF8_PAGE_END,
    LIBAI_UTF8_PAGE_SHORT, LIBAI_UTF8_PAGE_INVALID
} libai_utf8_page_status;

/* Validate and measure the complete input once. NULL,0 is empty; invalid
 * input leaves the previous iterator unchanged. Output storage must be
 * independent of the source. No provider request, allocation or I/O. */
static inline int libai_utf8_page_begin(ide_provider_text source,
    libai_utf8_page_iterator *iterator)
{
    if (!iterator) return -1;
    libai_utf8_page_iterator next={.source=source,.initialized=1};
    if (libai_utf8_measure(source,&next.total)) return -1;
    *iterator=next;
    return 0;
}

/* Return the maximal nonempty page of whole UTF-8 scalar values that fits
 * byte_budget, advancing the cursor exactly once. Pages can be joined
 * byte-for-byte, including NUL, BOM and CR/LF. No normalization, grapheme
 * recognition, or display-width claim is made; page line counts are local
 * to each page and need not sum to the source line count. If the next
 * scalar cannot fit (even a zero budget), SHORT reports its exact byte
 * width through optional required and leaves both cursor and page intact.
 * END is returned at exhaustion, including empty input. END or INVALID
 * also leaves cursor and page intact. required, if supplied, is zero except
 * for SHORT. The iterator, output, optional required and source storage
 * must be independent. No rescan of the entire response per page. */
static inline libai_utf8_page_status libai_utf8_page_next(
    libai_utf8_page_iterator *iterator,size_t byte_budget,
    libai_utf8_page *page,size_t *required)
{
    if (required) *required=0;
    if (!iterator || !page || iterator->initialized!=1u ||
        !libai_utf8_metrics_valid(&iterator->total) ||
        iterator->source.len!=iterator->total.text.bytes ||
        (!iterator->source.data && iterator->source.len) ||
        iterator->byte_offset>iterator->source.len ||
        iterator->scalar_offset>iterator->total.scalars)
        return LIBAI_UTF8_PAGE_INVALID;
    const size_t start=iterator->byte_offset,len=iterator->source.len;
    if (start==len) return iterator->scalar_offset==iterator->total.scalars?
        LIBAI_UTF8_PAGE_END:LIBAI_UTF8_PAGE_INVALID;
    size_t at=start,scalars=0,breaks=0;
    while (at<len) {
        unsigned ch=(unsigned char)iterator->source.data[at];
        size_t width=ch<=0x7fu?1u:ch>=0xc2u && ch<=0xdfu?2u:
            ch>=0xe0u && ch<=0xefu?3u:ch>=0xf0u && ch<=0xf4u?4u:0u;
        /* The complete source was already validated by begin. Only visit
         * scalar starts; the backing bytes must stay immutable. */
        if (!width || width>len-at) return LIBAI_UTF8_PAGE_INVALID;
        if (width>byte_budget-(at-start)) {
            if (at!=start) break;
            if (required) *required=width;
            return LIBAI_UTF8_PAGE_SHORT;
        }
        ++scalars;
        if (ch==10u) ++breaks;
        at+=width;
    }
    if (scalars>iterator->total.scalars-iterator->scalar_offset ||
        (at==len && scalars!=iterator->total.scalars-iterator->scalar_offset))
        return LIBAI_UTF8_PAGE_INVALID;
    const unsigned lf=iterator->source.data[at-1]=='\n';
    libai_utf8_page next={.text={iterator->source.data+start,at-start},
        .metrics={{at-start,breaks,breaks+!lf,lf},scalars},
        .byte_offset=start,.scalar_offset=iterator->scalar_offset,.last=at==len};
    iterator->byte_offset=at;
    iterator->scalar_offset+=scalars;
    *page=next;
    return LIBAI_UTF8_PAGE_OK;
}

#define LIBAI_HAVE_UTF8_SUMMARY 1
/* Exact metrics for independent completed Unicode responses. This counts
 * scalar values, not normalized characters, glyphs or display width. */
typedef struct {
    libai_text_summary text;
    size_t scalars;
} libai_utf8_summary;

static inline int libai_utf8_summary_valid(const libai_utf8_summary *summary)
{
    return summary && libai_text_summary_valid(&summary->text) &&
        libai_utf8_counts_valid(summary->text.bytes,summary->text.line_breaks,
            summary->scalars) &&
        summary->text.completions-summary->text.empty_completions-
            summary->text.lf_terminated<=summary->scalars-summary->text.line_breaks;
}

/* Nonoverlapping periods only; self-merge, invalid counts and overflow
 * are rejected atomically. Source remains unchanged. */
static inline int libai_utf8_summary_merge(libai_utf8_summary *destination,
    const libai_utf8_summary *source)
{
    if (!libai_utf8_summary_valid(destination) || !libai_utf8_summary_valid(source) ||
        destination==source || source->scalars>SIZE_MAX-destination->scalars) return -1;
    libai_utf8_summary next=*destination;
    if (libai_text_summary_merge(&next.text,&source->text)) return -1;
    next.scalars+=source->scalars;
    if (!libai_utf8_summary_valid(&next)) return -1;
    *destination=next;
    return 0;
}

static inline int libai_utf8_summary_add(libai_utf8_summary *summary,
    int finish_status,const libai_utf8_metrics *metrics)
{
    if (!libai_utf8_summary_valid(summary) || finish_status ||
        !libai_utf8_metrics_valid(metrics) ||
        metrics->scalars>SIZE_MAX-summary->scalars) return -1;
    libai_utf8_summary next=*summary;
    if (libai_text_summary_add(&next.text,finish_status,&metrics->text)) return -1;
    next.scalars+=metrics->scalars;
    if (!libai_utf8_summary_valid(&next)) return -1;
    *summary=next;
    return 0;
}
#endif
