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
    if (!list || index>=list->count || list->count>list->entry_capacity ||
        list->text_used>list->text_capacity || !list->text || !list->entries) return -1;
    libai_model_list_entry entry=list->entries[index];
    if (entry.offset>=list->text_used || !entry.length ||
        entry.length>=list->text_used-entry.offset ||
        list->text[entry.offset+entry.length]!='\0') return -1;
    *out=(ide_provider_text){list->text+entry.offset,entry.length};
    return 0;
}
#define LIBAI_HAVE_MODEL_LIST_REFRESH 1
typedef ide_provider_result (*libai_model_list_decoder)(const char *,size_t,
    ide_provider_sink,void *);
/* Refresh from an already received response using an independent spare
 * list. Both lists must have been initialized with begin; their buffers
 * (and the response) must be disjoint. The spare's contents are discarded.
 * The decoder may be either of the built-in offline model-list decoders.
 * On success the lists exchange storage and only the new current list is
 * populated; earlier current views/maps expire. If decoding fails, current
 * and its views/maps stay unchanged and the spare is empty for another try.
 * Invalid helper arguments leave both lists unchanged.
 * No provider request, allocation by this helper, or selection fallback. */
/* Validate only the optional stable comparison path. The earlier helper
 * keeps its existing successful-refresh semantics. */
static inline int libai_model_list_storage_valid(const libai_model_list *list)
{
    if (!list || list->count>list->entry_capacity || list->text_used>list->text_capacity ||
        (list->count && (!list->entries || !list->text)) ||
        (list->text_used && !list->text)) return 0;
    size_t offset=0;
    for (size_t i=0;i<list->count;++i) {
        libai_model_list_entry e=list->entries[i];
        if (e.offset!=offset || offset>=list->text_used || !e.length ||
            e.length>=list->text_used-offset || list->text[offset+e.length]!='\0') return 0;
        offset+=e.length+1;
    }
    return offset==list->text_used;
}
static inline int libai_model_list_refresh_valid(
    const libai_model_list *current,const libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,int retain_same)
{
    return current && spare && current!=spare && decode && response &&
        (current->text || !current->text_capacity) &&
        (current->entries || !current->entry_capacity) &&
        (spare->text || !spare->text_capacity) &&
        (spare->entries || !spare->entry_capacity) &&
        (!current->text || current->text!=spare->text) &&
        (!current->entries || current->entries!=spare->entries) &&
        (!retain_same || libai_model_list_storage_valid(current));
}
static inline ide_provider_result libai_model_list_refresh_impl(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    int retain_same,int *changed)
{
    if (changed) *changed=0;
    if (!libai_model_list_refresh_valid(current,spare,decode,response,retain_same))
        return IDE_PROVIDER_INVALID;
    libai_model_list_reset(spare);
    ide_provider_result result=decode(response,length,libai_model_list_sink,spare);
    if (result!=IDE_PROVIDER_OK) {
        libai_model_list_reset(spare);
        return result;
    }
    if (retain_same && !libai_model_list_storage_valid(spare)) {
        libai_model_list_reset(spare);
        return IDE_PROVIDER_INVALID;
    }
    if (retain_same && current->count==spare->count) {
        size_t i=0;
        while (i<current->count) {
            libai_model_list_entry a=current->entries[i],b=spare->entries[i];
            if (a.length!=b.length || memcmp(current->text+a.offset,
                spare->text+b.offset,a.length)!=0) break;
            ++i;
        }
        if (i==current->count) {
            libai_model_list_reset(spare);
            return IDE_PROVIDER_OK;
        }
    }
    libai_model_list previous=*current;
    *current=*spare;
    *spare=previous;
    libai_model_list_reset(spare);
    if (changed) *changed=1;
    return IDE_PROVIDER_OK;
}
static inline ide_provider_result libai_model_list_refresh(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length)
{
    return libai_model_list_refresh_impl(current,spare,decode,response,length,0,NULL);
}
#define LIBAI_HAVE_MODEL_LIST_STABLE_REFRESH 1
/* Opt-in stable refresh. Decode once into spare. If the ordered ID bytes
 * and multiplicity are unchanged, current storage, views and maps remain
 * valid; spare is empty and *changed is zero. On an actual change the
 * normal swap occurs and *changed is one. On failure it is zero; current
 * stays unchanged. changed is required and must be independent of lists.
 * The spare must still be large enough for the complete decoded response. */
static inline ide_provider_result libai_model_list_refresh_if_changed(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,int *changed)
{
    if (!changed) return IDE_PROVIDER_INVALID;
    return libai_model_list_refresh_impl(current,spare,decode,response,length,1,changed);
}
#define LIBAI_HAVE_MODEL_LIST_COPY_ID 1
/* Copy an ID into independent caller storage before refreshing the list.
 * required includes the NUL terminator. Return 0 on success, 1 if storage
 * is too small (including NULL with capacity 0), or -1 on invalid input.
 * A short buffer is unchanged. The destination must be disjoint from the
 * list's buffers. */
