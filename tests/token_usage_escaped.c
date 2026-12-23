/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/token_usage_json.h"
#include <assert.h>
#include <string.h>
int main(void)
{
    ide_json_token t[64];
    size_t n;
    libai_token_usage u;
    const char *s="{\"\\u0075sage\":{\"prompt\\u005ftokens\":12,\"completion_tokens\":3}}";
    assert(!ide_json_parse(s,strlen(s),t,64,&n));
    assert(!libai_usage_compatible(s,t,n,&u));
    assert(u.known==3 && u.input==12 && u.output==3);
    s="{\"eval_count\":1,\"\\u0065val_count\":2}";
    assert(!ide_json_parse(s,strlen(s),t,64,&n));
    assert(libai_usage_ollama(s,t,n,&u));
    assert(!u.known);
    return 0;
}
