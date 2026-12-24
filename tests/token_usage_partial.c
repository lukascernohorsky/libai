/* SPDX-License-Identifier: Apache-2.0 */
#include "token_usage_json.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct {
    const char *ollama, *compatible;
    unsigned known;
    size_t input, output;
} sample;
int main(void)
{
    const sample cases[]={
        {"{}","{}",0,0,0},
        {"{}","{\"usage\":{}}",0,0,0},
        {"{}","{\"usage\":{\"total_tokens\":42}}",0,0,0},
        {"{\"prompt_eval_count\":0}","{\"usage\":{\"prompt_tokens\":0}}",LIBAI_USAGE_INPUT,0,0},
        {"{\"eval_count\":0}","{\"usage\":{\"completion_tokens\":0}}",LIBAI_USAGE_OUTPUT,0,0},
        {"{\"prompt_eval_count\":42}","{\"usage\":{\"prompt_tokens\":42}}",LIBAI_USAGE_INPUT,42,0},
        {"{\"eval_count\":7}","{\"usage\":{\"completion_tokens\":7}}",LIBAI_USAGE_OUTPUT,0,7},
        {"{\"prompt_eval_count\":42,\"eval_count\":0}",
         "{\"usage\":{\"completion_tokens\":0,\"prompt_tokens\":42}}",3,42,0},
        {"{\"eval_count\":7,\"prompt_eval_count\":0}",
         "{\"usage\":{\"prompt_tokens\":0,\"completion_tokens\":7}}",3,0,7},
        {"{\"eval_count\":0,\"prompt_eval_count\":0}",
         "{\"usage\":{\"prompt_tokens\":0,\"completion_tokens\":0}}",3,0,0},
        {"{\"eval_count\":7,\"prompt_eval_count\":42}",
         "{\"usage\":{\"prompt_tokens\":42,\"completion_tokens\":7,\"total_tokens\":49}}",3,42,7}
    };
    for(size_t i=0;i<sizeof cases/sizeof cases[0];++i) {
        const sample *s=&cases[i];
        for(unsigned protocol=0;protocol<2;++protocol) {
            const char *json=protocol?s->compatible:s->ollama;
            ide_json_token tokens[64];
            size_t n,total=99;
            libai_token_usage usage={77,88,3};
            CHECK(!ide_json_parse(json,strlen(json),tokens,64,&n));
            CHECK(!(protocol?libai_usage_compatible(json,tokens,n,&usage):
                libai_usage_ollama(json,tokens,n,&usage)));
            CHECK(usage.known==s->known && usage.input==s->input && usage.output==s->output);
            CHECK(libai_usage_total(usage,&total)==(s->known==3?0:-1));
            CHECK(total==(s->known==3?s->input+s->output:0));
        }
    }
    return 0;
}