static inline int libai_model_list_copy_id(const libai_model_list *list,
    size_t index,char *storage,size_t capacity,size_t *required)
{
    if (!required) return -1;
    *required=0;
    ide_provider_text id;
    if ((!storage && capacity) || libai_model_list_get(list,index,&id) ||
        id.len==SIZE_MAX) return -1;
    *required=id.len+1;
    if (capacity<*required) return 1;
    memcpy(storage,id.data,id.len);
    storage[id.len]='\0';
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

#define LIBAI_HAVE_MODEL_LIST_SEARCH 1
#define LIBAI_HAVE_MODEL_LIST_QUERY 1
#define LIBAI_MODEL_QUERY_ASCII_ICASE 1u
#define LIBAI_MODEL_QUERY_PREFIX 2u

/* Fold only ASCII bytes, regardless of locale. UTF-8 bytes outside ASCII
 * are preserved. Model IDs and exact selection are never changed. */
static inline unsigned char libai_model_list_query_fold(unsigned char c)
{
    return c>=0x41u && c<=0x5au?(unsigned char)(c+0x20u):c;
}

/* Scan advertised IDs from start inclusive, retaining response order and
 * duplicates. Default is an exact byte substring; ASCII_ICASE optionally
 * folds ASCII letters, PREFIX restricts matching to the first byte.
 * Flags may be combined. Empty query matches all IDs. Return 1 with
 * matching index, 0 exhausted, -1 invalid. No mutation/provider call. */
static inline int libai_model_list_query_search(const libai_model_list *list,
    ide_provider_text query,size_t start,unsigned flags,size_t *match)
{
    if (!match) return -1;
    *match=SIZE_MAX;
    if (!list || start>list->count || (!query.data && query.len) ||
        (flags & ~(LIBAI_MODEL_QUERY_ASCII_ICASE|LIBAI_MODEL_QUERY_PREFIX))) return -1;
    for (size_t i=start;i<list->count;++i) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,i,&candidate)) return -1;
        if (!query.len) { *match=i; return 1; }
        if (query.len>candidate.len) continue;
        size_t limit=(flags & LIBAI_MODEL_QUERY_PREFIX)?0:candidate.len-query.len;
        for (size_t j=0;j<=limit;++j) {
            if (!(flags & LIBAI_MODEL_QUERY_ASCII_ICASE)) {
                if (!memcmp(candidate.data+j,query.data,query.len)) {
                    *match=i;
                    return 1;
                }
            } else {
                size_t k=0;
                for (;k<query.len;++k)
                    if (libai_model_list_query_fold((unsigned char)candidate.data[j+k])!=
                        libai_model_list_query_fold((unsigned char)query.data[k])) break;
                if (k==query.len) { *match=i; return 1; }
            }
        }
    }
    return 0;
}

/* Existing case-sensitive substring API and return values unchanged. */
static inline int libai_model_list_search(const libai_model_list *list,
    ide_provider_text query,size_t start,size_t *match)
{
    return libai_model_list_query_search(list,query,start,0,match);
}

#define LIBAI_HAVE_MODEL_LIST_FILTER_ROWS 1
/* Count visible rows for the same filter as search. Duplicate IDs count
 * separately. On success return 0; invalid arguments return -1. */
static inline int libai_model_list_query_count(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t *rows)
{
    if (!rows) return -1;
    *rows=0;
    size_t start=0,match,count=0;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ++count;
        start=match+1;
    }
    if (result<0) return -1;
    *rows=count;
    return 0;
}

static inline int libai_model_list_filter_count(const libai_model_list *list,
    ide_provider_text query,size_t *rows)
{
    return libai_model_list_query_count(list,query,0,rows);
}

/* Translate a zero-based visible row into the original advertised index.
 * Return 1 when present, 0 when beyond the filtered rows or -1 on invalid
 * input; index is SIZE_MAX unless found. No selection is changed. */
#define LIBAI_HAVE_MODEL_LIST_QUERY_NAVIGATION 1
static inline int libai_model_list_query_row(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t row,size_t *index)
{
    if (!index) return -1;
    *index=SIZE_MAX;
    size_t start=0,match;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        if (!row) { *index=match; return 1; }
        --row;
        start=match+1;
    }
    return result;
}
static inline int libai_model_list_filter_row(const libai_model_list *list,
    ide_provider_text query,size_t row,size_t *index)
{
    return libai_model_list_query_row(list,query,0,row,index);
}

