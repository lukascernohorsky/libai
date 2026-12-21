/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_json.h"
#include <string.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d\n",__LINE__); return 1; } } while (0)
int main(void)
{
    ide_json_token t[128];
    ide_ollama_reply r;
    char c[64], e[64];
#define RUN(s) ide_ollama_decode(s,strlen(s),t,128,c,sizeof c,e,sizeof e,&r)
    CHECK(RUN("{\"message\":{\"content\":\"a\\u0000\\ud83d\\ude00\\n\"},\"done\":false}")==0);
    CHECK(r.has_content && r.content_len==7 && !r.done && r.has_done);
    CHECK(memcmp(c,"a\0\xf0\x9f\x98\x80\n",7)==0);
    CHECK(RUN("{\"done\":true}")==0 && r.done && !r.has_content);
    CHECK(RUN("{\"error\":\"oops\"}")==0 && r.has_error && r.error_len==4);
    CHECK(RUN("{\"d\\u006fne\":true}")==0 && r.done);
    CHECK(RUN("{\"done\":true,\"d\\u006fne\":false}")!=0);
    CHECK(RUN("{\"done\":true,\"extra\":{\"x\":1,\"\\u0078\":2}}")!=0);
    CHECK(RUN("{\"done\":0}")!=0);
    CHECK(RUN("{\"done\":true,\"message\":{\"content\":null}}")!=0);
    CHECK(RUN("{\"done\":true,\"error\":\"bad\"}")!=0);
    CHECK(RUN("{\"done\":true,\"done_reason\":\"length\"}")==0 && r.truncated);
    CHECK(RUN("{\"done\":true,\"done_reason\":\"stop\",\"message\":{\"role\":\"assistant\",\"content\":\"ok\",\"tool_calls\":[]}}")==0 && !r.truncated);
    CHECK(RUN("{\"done\":false,\"done_reason\":\"length\"}")!=0);
    CHECK(RUN("{\"done\":true,\"done_reason\":\"load\"}")!=0);
    CHECK(RUN("{\"done\":true,\"message\":{\"role\":\"user\",\"content\":\"bad\"}}")!=0);
    CHECK(RUN("{\"done\":true,\"message\":{\"content\":\"bad\",\"tool_calls\":[{}]}}")!=0);
    CHECK(RUN("{}")!=0);
    CHECK(RUN("[]")!=0);
    CHECK(RUN("{\"done\":true,}")!=0);
    const char *s="{\"done\":false,\"message\":{\"content\":\"abc\"}}";
    CHECK(ide_ollama_decode(s,strlen(s),t,128,c,3,e,sizeof e,&r)!=0);
    CHECK(ide_ollama_decode(s,strlen(s),t,128,c,4,e,sizeof e,&r)==0);
    CHECK(ide_ollama_decode(s,strlen(s),t,1,c,4,e,sizeof e,&r)!=0);
    return 0;
}
