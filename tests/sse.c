/* SPDX-License-Identifier: Apache-2.0 */
#include "sse.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
typedef struct {int count,reject;} fixture;
static int record(void *arg,const char *p,size_t n)
{
    fixture *f=arg;
    ++f->count;
    return f->reject || n!=5 || memcmp(p,"ab\ncd",5);
}
int main(void)
{
    ide_sse_init(NULL,NULL,0,NULL,0);
    CHECK(ide_sse_feed(NULL,"",0,record,NULL)!=0);
    CHECK(ide_sse_finish(NULL)!=0);
    char line[64],event[64];
    ide_sse s;
    const char *wire=": comment\r\nid: 1\rdata: ab\r\ndata:cd\n\n"
                     "data: [DONE]\r\n\r\n";
    size_t n=strlen(wire);
    for(size_t i=0;i<=n;++i) {
        fixture f={0};
        ide_sse_init(&s,line,sizeof line,event,sizeof event);
        CHECK(!ide_sse_feed(&s,wire,i,record,&f));
        CHECK(!ide_sse_feed(&s,wire+i,n-i,record,&f));
        CHECK(!ide_sse_finish(&s) && f.count==1 && s.done);
        CHECK(ide_sse_feed(&s,"",0,record,&f)!=0);
    }
    /* A leading UTF-8 BOM is framing metadata, not part of the first data
     * field; exercise every two-chunk split and byte-at-a-time delivery. */
    const char bom_wire[]="\xef\xbb\xbf" "data: ab\ndata:cd\n\ndata: [DONE]\n\n";
    size_t bom_len=sizeof bom_wire-1;
    for(size_t i=0;i<=bom_len;++i) {
        fixture received={0};
        ide_sse_init(&s,line,12,event,6);
        CHECK(!ide_sse_feed(&s,bom_wire,i,record,&received));
        CHECK(!ide_sse_feed(&s,"",0,record,&received));
        CHECK(!ide_sse_feed(&s,bom_wire+i,bom_len-i,record,&received));
        CHECK(!ide_sse_finish(&s) && received.count==1 && s.total==bom_len);
    }
    fixture bytewise={0};
    ide_sse_init(&s,line,12,event,6);
    for(size_t i=0;i<bom_len;++i)
        CHECK(!ide_sse_feed(&s,bom_wire+i,1,record,&bytewise));
    CHECK(!ide_sse_finish(&s) && bytewise.count==1);
    /* A later BOM belongs to its field name, not the stream preamble. */
    const char later[] = ":comment\n" "\xef\xbb\xbf" "data: ignored\n\n"
        "data: ab\ndata:cd\n\ndata: [DONE]\n\n";
    fixture late={0};
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    CHECK(!ide_sse_feed(&s,later,sizeof later-1,record,&late));
    CHECK(!ide_sse_finish(&s) && late.count==1);
    const char two[]="\xef\xbb\xbf" "\xef\xbb\xbf" "data: ignored\n\n"
        "data: ab\ndata:cd\n\ndata: [DONE]\n\n";
    late=(fixture){0};
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    CHECK(!ide_sse_feed(&s,two,sizeof two-1,record,&late));
    CHECK(!ide_sse_finish(&s) && late.count==1);
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    CHECK(!ide_sse_feed(&s,"\xef\xbb",2,record,&late));
    CHECK(ide_sse_finish(&s)!=0);
    fixture f={0};
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    for(size_t i=0;i<n;++i) CHECK(!ide_sse_feed(&s,wire+i,1,record,&f));
    CHECK(!ide_sse_finish(&s) && f.count==1);
    const char *bad[]={"","data: [DONE]\n","data: [DONE]\n\n data",
        "data: [DONE]\n\ndata: [DONE]\n\n","data: ab\ndata:cd\n\n"};
    for(size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        ide_sse_init(&s,line,sizeof line,event,sizeof event);
        f=(fixture){0};
        int rc=ide_sse_feed(&s,bad[i],strlen(bad[i]),record,&f);
        CHECK(rc || ide_sse_finish(&s));
    }
    ide_sse_init(&s,line,3,event,sizeof event);
    CHECK(ide_sse_feed(&s,wire,n,record,&f)!=0);
    ide_sse_init(&s,line,sizeof line,event,4);
    CHECK(ide_sse_feed(&s,wire,n,record,&f)!=0);
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    f=(fixture){.reject=1};
    CHECK(ide_sse_feed(&s,wire,n,record,&f)!=0);
    ide_sse_init(&s,line,sizeof line,event,sizeof event);
    CHECK(ide_sse_feed(&s,wire,IDE_SSE_MAX_BYTES+1u,record,&f)!=0);
    return 0;
}