#define LIBAI_HAVE_MODEL_LIST_FILTER_INDEX 1
/* Locate an original advertised index within filtered visible rows. An
 * index outside the list is invalid; a valid but hidden index returns 0.
 * Return 1 when visible or -1 on invalid input. row is SIZE_MAX unless
 * found. This inverse mapping preserves duplicate rows and selection. */
static inline int libai_model_list_query_index(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t index,size_t *row)
{
    if (!row) return -1;
    *row=SIZE_MAX;
    if (!list || index>=list->count) return -1;
    size_t start=0,match,visible=0;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        if (match==index) { *row=visible; return 1; }
        if (match>index) return 0;
        ++visible;
        start=match+1;
    }
    return result;
}
static inline int libai_model_list_filter_index(const libai_model_list *list,
    ide_provider_text query,size_t index,size_t *row)
{
    return libai_model_list_query_index(list,query,0,index,row);
}

#define LIBAI_HAVE_MODEL_LIST_FILTER_INDICES 1
/* Build a caller-owned visible-row map in provider order, with duplicate
 * IDs retained as separate original indices. required counts entries.
 * Return 0 on success, 1 for insufficient capacity (indices unchanged),
 * or -1 on invalid input. NULL indices with zero capacity is a size
 * query; an empty result needs no storage. The buffers must be disjoint
 * and the list/query must stay unchanged throughout this operation. */
#define LIBAI_HAVE_MODEL_LIST_QUERY_MAP 1
static inline int libai_model_list_query_indices(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t *indices,size_t capacity,size_t *required)
{
    if (!required) return -1;
    *required=0;
    if ((!indices && capacity) ||
        libai_model_list_query_count(list,query,flags,required)) return -1;
    if (capacity<*required) return 1;
    if (!*required) return 0;
    size_t start=0,match,count=0;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        indices[count++]=match;
        start=match+1;
    }
    return result;
}

static inline int libai_model_list_filter_indices(const libai_model_list *list,
    ide_provider_text query,size_t *indices,size_t capacity,size_t *required)
{
    return libai_model_list_query_indices(list,query,0,indices,capacity,required);
}

#define LIBAI_HAVE_MODEL_LIST_FILTER_PAGE 1
/* Build at most capacity visible rows starting at the filtered offset,
 * with the same opt-in query modes as query_search. Total counts every
 * matching row, entries are original indices, duplicates/order retained.
 * Empty/out-of-range pages succeed with written=0; NULL indices is
 * allowed with capacity=0. Return 0 on success, -1 invalid. Count outputs
 * must be distinct and buffers disjoint; list/query must stay unchanged. */
static inline int libai_model_list_query_page(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,size_t capacity,
    size_t *written,size_t *total)
{
    if (!written || !total || written==total) return -1;
    *written=0;
    *total=0;
    if (!indices && capacity) return -1;
    size_t start=0,match,count=0;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ++count;
        start=match+1;
    }
    if (result<0) return -1;
    *total=count;
    if (!capacity || offset>=*total) return 0;
    size_t wanted=*total-offset;
    if (wanted>capacity) wanted=capacity;
    start=0;
    size_t n=0;
    while (libai_model_list_query_search(list,query,start,flags,&match)==1) {
        start=match+1;
        if (offset) { --offset; continue; }
        indices[n++]=match;
        if (n==wanted) { *written=n; return 0; }
    }
    return -1;
}

/* Existing default page semantics are unchanged. */
static inline int libai_model_list_filter_page(const libai_model_list *list,
    ide_provider_text query,size_t offset,size_t *indices,size_t capacity,
    size_t *written,size_t *total)
{
    return libai_model_list_query_page(list,query,0,offset,indices,capacity,written,total);
}

#define LIBAI_HAVE_MODEL_LIST_SORTED_INDICES 1
/* Build a filtered map sorted by exact ID bytes in ascending order, with
 * shorter prefixes first and duplicate IDs in provider order. For typical
 * small picker lists, an in-place stable insertion sort avoids any additional
 * buffers. The list itself is never reordered. Same return/capacity semantics
 * as filter_indices; do not use the provider-order filter_index/filter_row
 * for this map. */
static inline int libai_model_list_query_sorted_indices(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t *indices,size_t capacity,size_t *required)
{
    int result=libai_model_list_query_indices(list,query,flags,indices,capacity,required);
    if (result) return result;
    for (size_t i=1;i<*required;++i) {
        size_t index=indices[i],j=i;
        ide_provider_text id;
        if (libai_model_list_get(list,index,&id)) return -1;
        while (j) {
            ide_provider_text previous;
            if (libai_model_list_get(list,indices[j-1],&previous)) return -1;
            size_t prefix=previous.len<id.len?previous.len:id.len;
            int order=memcmp(previous.data,id.data,prefix);
            if (order<0 || (!order && previous.len<=id.len)) break;
            indices[j]=indices[j-1];
            --j;
        }
        indices[j]=index;
    }
    return 0;
}

