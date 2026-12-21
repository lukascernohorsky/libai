/* SPDX-License-Identifier: Apache-2.0 */
#include "json.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while(0)
int main(void)
{
    ide_json_token t[128]; size_t n;
    const char *good[]={"null","true","false","-0.1E+2","[]","{}",
        "{\"message\":{\"content\":\"\\uD83D\\uDE00\"},\"done\":false}",
        "\"\xf0\x9f\x98\x80\""," [1,2,3] \r\n","\"\\u0000\""};
    const char *bad[]={""," ","01","-","1.","1e+","[1,]","{\"a\":}",
        "{1:2}","true false","\"\\x\"","\"\\uD800\"","\"\\uDC00\"",
        "\"\xc0\x80\"","\"\xed\xa0\x80\"","\"\xf4\x90\x80\x80\"",
        "\"\xe2\x82\"","\"a\nb\"","[","{\"a\":1,}","[1 2]"};
    for(size_t i=0;i<sizeof good/sizeof *good;++i)
        CHECK(!ide_json_parse(good[i],strlen(good[i]),t,128,&n) && n && t[0].next==n);
    for(size_t i=0;i<sizeof bad/sizeof *bad;++i)
        CHECK(ide_json_parse(bad[i],strlen(bad[i]),t,128,&n)==-1 && !n);
    const char obj[]="{\"a\":[1],\"b\":true}";
    CHECK(!ide_json_parse(obj,sizeof obj-1,t,128,&n));
    CHECK(n==6 && t[0].kind==IDE_JSON_OBJECT && t[2].kind==IDE_JSON_ARRAY &&
          t[2].next==4 && t[5].kind==IDE_JSON_TRUE);
    CHECK(ide_json_parse(obj,sizeof obj-1,t,5,&n)==-1 && !n);
    CHECK(ide_json_parse("null",4,t,0,&n)==-1 && !n);
    CHECK(ide_json_parse("null",IDE_JSON_MAX_BYTES+1,t,128,&n)==-1);
    CHECK(ide_json_parse("\"a\0b\"",5,t,128,&n)==-1);
    char deep[2*IDE_JSON_MAX_DEPTH+2];
    memset(deep,'[',IDE_JSON_MAX_DEPTH);
    memset(deep+IDE_JSON_MAX_DEPTH,']',IDE_JSON_MAX_DEPTH);
    CHECK(!ide_json_parse(deep,2*IDE_JSON_MAX_DEPTH,t,128,&n));
    memmove(deep+1,deep,2*IDE_JSON_MAX_DEPTH);
    deep[0]='[';deep[2*IDE_JSON_MAX_DEPTH+1]=']';
    CHECK(ide_json_parse(deep,sizeof deep,t,128,&n)==-1);
    return 0;
}
