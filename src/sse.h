/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_SSE_H
#define IDE_SSE_H
#include <stddef.h>
#define IDE_SSE_MAX_BYTES 1048576u
typedef int (*ide_sse_record)(void *,const char *,size_t);
typedef struct {
    char *line,*event;
    size_t line_cap,event_cap,line_len,event_len,total;
    int data_seen,skip_lf,done,failed,finished;
} ide_sse;
/* Bounded UTF-8 text SSE subset: optional single leading BOM (counted in
 * total bytes), LF/CRLF/CR, data fields, comments, other
 * fields ignored. Dispatch on blank line, join data lines with LF.
 * Exactly one [DONE] event required; no data events after it.
 * Buffers caller-owned and disjoint. No allocations or callback on DONE. */
void ide_sse_init(ide_sse *,char *,size_t,char *,size_t);
int ide_sse_feed(ide_sse *,const char *,size_t,ide_sse_record,void *);
int ide_sse_finish(ide_sse *);
#endif