static inline int libai_model_list_sorted_indices(const libai_model_list *list,
    ide_provider_text query,size_t *indices,size_t capacity,size_t *required)
{
    return libai_model_list_query_sorted_indices(list,query,0,indices,capacity,required);
}

#define LIBAI_HAVE_MODEL_LIST_RANKED_INDICES 1
/* Exact match, remaining prefix match, then interior match. The caller
 * supplies an ID already matched by query_search; empty query has one
 * rank, preserving provider order. ASCII folding affects matching only. */
static inline unsigned libai_model_list_match_rank(ide_provider_text id,
    ide_provider_text query,unsigned flags)
{
    if (!query.len) return 0;
    if (!id.data || !query.data || query.len>id.len) return 2;
    for (size_t i=0;i<query.len;++i) {
        unsigned char a=(unsigned char)id.data[i], b=(unsigned char)query.data[i];
        if (flags & LIBAI_MODEL_QUERY_ASCII_ICASE) {
            a=libai_model_list_query_fold(a);
            b=libai_model_list_query_fold(b);
        }
        if (a!=b) return 2;
    }
    return id.len==query.len?0u:1u;
}

/* Both complete maps and bounded pages use the same validated rank counts. */
static inline int libai_model_list_rank_counts(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t counts[3])
{
    if (!libai_model_list_storage_valid(list) || (!query.data && query.len) ||
        (flags & ~(LIBAI_MODEL_QUERY_ASCII_ICASE|LIBAI_MODEL_QUERY_PREFIX))) return -1;
    counts[0]=counts[1]=counts[2]=0;
    size_t start=0,match;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ide_provider_text id;
        if (libai_model_list_get(list,match,&id)) return -1;
        ++counts[libai_model_list_match_rank(id,query,flags)];
        start=match+1;
    }
    return result;
}

/* Visit the provider-ordered matches once and place each in its stable
 * global rank position. Only rows in the requested slice are written. */
static inline int libai_model_list_rank_fill(const libai_model_list *list,
    ide_provider_text query,unsigned flags,const size_t counts[3],
    size_t offset,size_t wanted,size_t *indices)
{
    size_t next[3]={0,counts[0],counts[0]+counts[1]},start=0,match;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ide_provider_text id;
        if (libai_model_list_get(list,match,&id)) return -1;
        size_t row=next[libai_model_list_match_rank(id,query,flags)]++;
        if (row>=offset && row-offset<wanted) indices[row-offset]=match;
        start=match+1;
    }
    return result;
}

/* Optional relevance ordering for an interactive picker. Preserve
 * provider order and duplicate IDs within each rank. Two passes count
 * and fill a caller-owned index map without sorting or allocating.
 * Same capacity/return contract as query_indices: insufficient capacity
 * and invalid input leave indices unchanged. Current list, query, output
 * and count storage are independent; the input must remain unchanged
 * throughout. Never selects a model or dispatches a provider request. */
static inline int libai_model_list_query_ranked_indices(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t *indices,size_t capacity,
    size_t *required)
{
    if (!required) return -1;
    *required=0;
    size_t counts[3];
    if ((!indices && capacity) || libai_model_list_rank_counts(list,query,flags,counts)) return -1;
    *required=counts[0]+counts[1]+counts[2];
    if (capacity<*required) return 1;
    if (!*required) return 0;
    return libai_model_list_rank_fill(list,query,flags,counts,0,*required,indices);
}

#define LIBAI_HAVE_MODEL_LIST_RANKED_PAGE 1
/* Slice the same relevance order as query_ranked_indices without a full
 * index map. offset is a global ranked row; total counts all matches.
 * At most capacity original indices are written, preserving duplicates
 * and provider order within each rank. Empty/out-of-range pages succeed.
 * NULL indices is allowed with capacity=0. Invalid input returns -1,
 * leaves indices unchanged and clears distinct, non-null count outputs.
 * The list, query, indices and count objects must be independent and
 * unchanged (except outputs) throughout. No allocation or provider call. */
static inline int libai_model_list_query_ranked_page(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,size_t capacity,
    size_t *written,size_t *total)
{
    if (!written || !total || written==total) return -1;
    *written=0;
    *total=0;
    size_t counts[3];
    if ((!indices && capacity) || libai_model_list_rank_counts(list,query,flags,counts)) return -1;
    size_t count=counts[0]+counts[1]+counts[2];
    if (!capacity || offset>=count) { *total=count; return 0; }
    size_t wanted=count-offset;
    if (wanted>capacity) wanted=capacity;
    if (libai_model_list_rank_fill(list,query,flags,counts,offset,wanted,indices)) return -1;
    *written=wanted;
    *total=count;
    return 0;
}

