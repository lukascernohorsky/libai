/* SPDX-License-Identifier: Apache-2.0 */
#include "json.h"
#include "ndjson.h"
#include "sse.h"
#include <assert.h>
#include <string.h>
static int reject(void *p,const char *s,size_t n)
{
    (void)p; (void)s; (void)n;
    return -1;
}
int main(void)
{
    const char *bad[]={"", "{", "[1,", "{\"a\":}", "[1,]", "true false",
        "\"\\q\"", "\"\\u12\"", "01", "1e", "{\"a\" 1}"};
    ide_json_token t[64];
    size_t count;
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){
        count=99;
        assert(ide_json_parse(bad[i],strlen(bad[i]),t,64,&count)!=0);
        assert(count==0);
    }
    const char good[]="{\"text\":\"\\u010d\\u00e9\",\"values\":[true,false,null]}";
    assert(!ide_json_parse(good,strlen(good),t,64,&count));
    assert(t[0].kind==IDE_JSON_OBJECT && t[0].next==count);
    /* Root plus three scalar children: exact token capacity. */
    const char array[]="[0,1,2]";
    for(size_t cap=0;cap<4;cap++){
        count=99;
        assert(ide_json_parse(array,sizeof array-1,t,cap,&count)!=0);
        assert(count==0);
    }
    assert(!ide_json_parse(array,sizeof array-1,t,4,&count));
    assert(count==4 && t[0].next==4);
    for(size_t i=1;i<4;i++){
        assert(t[i].kind==IDE_JSON_NUMBER && t[i].next==i+1);
        assert(t[i].end==t[i].start+1);
    }
    char deep[2*(IDE_JSON_MAX_DEPTH+2)+1];
    size_t depth=IDE_JSON_MAX_DEPTH+2;
    memset(deep,'[',depth);
    deep[depth]='0';
    memset(deep+depth+1,']',depth);
    count=99;
    assert(ide_json_parse(deep,sizeof deep,t,64,&count)!=0);
    assert(count==0);
    /* Every strict prefix of a complete object must be rejected. */
    const char nested[]="{\"a\":[1,-2.5e+3,{\"b\":\"x\\n\"}],\"c\":false}";
    for (size_t i=0;i<sizeof nested-1;i++) {
        count=99;
        assert(ide_json_parse(nested,i,t,64,&count)!=0);
        assert(count==0);
    }
    assert(!ide_json_parse(nested,sizeof nested-1,t,64,&count));
    assert(t[0].next==count);
    char a[32],b[32];
    ide_ndjson n;
    ide_ndjson_init(&n,a,sizeof a);
    assert(!ide_ndjson_feed(&n,"{}",2,reject,0));
    assert(ide_ndjson_finish(&n)!=0);
    ide_ndjson_init(&n,a,sizeof a);
    assert(ide_ndjson_feed(&n,"{}\n",3,reject,0)!=0);
    assert(ide_ndjson_feed(&n,"{}\n",3,reject,0)!=0);
    ide_sse s;
    ide_sse_init(&s,a,sizeof a,b,sizeof b);
    assert(ide_sse_finish(&s)!=0);
    ide_sse_init(&s,a,sizeof a,b,sizeof b);
    const char event[]="data: {}\n\n";
    assert(ide_sse_feed(&s,event,sizeof event-1,reject,0)!=0);
    assert(ide_sse_feed(&s,event,sizeof event-1,reject,0)!=0);
    return 0;
}
