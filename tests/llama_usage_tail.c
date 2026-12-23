/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/llama_json.h"
#include <assert.h>
#include <string.h>
int main(void)
{
    ide_json_token t[128];
    ide_llama_reply r;
    char buf[64];
    const char *ok="{\"choices\":[],\"usage\":{\"prompt_tokens\":42,\"completion_tokens\":7}}";
    assert(!ide_llama_decode(ok,strlen(ok),1,t,128,buf,sizeof buf,&r));
    assert(r.usage_only && !r.has_content && !r.finished);
    assert(r.usage.known==3 && r.usage.input==42 && r.usage.output==7);
    assert(ide_llama_decode(ok,strlen(ok),0,t,128,buf,sizeof buf,&r));
    const char *bad="{\"choices\":[],\"usage\":null}";
    assert(ide_llama_decode(bad,strlen(bad),1,t,128,buf,sizeof buf,&r));
    return 0;
}