#define LIBAI_HAVE_MODEL_LIST_RANKED_NAVIGATION 1
/* Translate a global ranked row to the original advertised index, using
 * the same ordering as ranked_page. Return 1 when visible, 0 when beyond
 * the eligible rows, -1 when invalid. Index is SIZE_MAX unless found. */
static inline int libai_model_list_query_ranked_row(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t row,size_t *index)
{
    if (!index) return -1;
    *index=SIZE_MAX;
    size_t found=SIZE_MAX,written,total;
    if (libai_model_list_query_ranked_page(list,query,flags,row,&found,1,
            &written,&total)) return -1;
    if (!written) return 0;
    *index=found;
    return 1;
}

/* Inverse of ranked_row for an original index, preserving duplicate rows.
 * A valid but hidden index has no ranked row; an out-of-range index is an
 * invalid argument. Validate the entire list before publishing. */
static inline int libai_model_list_query_ranked_index(const libai_model_list *list,
    ide_provider_text query,unsigned flags,size_t index,size_t *row)
{
    if (!row) return -1;
    *row=SIZE_MAX;
    size_t counts[3];
    if (!list || index>=list->count ||
        libai_model_list_rank_counts(list,query,flags,counts)) return -1;
    size_t next[3]={0,counts[0],counts[0]+counts[1]},start=0,match;
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ide_provider_text id;
        if (libai_model_list_get(list,match,&id)) return -1;
        size_t position=next[libai_model_list_match_rank(id,query,flags)]++;
        if (match==index) { *row=position; return 1; }
        if (match>index) return 0;
        start=match+1;
    }
    return result;
}

#define LIBAI_HAVE_MODEL_LIST_MAPPED_ROW 1
/* Locate the original advertised index in a caller-owned row map returned
 * by filter_indices or sorted_indices. Return 1 when visible, 0 when hidden,
 * or -1 on invalid input. row is SIZE_MAX unless found. The map must have
 * been built for the current list; refresh invalidates existing maps.
 * This neither re-runs the filter nor changes the selected model. */
static inline int libai_model_list_mapped_row(const libai_model_list *list,
    const size_t *indices,size_t count,size_t index,size_t *row)
{
    if (!row) return -1;
    *row=SIZE_MAX;
    if (!list || index>=list->count || count>list->count ||
        (!indices && count)) return -1;
    size_t found=SIZE_MAX;
    for (size_t i=0;i<count;++i) {
        if (indices[i]>=list->count) return -1;
        if (indices[i]==index && found==SIZE_MAX) found=i;
    }
    *row=found;
    return found==SIZE_MAX?0:1;
}

#define LIBAI_HAVE_MODEL_LIST_SELECTION 1
typedef enum {
    LIBAI_MODEL_SELECTION_NONE,
    LIBAI_MODEL_SELECTION_EXACT,
    LIBAI_MODEL_SELECTION_FIRST
} libai_model_selection_kind;
typedef struct {
    libai_model_selection_kind kind;
    size_t index; /* SIZE_MAX when there is no selection */
    ide_provider_text id; /* view of the current list */
} libai_model_selection;

/* Restore a prior exact ID in current list order, optionally selecting the
 * first model if the ID is absent. A zero-length previous ID means no prior
 * selection. The caller must keep prior ID bytes separate from list buffers
 * when refreshing them. No provider request or automatic fallback occurs. */
static inline int libai_model_list_select(const libai_model_list *list,
    ide_provider_text previous,int select_first,libai_model_selection *out)
{
    if (!out) return -1;
    *out=(libai_model_selection){LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    if (!list || (!previous.data && previous.len)) return -1;
    size_t index=0;
    int found=previous.len?libai_model_list_find(list,previous,&index):0;
    if (found<0) return -1;
    if (!found && !(select_first && list->count)) return 0;
    ide_provider_text id;
    if (libai_model_list_get(list,index,&id)) return -1;
    *out=(libai_model_selection){found?LIBAI_MODEL_SELECTION_EXACT:
        LIBAI_MODEL_SELECTION_FIRST,index,id};
    return 0;
}
#define LIBAI_HAVE_MODEL_LIST_QUERY_SELECTION 1
/* Restore an exact, case-sensitive ID among query-visible rows in provider
 * order without allocating a row map. Optional fallback means first
 * visible row, never first hidden advertised model. Row numbering is
 * global within the filtered results, not relative to a page. An invalid
 * list/query/previous ID leaves a cleared selection and SIZE_MAX row.
 * The first duplicate wins. Query modes never change exact ID selection.
 * Both output objects must be distinct from the caller-owned input.
 */
static inline int libai_model_list_query_select(const libai_model_list *list,
    ide_provider_text query,unsigned flags,ide_provider_text previous,int select_first,
    libai_model_selection *out,size_t *row)
{
    if (!out || !row) return -1;
    *out=(libai_model_selection){LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    *row=SIZE_MAX;
    if (!list || (!previous.data && previous.len)) return -1;
    size_t start=0,match,visible=0,chosen_row=SIZE_MAX;
    libai_model_selection chosen={LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,match,&candidate)) return -1;
        if (chosen.kind==LIBAI_MODEL_SELECTION_NONE && select_first) {
            chosen=(libai_model_selection){LIBAI_MODEL_SELECTION_FIRST,match,candidate};
            chosen_row=visible;
        }
        if (chosen.kind!=LIBAI_MODEL_SELECTION_EXACT && previous.len &&
            candidate.len==previous.len &&
            !memcmp(candidate.data,previous.data,previous.len)) {
            chosen=(libai_model_selection){LIBAI_MODEL_SELECTION_EXACT,match,candidate};
            chosen_row=visible;
        }
        ++visible;
        start=match+1;
    }
    if (result<0) return -1;
    *out=chosen;
    *row=chosen_row;
    return 0;
}

