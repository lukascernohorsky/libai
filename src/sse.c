/* SPDX-License-Identifier: Apache-2.0 */
#include "sse.h"
#include <string.h>
void ide_sse_init(ide_sse *s,char *line,size_t lc,char *event,size_t ec)
{
    if(!s) return;
    *s=(ide_sse){.line=line,.event=event,.line_cap=lc,.event_cap=ec};
    if(!line || !event || !lc || !ec) s->failed=1;
}
static int line_end(ide_sse *s,ide_sse_record record,void *arg)
{
    size_t n=s->line_len;
    s->line_len=0;
    if(!n) {
        if(!s->data_seen) return 0;
        if(s->done) return -1;
        if(s->event_len==6 && !memcmp(s->event,"[DONE]",6)) s->done=1;
        else if(record(arg,s->event,s->event_len)) return -1;
        s->event_len=0;
        s->data_seen=0;
        return 0;
    }
    size_t field=0;
    while(field<n && s->line[field]!=':') ++field;
    if(field!=4 || memcmp(s->line,"data",4)) return 0;
    if(s->done) return -1;
    size_t start=field<n?field+1:field;
    if(start<n && s->line[start]==' ') ++start;
    size_t sep=s->data_seen?1u:0u;
    if(sep>s->event_cap-s->event_len ||
        n-start>s->event_cap-s->event_len-sep) return -1;
    if(sep) s->event[s->event_len++]='\n';
    memcpy(s->event+s->event_len,s->line+start,n-start);
    s->event_len+=n-start;
    s->data_seen=1;
    return 0;
}
int ide_sse_feed(ide_sse *s,const char *p,size_t n,ide_sse_record record,void *arg)
{
    if(!s || s->failed || s->finished) return -1;
    if((!p && n) || !record || n>IDE_SSE_MAX_BYTES-s->total) goto bad;
    size_t before=s->total;
    s->total+=n;
    for(size_t i=0;i<n;++i) {
        char c=p[i];
        /* Strip exactly one UTF-8 BOM at absolute stream offset zero.
         * The preceding two bytes are buffered normally, so arbitrary feed
         * boundaries and the public state layout remain unchanged. */
        if(before+i==2 && (unsigned char)c==0xbf && s->line_len==2 &&
            !memcmp(s->line,"\xef\xbb",2)) {
            s->line_len=0;
            continue;
        }
        if(s->skip_lf) {
            s->skip_lf=0;
            if(c=='\n') continue;
        }
        if(c=='\r' || c=='\n') {
            if(line_end(s,record,arg)) goto bad;
            s->skip_lf=c=='\r';
        } else {
            if(s->line_len==s->line_cap) goto bad;
            s->line[s->line_len++]=c;
        }
    }
    return 0;
bad:
    s->failed=1;
    return -1;
}
int ide_sse_finish(ide_sse *s)
{
    if(!s) return -1;
    if(s->line_len || s->data_seen || !s->done) s->failed=1;
    s->finished=1;
    return s->failed?-1:0;
}
