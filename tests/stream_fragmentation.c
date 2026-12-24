/* SPDX-License-Identifier: Apache-2.0 */
#include "ndjson.h"
#include "sse.h"
#include <assert.h>
#include <string.h>
struct capture { unsigned count; };
static int record(void *p,const char *s,size_t n)
{
    struct capture *c=p;
    const char *expected=c->count==0?"{}":"[]";
    assert(c->count<2 && n==2 && !memcmp(s,expected,n));
    c->count++;
    return 0;
}
static int unicode_record(void *p,const char *s,size_t n)
{
    unsigned *count=p;
    const char expected[]="\"\xc4\x8d\"";
    assert(n==sizeof expected-1 && !memcmp(s,expected,n));
    ++*count;
    return 0;
}
int main(void)
{
    const char nd[]="{}\r\n\n[]\n";
    const char ss[]=":comment\r\ndata: {}\r\n\r\ndata: []\n\ndata: [DONE]\n\n";
    char a[128],b[128];
    for(size_t i=0;i<sizeof nd;i++){
        ide_ndjson n; struct capture c={0};
        ide_ndjson_init(&n,a,sizeof a);
        assert(!ide_ndjson_feed(&n,nd,i,record,&c));
        assert(!ide_ndjson_feed(&n,nd+i,sizeof nd-1-i,record,&c));
        assert(!ide_ndjson_finish(&n) && c.count==2);
    }
    for(size_t i=0;i<sizeof ss;i++){
        ide_sse s; struct capture c={0};
        ide_sse_init(&s,a,sizeof a,b,sizeof b);
        assert(!ide_sse_feed(&s,ss,i,record,&c));
        assert(!ide_sse_feed(&s,ss+i,sizeof ss-1-i,record,&c));
        assert(!ide_sse_finish(&s) && c.count==2);
    }
    ide_sse s; struct capture c={0};
    ide_sse_init(&s,a,sizeof a,b,sizeof b);
    for(size_t i=0;i<sizeof ss-1;i++)
        assert(!ide_sse_feed(&s,ss+i,1,record,&c));
    assert(!ide_sse_finish(&s) && c.count==2);
    /* Exact capacity, overflow, and terminal state. */
    ide_ndjson n;
    c.count=0;
    ide_ndjson_init(&n,a,2);
    assert(!ide_ndjson_feed(&n,"{}\n",3,record,&c));
    assert(!ide_ndjson_finish(&n) && c.count==1);
    assert(ide_ndjson_feed(&n,"[]\n",3,record,&c)!=0);
    c.count=0;
    ide_ndjson_init(&n,a,1);
    assert(ide_ndjson_feed(&n,"{}\n",3,record,&c)!=0);
    assert(ide_ndjson_finish(&n)!=0 && c.count==0);
    const char exact[]="data: {}\n\ndata: [DONE]\n\n";
    ide_sse_init(&s,a,12,b,6);
    assert(!ide_sse_feed(&s,exact,sizeof exact-1,record,&c));
    assert(!ide_sse_finish(&s) && c.count==1);
    assert(ide_sse_feed(&s,exact,sizeof exact-1,record,&c)!=0);
    c.count=0;
    ide_sse_init(&s,a,7,b,6);
    assert(ide_sse_feed(&s,exact,sizeof exact-1,record,&c)!=0);
    assert(ide_sse_finish(&s)!=0 && c.count==0);
    ide_sse_init(&s,a,12,b,1);
    assert(ide_sse_feed(&s,exact,sizeof exact-1,record,&c)!=0);
    assert(ide_sse_finish(&s)!=0 && c.count==0);
    /* Reject duplicate completion and data after completion. */
    const char duplicate[]="data: [DONE]\n\ndata: [DONE]\n\n";
    const char late[]="data: [DONE]\n\ndata: {}\n\n";
    ide_sse_init(&s,a,sizeof a,b,sizeof b);
    assert(ide_sse_feed(&s,duplicate,sizeof duplicate-1,record,&c)!=0);
    assert(ide_sse_finish(&s)!=0 && c.count==0);
    ide_sse_init(&s,a,sizeof a,b,sizeof b);
    assert(ide_sse_feed(&s,late,sizeof late-1,record,&c)!=0);
    assert(ide_sse_finish(&s)!=0 && c.count==0);
    const char utf[]="\"\xc4\x8d\"\n";
    unsigned count=0;
    ide_ndjson_init(&n,a,sizeof a);
    for(size_t i=0;i<sizeof utf-1;i++)
        assert(!ide_ndjson_feed(&n,utf+i,1,unicode_record,&count));
    assert(!ide_ndjson_finish(&n) && count==1);
    return 0;
}

/* Coordinated regression validation. */