#define LIBAI_HAVE_MODEL_LIST_RANKED_SELECTION 1
/* Restore an exact ID among ranked visible rows. If explicitly enabled,
 * fallback is the first ranked row (not the first provider-order match).
 * Like ranked_page, validate the entire list before publishing any result.
 * Neither a full map nor additional storage is needed. No selection is
 * changed outside the caller's distinct output objects; no provider call. */
static inline int libai_model_list_query_ranked_select(const libai_model_list *list,
    ide_provider_text query,unsigned flags,ide_provider_text previous,int select_first,
    libai_model_selection *out,size_t *row)
{
    if (!out || !row) return -1;
    *out=(libai_model_selection){LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    *row=SIZE_MAX;
    size_t counts[3];
    if ((!previous.data && previous.len) ||
        libai_model_list_rank_counts(list,query,flags,counts)) return -1;
    size_t next[3]={0,counts[0],counts[0]+counts[1]},start=0,match;
    size_t chosen_row=SIZE_MAX;
    libai_model_selection chosen={LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    int result;
    while ((result=libai_model_list_query_search(list,query,start,flags,&match))==1) {
        ide_provider_text id;
        if (libai_model_list_get(list,match,&id)) return -1;
        size_t position=next[libai_model_list_match_rank(id,query,flags)]++;
        if (previous.len && id.len==previous.len &&
            !memcmp(id.data,previous.data,previous.len)) {
            chosen=(libai_model_selection){LIBAI_MODEL_SELECTION_EXACT,match,id};
            chosen_row=position;
            break; /* Identical IDs share a rank; first provider match wins. */
        }
        if (select_first && !position) {
            chosen=(libai_model_selection){LIBAI_MODEL_SELECTION_FIRST,match,id};
            chosen_row=position;
        }
        start=match+1;
    }
    if (result<0) return -1;
    *out=chosen;
    *row=chosen_row;
    return 0;
}

#define LIBAI_HAVE_MODEL_LIST_MAPPED_SELECTION 1
/* Restore an exact ID among visible rows, optionally choosing the first
 * visible model when absent. Duplicate IDs select the first mapped row.
 * The map must belong to this current list. On success return 0 and
 * report the selected original index and visible row, or SIZE_MAX for
 * both when no selection exists. On invalid input return -1 with no
 * selection. Neither the list nor map is changed. */
static inline int libai_model_list_select_mapped(const libai_model_list *list,
    const size_t *indices,size_t count,ide_provider_text previous,int select_first,
    libai_model_selection *out,size_t *row)
{
    if (!out || !row) return -1;
    *out=(libai_model_selection){LIBAI_MODEL_SELECTION_NONE,SIZE_MAX,{0}};
    *row=SIZE_MAX;
    if (!list || count>list->count || (!indices && count) ||
        (!previous.data && previous.len)) return -1;
    size_t chosen=SIZE_MAX;
    ide_provider_text id={0};
    for (size_t i=0;i<count;++i) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,indices[i],&candidate)) return -1;
        if (chosen==SIZE_MAX && previous.len && candidate.len==previous.len &&
            !memcmp(candidate.data,previous.data,previous.len)) {
            chosen=i;
            id=candidate;
        }
    }
    libai_model_selection_kind kind=LIBAI_MODEL_SELECTION_EXACT;
    if (chosen==SIZE_MAX) {
        if (!select_first || !count) return 0;
        chosen=0;
        kind=LIBAI_MODEL_SELECTION_FIRST;
        if (libai_model_list_get(list,indices[0],&id)) return -1;
    }
    *out=(libai_model_selection){kind,indices[chosen],id};
    *row=chosen;
    return 0;
}
#define LIBAI_HAVE_MODEL_LIST_UNIQUE_MAP 1
/* Explicitly collapse duplicate IDs in a current visible-row map, keeping
 * the first mapped index of each exact byte ID in presentation order.
 * The provider list stays unchanged. On success count is the new mapped
 * length; only its prefix is meaningful. This is optional and should be
 * applied only when the caller wants one visible row per ID. An invalid
 * map returns -1 before altering the map or count. */
