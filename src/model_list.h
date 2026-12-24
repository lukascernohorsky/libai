/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_MODEL_LIST_H
#define LIBAI_MODEL_LIST_H
#include "provider.h"
#include <string.h>
#include <stdint.h>

#define LIBAI_HAVE_MODEL_LIST 1
#define LIBAI_HAVE_MODEL_LIST_MEASURE 1

typedef struct {
    size_t entry_count,text_bytes;
} libai_model_list_size;

/* Zero-initialize before measuring an already received model list response.
 * text_bytes includes one terminating NUL per ID, with duplicates retained.
 * The result is usable only after the decoder succeeds. */
static inline int libai_model_list_measure(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_model_list_size *size=arg;
    if (!size || event!=IDE_PROVIDER_MODEL || !text.data || !text.len ||
        size->entry_count==SIZE_MAX || text.len==SIZE_MAX ||
        text.len+1>SIZE_MAX-size->text_bytes) return -1;
    ++size->entry_count;
    size->text_bytes+=text.len+1;
    return 0;
}

typedef struct {
    size_t offset,length;
} libai_model_list_entry;
typedef struct {
    char *text;
    size_t text_capacity,text_used;
    libai_model_list_entry *entries;
    size_t entry_capacity,count;
} libai_model_list;

/* Caller owns both disjoint buffers for the list lifetime. Model IDs are
 * copied verbatim and NUL-terminated; lengths exclude the terminator. */
static inline libai_model_list libai_model_list_begin(char *text,size_t text_capacity,
    libai_model_list_entry *entries,size_t entry_capacity)
{
    return (libai_model_list){text,text_capacity,0,entries,entry_capacity,0};
}
/* Reuse the same buffers for a refreshed response. Earlier views expire. */
static inline int libai_model_list_reset(libai_model_list *list)
{
    if (!list) return -1;
    list->text_used=0;
    list->count=0;
    return 0;
}
/* Standard provider sink: preserve order and multiplicity, copy the callback
 * bytes before they expire, and reject a model if the caller's buffers are full.
 * As with any sink, the caller should discard the list after provider failure. */
static inline int libai_model_list_sink(ide_provider_event event,
    ide_provider_text text,void *arg)
{
    libai_model_list *list=arg;
    if (!list || event!=IDE_PROVIDER_MODEL || !text.data || !text.len ||
        !list->text || !list->entries || list->count>=list->entry_capacity ||
        list->text_used>=list->text_capacity ||
        text.len>=list->text_capacity-list->text_used) return -1;
    size_t offset=list->text_used;
    memcpy(list->text+offset,text.data,text.len);
    list->text[offset+text.len]='\0';
    list->entries[list->count++]=(libai_model_list_entry){offset,text.len};
    list->text_used+=text.len+1;
    return 0;
}
static inline int libai_model_list_get(const libai_model_list *list,
    size_t index,ide_provider_text *out)
{
    if (!out) return -1;
    *out=(ide_provider_text){0};
    if (!list || index>=list->count || !list->text || !list->entries) return -1;
    libai_model_list_entry entry=list->entries[index];
    *out=(ide_provider_text){list->text+entry.offset,entry.length};
    return 0;
}
/* Select the first exact ID, not a prefix or case-folded match.
 * Returns 1 if found, 0 if absent, -1 for an invalid argument. */
static inline int libai_model_list_find(const libai_model_list *list,
    ide_provider_text id,size_t *index)
{
    if (!index) return -1;
    *index=0;
    if (!list || !id.data || !id.len) return -1;
    for (size_t i=0;i<list->count;++i) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,i,&candidate)) return -1;
        if (candidate.len==id.len && !memcmp(candidate.data,id.data,id.len)) {
            *index=i;
            return 1;
        }
    }
    return 0;
}
#endif
