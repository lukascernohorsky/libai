/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_CONTEXT_ESTIMATE_H
#define LIBAI_CONTEXT_ESTIMATE_H
#include <stddef.h>
#include <string.h>
#include "token_usage.h"
#include "provider.h"
#include "text_metrics.h"
/* Heuristic only: not a tokenizer or a guaranteed upper bound. */
static inline size_t libai_estimate_tokens(size_t bytes)
{
    return bytes/4 + (bytes%4 != 0);
}
/* Scale by observed tokens/bytes; zero sample means unavailable.
 * Reject overflow rather than reporting a misleading estimate. */
static inline int libai_estimate_calibrated(size_t bytes,size_t sample_bytes,
    size_t sample_tokens,size_t *out)
{
    if (!out) return -1;
    *out=0;
    if (!sample_bytes || !sample_tokens) return -1;
    if (bytes<=SIZE_MAX/sample_tokens) {
        size_t product=bytes*sample_tokens;
        *out=product/sample_bytes+(product%sample_bytes!=0);
        return 0;
    }
    /* Long multiply/divide: for each prefix of bytes, maintain the exact
     * quotient and a remainder smaller than sample_bytes. Doubling or
     * adding remainders uses subtraction to avoid an overflowing sum.
     * Only reject if the final rounded quotient cannot fit in size_t. */
    size_t addq=sample_tokens/sample_bytes, addr=sample_tokens%sample_bytes;
    size_t q=0,r=0,bit=1;
    while (bit<=bytes/2) bit*=2;
    for (;bit;bit>>=1) {
        size_t carry=r>=sample_bytes-r;
        r=carry ? r-(sample_bytes-r) : r+r;
        if (q>(SIZE_MAX-carry)/2) return -1;
        q=q*2+carry;
        if (bytes&bit) {
            if (q>SIZE_MAX-addq) return -1;
            q+=addq;
            if (r>=sample_bytes-addr) {
                r-=sample_bytes-addr;
                if (q==SIZE_MAX) return -1;
                ++q;
            } else {
                r+=addr;
            }
        }
    }
    if (r) {
        if (q==SIZE_MAX) return -1;
        ++q;
    }
    *out=q;
    return 0;
}

#define LIBAI_HAVE_CONTEXT_PROMPT_SIZE 1
/* Content-only byte and message counts for an ordinary text conversation.
 * The role totals partition the overall totals. Empty messages contribute
 * one message and zero bytes. */
typedef struct {
    size_t messages,text_bytes;
    size_t system_messages,system_bytes;
    size_t user_messages,user_bytes;
    size_t assistant_messages,assistant_bytes;
} libai_context_prompt_size;

/* Measure explicit content lengths (including UTF-8 bytes) in a caller's
 * already assembled message list. Does not read the text bytes, encode JSON,
 * count a model ID, role names, terminators or provider framing, or estimate
 * tokens. A NULL list is allowed for zero messages. Invalid input or an
 * unrepresentable total returns -1 with a zeroed result. This local metric
 * does not establish that a provider would accept the request. */
static inline int libai_context_measure_prompt(const ide_provider_message *messages,
    size_t count,libai_context_prompt_size *out)
{
    if (!out) return -1;
    *out=(libai_context_prompt_size){0};
    if (!messages && count) return -1;
    libai_context_prompt_size size={0};
    for (size_t i=0;i<count;++i) {
        const ide_provider_message *msg=&messages[i];
        size_t bytes=msg->content.len;
        if ((!msg->content.data && bytes) || bytes>SIZE_MAX-size.text_bytes)
            return -1;
        switch (msg->role) {
        case IDE_PROVIDER_SYSTEM:
            ++size.system_messages;
            size.system_bytes+=bytes;
            break;
        case IDE_PROVIDER_USER:
            ++size.user_messages;
            size.user_bytes+=bytes;
            break;
        case IDE_PROVIDER_ASSISTANT:
            ++size.assistant_messages;
            size.assistant_bytes+=bytes;
            break;
        default: return -1;
        }
        ++size.messages;
        size.text_bytes+=bytes;
    }
    *out=size;
    return 0;
}

#define LIBAI_HAVE_CONTEXT_PROMPT_SIZE_MERGE 1
/* Role partitions describe the same whole messages. Empty messages are
 * legitimate, but bytes cannot belong to a role without messages. */
static inline int libai_context_prompt_size_valid(const libai_context_prompt_size *p)
{
    return p && p->system_messages<=p->messages &&
        p->user_messages<=p->messages-p->system_messages &&
        p->assistant_messages==p->messages-p->system_messages-p->user_messages &&
        p->system_bytes<=p->text_bytes &&
        p->user_bytes<=p->text_bytes-p->system_bytes &&
        p->assistant_bytes==p->text_bytes-p->system_bytes-p->user_bytes &&
        (p->system_messages || !p->system_bytes) &&
        (p->user_messages || !p->user_bytes) &&
        (p->assistant_messages || !p->assistant_bytes);
}