static inline int libai_model_list_unique_map(const libai_model_list *list,
    size_t *indices,size_t *count)
{
    if (!list || !count || *count>list->count || (!indices && *count)) return -1;
    for (size_t i=0;i<*count;++i) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,indices[i],&candidate)) return -1;
    }
    size_t unique=0;
    for (size_t i=0;i<*count;++i) {
        ide_provider_text candidate;
        if (libai_model_list_get(list,indices[i],&candidate)) return -1;
        size_t j=0;
        for (;j<unique;++j) {
            ide_provider_text earlier;
            if (libai_model_list_get(list,indices[j],&earlier)) return -1;
            if (earlier.len==candidate.len &&
                !memcmp(earlier.data,candidate.data,candidate.len)) break;
        }
        if (j==unique) indices[unique++]=indices[i];
    }
    *count=unique;
    return 0;
}
#define LIBAI_HAVE_MODEL_LIST_REFRESH_VIEW 1

typedef struct {
    int changed;                    /* ordered list bytes changed, not query */
    size_t written,total;           /* page size and global visible rows */
    libai_model_selection selection;
    size_t selected_row;            /* global, SIZE_MAX if none */
} libai_model_list_view;

#define LIBAI_HAVE_MODEL_LIST_PAGE_PLAN 1
/* A viewport uses zero-based page numbers and offsets in the filtered or
 * ranked order. An empty result or count-only request has no page number.
 * selected_in_page is relative to the page, or SIZE_MAX when not visible. */
typedef struct {
    size_t offset,number,pages,written,selected_in_page;
} libai_model_list_page_plan;

/* Turn a requested global row offset into a valid aligned page. Clamp to
 * the last page when the catalog shrinks. Follow a valid selection only
 * when explicitly requested; SIZE_MAX means no selection. A zero capacity
 * is a count-only request, not a division by zero. No allocation, changes
 * to selection or provider call. Invalid arguments leave output unchanged. */
static inline int libai_model_list_plan_page(size_t total,size_t capacity,
    size_t requested_offset,size_t selected_row,int follow_selected,
    libai_model_list_page_plan *out)
{
    if (!out || (selected_row!=SIZE_MAX && selected_row>=total)) return -1;
    libai_model_list_page_plan page={0,SIZE_MAX,0,0,SIZE_MAX};
    if (total && capacity) {
        size_t last_page=(total-1)/capacity;
        page.pages=last_page+1;
        page.number=requested_offset/capacity;
        if (page.number>last_page) page.number=last_page;
        if (follow_selected && selected_row!=SIZE_MAX)
            page.number=selected_row/capacity;
        page.offset=page.number*capacity;
        page.written=total-page.offset;
        if (page.written>capacity) page.written=capacity;
        if (selected_row!=SIZE_MAX && selected_row>=page.offset &&
            selected_row-page.offset<page.written)
            page.selected_in_page=selected_row-page.offset;
    }
    *out=page;
    return 0;
}

/* Opt-in viewport result. view.selected_row remains global; page contains
 * the actual normalized offset and the page-relative selection. */
typedef struct {
    libai_model_list_view view;
    libai_model_list_page_plan page;
} libai_model_list_paged_view;

/* Decode once and atomically publish a refreshed list, bounded filtered page,
 * and exact global selection. On equal ordered IDs retain current storage.
 * Invalid arguments leave current, spare, indices and view unchanged. On a
 * decoder failure current, indices and view are unchanged; spare is empty.
 * No provider request, allocation or full row map. Inputs may reference
 * current list bytes but must not reference spare storage; output objects
 * and storage must be disjoint, and the inputs must remain stable throughout.
 * A zero-capacity page (NULL indices) still returns the global selection.
 * After a changed refresh only the returned view points to the new current.
 */
