/* SPDX-License-Identifier: Apache-2.0 */
#include "llama_json.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static ide_json_token tokens[1024];
static char content[64];
static ide_llama_reply reply;
static int parse(const char *p,int stream)
{
    return ide_llama_decode(p,strlen(p),stream,tokens,1024,content,sizeof content,&reply);
}
int main(void)
{
    CHECK(!parse("{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"a\\u0000b\\ud83d\\ude00\"},\"finish_reason\":\"stop\"}]}",0));
    CHECK(reply.has_content && reply.finished && !reply.truncated && reply.content_len==7 && !memcmp(content,"a\0b\xf0\x9f\x98\x80",7));
    CHECK(!parse("{\"choices\":[{\"index\":0,\"delta\":{\"role\":\"assistant\"},\"finish_reason\":null}]}",1));
    CHECK(!reply.finished && !reply.has_content);
    CHECK(!parse("{\"choices\":[{\"index\":0,\"delta\":{\"content\":\"hi\"},\"finish_reason\":null}]}",1));
    CHECK(reply.content_len==2 && !memcmp(content,"hi",2));
    CHECK(!parse("{\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"length\"}]}",1));
    CHECK(reply.finished && reply.truncated);
    CHECK(!parse("{\"error\":{\"message\":\"secret\"}}",0) && reply.remote_error);
    const char *bad[]={
        "{}","{\"choices\":[]}","{\"choices\":[{},{}]}",
        "{\"error\":{},\"choices\":[]}",
        "{\"choices\":[{\"index\":1,\"delta\":{},\"finish_reason\":\"stop\"}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"content\":7},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"content\":\"x\",\"\\u0063ontent\":\"y\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"tool_calls\":[{}]},\"finish_reason\":\"stop\"}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"tool_calls\"}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"role\":\"user\"},\"finish_reason\":null}]}",
        "{\"choices\":[{\"index\":0,\"delta\":{\"content\":\"\\ud800\"},\"finish_reason\":null}]}"
    };
    for(size_t i=0;i<sizeof bad/sizeof *bad;++i) CHECK(parse(bad[i],1)!=0);
    const char *valid="{\"choices\":[{\"index\":0,\"delta\":{\"content\":\"abc\"},\"finish_reason\":null}]}";
    CHECK(ide_llama_decode(valid,strlen(valid),1,tokens,1024,content,3,&reply)!=0);
    CHECK(ide_llama_decode(valid,strlen(valid),1,tokens,2,content,sizeof content,&reply)!=0);
    return 0;
}
