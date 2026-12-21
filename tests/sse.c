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