/* Combine independent complete message lists, such as a retained system
 * prompt and newly assembled history. No ordering or identity is inferred.
 * Source and rejected destination remain unchanged; empty lists are identity. */
static inline int libai_context_prompt_size_merge(libai_context_prompt_size *p,
    const libai_context_prompt_size *other)
{
    if (!libai_context_prompt_size_valid(p) || !libai_context_prompt_size_valid(other) ||
        p==other || other->messages>SIZE_MAX-p->messages ||
        other->text_bytes>SIZE_MAX-p->text_bytes) return -1;
    const libai_context_prompt_size next={
        p->messages+other->messages,p->text_bytes+other->text_bytes,
        p->system_messages+other->system_messages,p->system_bytes+other->system_bytes,
        p->user_messages+other->user_messages,p->user_bytes+other->user_bytes,
        p->assistant_messages+other->assistant_messages,p->assistant_bytes+other->assistant_bytes
    };
    *p=next;
    return 0;
}

#define LIBAI_HAVE_CONTEXT_PROMPT_UTF8_SIZE 1
/* Opt-in strict Unicode scalar totals by role, alongside the exact byte
 * and message counts. These are content measurements, not token estimates,
 * grapheme counts, or validation of a provider's request format. */
typedef struct {
    libai_context_prompt_size size;
    size_t scalars,system_scalars,user_scalars,assistant_scalars;
} libai_context_prompt_utf8_size;

static inline int libai_context_prompt_utf8_size_valid(const libai_context_prompt_utf8_size *p)
{
    return p && libai_context_prompt_size_valid(&p->size) &&
        libai_utf8_counts_valid(p->size.text_bytes,0,p->scalars) &&
        libai_utf8_counts_valid(p->size.system_bytes,0,p->system_scalars) &&
        libai_utf8_counts_valid(p->size.user_bytes,0,p->user_scalars) &&
        libai_utf8_counts_valid(p->size.assistant_bytes,0,p->assistant_scalars) &&
        p->system_scalars<=p->scalars &&
        p->user_scalars<=p->scalars-p->system_scalars &&
        p->assistant_scalars==p->scalars-p->system_scalars-p->user_scalars;
}

/* Validate all message metadata and lengths before reading content. Each
 * message must independently contain complete strict UTF-8. A scalar
 * cannot start in one message and finish in another. No framing or model
 * IDs are counted. The ordinary length-only helper remains independent
 * of encoding. Caller-owned bytes must be valid storage for their lengths. */
static inline int libai_context_measure_prompt_utf8(const ide_provider_message *messages,
    size_t count,libai_context_prompt_utf8_size *out)
{
    if (!out) return -1;
    *out=(libai_context_prompt_utf8_size){0};
    libai_context_prompt_utf8_size next={0};
    if (libai_context_measure_prompt(messages,count,&next.size)) return -1;
    for (size_t i=0;i<count;++i) {
        const ide_provider_message *msg=&messages[i];
        libai_utf8_metrics metrics;
        if (libai_utf8_measure(msg->content,&metrics)) return -1;
        switch (msg->role) {
        case IDE_PROVIDER_SYSTEM: next.system_scalars+=metrics.scalars; break;
        case IDE_PROVIDER_USER: next.user_scalars+=metrics.scalars; break;
        case IDE_PROVIDER_ASSISTANT: next.assistant_scalars+=metrics.scalars; break;
        default: return -1;
        }
        next.scalars+=metrics.scalars;
    }
    if (!libai_context_prompt_utf8_size_valid(&next)) return -1;
    *out=next;
    return 0;
}

static inline int libai_context_prompt_utf8_size_merge(libai_context_prompt_utf8_size *p,
    const libai_context_prompt_utf8_size *other)
{
    if (!libai_context_prompt_utf8_size_valid(p) ||
        !libai_context_prompt_utf8_size_valid(other) || p==other ||
        other->scalars>SIZE_MAX-p->scalars) return -1;
    libai_context_prompt_utf8_size next=*p;
    if (libai_context_prompt_size_merge(&next.size,&other->size)) return -1;
    next.scalars+=other->scalars;
    next.system_scalars+=other->system_scalars;
    next.user_scalars+=other->user_scalars;
    next.assistant_scalars+=other->assistant_scalars;
    if (!libai_context_prompt_utf8_size_valid(&next)) return -1;
    *p=next;
    return 0;
}

#define LIBAI_HAVE_CONVERSATION_SNAPSHOT 1
/* Local complete conversation snapshot sizing: original message count and
 * role-specific content bytes/scalars, plus one convenience NUL per copied
 * message. No wire format, model, runtime or provider request is inferred. */