static inline ide_provider_result libai_model_list_refresh_view_page_impl(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    libai_model_list_view *view,int ranked,
    libai_model_list_page_plan *page,int follow_selected)
{
    if (!view || (!indices && capacity) || (!query.data && query.len) ||
        (!previous.data && previous.len) ||
        (flags & ~(LIBAI_MODEL_QUERY_ASCII_ICASE|LIBAI_MODEL_QUERY_PREFIX)) ||
        !libai_model_list_refresh_valid(current,spare,decode,response,1))
        return IDE_PROVIDER_INVALID;

    /* Only the metadata is copied. The decoder populates independent spare
     * storage, never the currently displayed IDs. No public metadata or
     * selection is changed until all derived information is available. */
    libai_model_list next=*current,scratch=*spare;
    libai_model_list_view prepared={0};
    ide_provider_result result=libai_model_list_refresh_if_changed(&next,
        &scratch,decode,response,length,&prepared.changed);
    if (result!=IDE_PROVIDER_OK) {
        libai_model_list_reset(spare);
        return result;
    }
    int selection_result=ranked?
        libai_model_list_query_ranked_select(&next,query,flags,previous,select_first,
            &prepared.selection,&prepared.selected_row):
        libai_model_list_query_select(&next,query,flags,previous,select_first,
            &prepared.selection,&prepared.selected_row);
    libai_model_list_page_plan planned;
    if (selection_result) {
        libai_model_list_reset(spare);
        return IDE_PROVIDER_INVALID;
    }
    if (page) {
        size_t total;
        /* Both orderings have the same matching-row count. First compute
         * the viewport from the restored global selection, then write only
         * the final page. Current and its existing views still stay valid. */
        if (libai_model_list_query_count(&next,query,flags,&total) ||
            libai_model_list_plan_page(total,capacity,offset,
                prepared.selected_row,follow_selected,&planned)) {
            libai_model_list_reset(spare);
            return IDE_PROVIDER_INVALID;
        }
        offset=planned.offset;
    }
    if (ranked?
        libai_model_list_query_ranked_page(&next,query,flags,offset,indices,capacity,
            &prepared.written,&prepared.total):
        libai_model_list_query_page(&next,query,flags,offset,indices,capacity,
            &prepared.written,&prepared.total)) {
        libai_model_list_reset(spare);
        return IDE_PROVIDER_INVALID;
    }
    /* query_page validates the immutable list before writing any indices.
     * All operations which may fail are finished. */
    *current=next;
    *spare=scratch;
    *view=prepared;
    if (page) *page=planned;
    return IDE_PROVIDER_OK;
}

/* Retain the previous non-normalizing refresh behavior for all existing
 * callers, including count-only and out-of-range requests. */
static inline ide_provider_result libai_model_list_refresh_view_impl(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    libai_model_list_view *view,int ranked)
{
    return libai_model_list_refresh_view_page_impl(current,spare,decode,
        response,length,query,flags,offset,indices,capacity,previous,
        select_first,view,ranked,NULL,0);
}

static inline ide_provider_result libai_model_list_refresh_view(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    libai_model_list_view *view)
{
    return libai_model_list_refresh_view_impl(current,spare,decode,response,length,
        query,flags,offset,indices,capacity,previous,select_first,view,0);
}

#define LIBAI_HAVE_MODEL_LIST_REFRESH_RANKED_VIEW 1
/* Same transactional refresh contract; rows and optional first-fallback use
 * relevance order, never provider order. No change to the original API. */
static inline ide_provider_result libai_model_list_refresh_ranked_view(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    libai_model_list_view *view)
{
    return libai_model_list_refresh_view_impl(current,spare,decode,response,length,
        query,flags,offset,indices,capacity,previous,select_first,view,1);
}
#define LIBAI_HAVE_MODEL_LIST_REFRESH_PAGED_VIEW 1
/* Like refresh_view, but publish a valid aligned viewport in the same
 * transaction. A requested offset past the last row clamps to its page.
 * follow_selected is opt-in and has no effect on which ID gets selected.
 * A count-only request still reports the global selection. On any failure
 * the complete output and index buffer remain unchanged. Spare is reusable
 * after decoder failure; all the existing independent-storage rules apply. */
static inline ide_provider_result libai_model_list_refresh_paged_view(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    int follow_selected,libai_model_list_paged_view *out)
{
    if (!out) return IDE_PROVIDER_INVALID;
    return libai_model_list_refresh_view_page_impl(current,spare,decode,
        response,length,query,flags,offset,indices,capacity,previous,
        select_first,&out->view,0,&out->page,follow_selected);
}

/* The corresponding relevance-ordered viewport preserves stable rank
 * order, duplicates and exact ID selection. */
static inline ide_provider_result libai_model_list_refresh_ranked_paged_view(
    libai_model_list *current,libai_model_list *spare,
    libai_model_list_decoder decode,const char *response,size_t length,
    ide_provider_text query,unsigned flags,size_t offset,size_t *indices,
    size_t capacity,ide_provider_text previous,int select_first,
    int follow_selected,libai_model_list_paged_view *out)
{
    if (!out) return IDE_PROVIDER_INVALID;
    return libai_model_list_refresh_view_page_impl(current,spare,decode,
        response,length,query,flags,offset,indices,capacity,previous,
        select_first,&out->view,1,&out->page,follow_selected);
}
#endif
