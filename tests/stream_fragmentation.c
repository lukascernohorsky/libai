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
    return 0;
}