typedef struct {
    libai_context_prompt_utf8_size prompt;
    size_t storage_bytes;
} libai_conversation_snapshot_size;

static inline int libai_conversation_snapshot_size_valid(
    const libai_conversation_snapshot_size *size)
{
    return size && libai_context_prompt_utf8_size_valid(&size->prompt) &&
        size->prompt.size.messages<=SIZE_MAX/sizeof(ide_provider_message) &&
        size->prompt.size.messages<=SIZE_MAX-size->prompt.size.text_bytes &&
        size->storage_bytes==size->prompt.size.text_bytes+size->prompt.size.messages;
}

/* Validate the full list and compute the storage requirement without
 * copying or allocating. Metadata and terminator overhead are checked
 * before reading content. Each complete message must be valid UTF-8;
 * arbitrary order, repeated roles, empty messages and embedded NUL are
 * supported. The input must describe readable caller-owned storage,
 * independent of out. Invalid input clears the size output. */
static inline int libai_conversation_snapshot_measure(
    const ide_provider_message *messages,size_t count,
    libai_conversation_snapshot_size *out)
{
    if (!out) return -1;
    *out=(libai_conversation_snapshot_size){0};
    libai_context_prompt_size bytes={0};
    if (count>SIZE_MAX/sizeof(ide_provider_message) ||
        libai_context_measure_prompt(messages,count,&bytes) ||
        count>SIZE_MAX-bytes.text_bytes) return -1;
    libai_conversation_snapshot_size measured={0};
    if (libai_context_measure_prompt_utf8(messages,count,&measured.prompt))
        return -1;
    measured.storage_bytes=bytes.text_bytes+count;
    if (!libai_conversation_snapshot_size_valid(&measured)) return -1;
    *out=measured;
    return 0;
}

/* A published snapshot borrows the caller's independent entry and byte
 * buffers, never the source conversation. The caller owns both buffers
 * and must leave them unchanged and readable while any snapshot or page
 * views remain in use. An empty snapshot has NULL messages and count 0. */
typedef struct {
    const ide_provider_message *messages;
    size_t count;
    libai_conversation_snapshot_size size;
} libai_conversation_snapshot;

typedef enum {
    LIBAI_CONVERSATION_SNAPSHOT_OK, LIBAI_CONVERSATION_SNAPSHOT_SHORT,
    LIBAI_CONVERSATION_SNAPSHOT_INVALID
} libai_conversation_snapshot_status;

/* Copy a complete validated message list into caller-owned entry and text
 * buffers. Publish only after all capacity and input checks pass. Entries
 * retain the original roles/order, with length-delimited content and one
 * NUL after each message. An empty message has its own terminator. All
 * source data, entry/text buffers, output and optional required must be
 * disjoint and stable during the call. On SHORT or INVALID the buffers
 * and previous snapshot are unchanged; optional required describes both
 * capacities on OK/SHORT and is zero on INVALID. Use NULL with zero capacity
 * for either buffer to query; a zero-count source succeeds without storage.
 * No allocation, I/O, provider calls, request limits or normalization. */
static inline libai_conversation_snapshot_status libai_conversation_snapshot_copy(
    const ide_provider_message *messages,size_t count,
    ide_provider_message *entries,size_t entry_capacity,
    char *storage,size_t storage_capacity,
    libai_conversation_snapshot *out,libai_conversation_snapshot_size *required)
{
    if (required) *required=(libai_conversation_snapshot_size){0};
    if (!out || (!entries && entry_capacity) || (!storage && storage_capacity))
        return LIBAI_CONVERSATION_SNAPSHOT_INVALID;
    libai_conversation_snapshot_size measured={0};
    if (libai_conversation_snapshot_measure(messages,count,&measured))
        return LIBAI_CONVERSATION_SNAPSHOT_INVALID;
    if (required) *required=measured;
    if (entry_capacity<count || storage_capacity<measured.storage_bytes)
        return LIBAI_CONVERSATION_SNAPSHOT_SHORT;
    /* The complete list is already validated and sized. Copying these
     * independent, sufficient buffers needs no more fallible operations. */
    size_t offset=0;
    for (size_t i=0;i<count;++i) {
        ide_provider_text text=messages[i].content;
        if (text.len) memcpy(storage+offset,text.data,text.len);
        storage[offset+text.len]='\0';
        entries[i]=(ide_provider_message){messages[i].role,{storage+offset,text.len}};
        offset+=text.len+1;
    }
    *out=(libai_conversation_snapshot){count?entries:NULL,count,measured};
    return LIBAI_CONVERSATION_SNAPSHOT_OK;
}

#define LIBAI_HAVE_CONVERSATION_SNAPSHOT_PAGE 1
/* Read-only message page in the snapshot's original order. The page's
 * local metrics cover just these complete messages; use snapshot.size
 * for whole-conversation totals. offset is the global message index. */
