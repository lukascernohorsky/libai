/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage_json.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    char json[128];
    ide_json_token t[64];
    size_t count,total;
    libai_token_usage u;
    snprintf(json,sizeof json,"{\"prompt_eval_count\":%zu,\"eval_count\":1}",SIZE_MAX);
    assert(!ide_json_parse(json,strlen(json),t,64,&count));
    assert(!libai_usage_ollama(json,t,count,&u));
    assert(u.input==SIZE_MAX && u.output==1);
    assert(libai_usage_total(u,&total)==-1);
    const char *bad[]={
        "{\"eval_count\":999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999999}",
        "{\"eval_count\":1e2}",
        "{\"eval_count\":\"1\"}",
        "{\"eval_count\":true}",
        "{\"eval_count\":null}"
    };
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){
        assert(!ide_json_parse(bad[i],strlen(bad[i]),t,64,&count));
        u=(libai_token_usage){1,2,3};
        assert(libai_usage_ollama(bad[i],t,count,&u)==-1);
        assert(!u.known && !u.input && !u.output);
    }
    return 0;
}
