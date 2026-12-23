/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage_json.h"
#include <assert.h>
static int parse(const char *s,libai_token_usage *u)
{
    ide_json_token t[64]; size_t n;
    if (ide_json_parse(s,strlen(s),t,64,&n)) return -1;
    return libai_usage_ollama(s,t,n,u);
}
int main(void)
{
    libai_token_usage u;
    assert(parse("{\"prompt_eval_count\":123,\"eval_count\":0}",&u)==0);
    assert(u.known==3 && u.input==123 && u.output==0);
    assert(parse("{\"message\":{\"eval_count\":9}}",&u)==0 && u.known==0);
    assert(parse("{\"eval_count\":1,\"eval_count\":2}",&u)==-1);
    assert(parse("{\"eval_count\":1.5}",&u)==-1);
    assert(parse("{\"eval_count\":-1}",&u)==-1);
    ide_json_token t[64]; size_t n;
    const char *s="{\"usage\":{\"prompt_tokens\":42,\"completion_tokens\":7}}";
    assert(ide_json_parse(s,strlen(s),t,64,&n)==0);
    assert(libai_usage_compatible(s,t,n,&u)==0 && u.known==3 && u.input==42 && u.output==7);
    s="{\"usage\":null}";
    assert(ide_json_parse(s,strlen(s),t,64,&n)==0);
    assert(libai_usage_compatible(s,t,n,&u)==0 && u.known==0);
    return 0;
}