typedef struct {
    const ide_provider_message *messages;
    size_t offset,count;
    libai_context_prompt_utf8_size size;
    int last;
} libai_conversation_page;

/* Borrow at most maximum complete messages starting at offset, without
 * copying them, and measure only that page's local content. Bounds past
 * the end clamp to snapshot.count; maximum zero yields an empty page.
 * An empty page has NULL messages. last indicates the end of the snapshot
 * is reached, even for an empty/out-of-range page. Input snapshot and
 * backing storage must be the immutable output of snapshot_copy. Page
 * lifetime is the same as the snapshot. Output must be independent of the
 * snapshot and its buffers. Invalid input leaves out unchanged; no provider
 * access, role reordering, selection or persistent cursor. */
static inline int libai_conversation_snapshot_page(
    const libai_conversation_snapshot *snapshot,size_t offset,size_t maximum,
    libai_conversation_page *out)
{
    if (!out || !snapshot || !libai_conversation_snapshot_size_valid(&snapshot->size) ||
        snapshot->count!=snapshot->size.prompt.size.messages ||
        ((snapshot->messages==NULL)!=(snapshot->count==0))) return -1;
    libai_conversation_page page={0};
    page.offset=offset<snapshot->count?offset:snapshot->count;
    size_t available=snapshot->count-page.offset;
    page.count=maximum<available?maximum:available;
    if (page.count) page.messages=snapshot->messages+page.offset;
    page.last=page.count==available;
    if (libai_context_measure_prompt_utf8(page.messages,page.count,&page.size)) return -1;
    *out=page;
    return 0;
}

#define LIBAI_HAVE_CONTEXT_CALIBRATION 1
/* Caller-owned observations for one model and comparable prompt format.
 * The caller supplies text byte counts corresponding to measured input
 * tokens; zero initialize (or reset) when the model or format changes. */
typedef struct {
    size_t samples,text_bytes,input_tokens;
} libai_context_calibration;

/* Every incorporated sample has at least one text byte. An empty
 * calibration has no observations or accumulated measurements. */
static inline int libai_context_calibration_valid(const libai_context_calibration *cal)
{
    return cal && cal->samples<=cal->text_bytes &&
        (cal->samples || (!cal->text_bytes && !cal->input_tokens));
}

/* Return 1 when a sample is incorporated, 0 when a measurement is
 * unavailable or the sample contains no text, and -1 for invalid input
 * or unrepresentable cumulative counts. Only measured input counts are
 * used; measured zero is an observation, while output tokens are ignored.
 * Skipped or rejected samples do not change the calibration. */
static inline int libai_context_calibration_observe(libai_context_calibration *cal,
    size_t text_bytes,libai_token_usage usage)
{
    if (!libai_context_calibration_valid(cal) || !libai_token_usage_valid(usage)) return -1;
    if (!(usage.known & LIBAI_USAGE_INPUT) || !text_bytes) return 0;
    if (cal->samples==SIZE_MAX || text_bytes>SIZE_MAX-cal->text_bytes ||
        usage.input>SIZE_MAX-cal->input_tokens) return -1;
    ++cal->samples;
    cal->text_bytes+=text_bytes;
    cal->input_tokens+=usage.input;
    return 1;
}

/* Estimate using the ratio of summed measured tokens to summed bytes,
 * not an average of per-sample percentages. No positive calibration
 * gives -1, as does an unrepresentable rounded result; no estimate is
 * substituted. This is a heuristic, not a tokenizer, an upper bound or a
 * provider measurement. */
static inline int libai_context_calibration_estimate(
    const libai_context_calibration *cal,size_t text_bytes,size_t *out)
{
    if (!out) return -1;
    *out=0;
    if (!libai_context_calibration_valid(cal) || !cal->samples) return -1;
    return libai_estimate_calibrated(text_bytes,cal->text_bytes,cal->input_tokens,out);
}
#define LIBAI_HAVE_CONTEXT_CALIBRATION_MERGE 1
/* Combine independent observations of the same model and comparable
 * prompt format. Do not merge overlapping observations. A zero period
 * is the identity. Source and rejected destination remain unchanged. */
static inline int libai_context_calibration_merge(libai_context_calibration *destination,
    const libai_context_calibration *source)
{
    if (!libai_context_calibration_valid(destination) ||
        !libai_context_calibration_valid(source) || destination==source ||
        source->samples>SIZE_MAX-destination->samples ||
        source->text_bytes>SIZE_MAX-destination->text_bytes ||
        source->input_tokens>SIZE_MAX-destination->input_tokens) return -1;
    destination->samples+=source->samples;
    destination->text_bytes+=source->text_bytes;
    destination->input_tokens+=source->input_tokens;
    return 0;
}
#endif
