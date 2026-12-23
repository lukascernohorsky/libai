/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TOKEN_USAGE_JSON_H
#define LIBAI_TOKEN_USAGE_JSON_H
#include "token_usage.h"
#include "json.h"
#include <string.h>
/* Parse nonnegative integral JSON token counts without floating-point rounding. */
static inline int libai_usage_number(const char *s, ide_json_token t, size_t *out)
{
    size_t n=0;
    if (t.kind!=IDE_JSON_NUMBER || t.start>=t.end) return -1;
    for (size_t i=t.start;i<t.end;i++) {
        unsigned char c=(unsigned char)s[i];
        if (c<'0'||c>'9'||n>(SIZE_MAX-(c-'0'))/10) return -1;
        n=n*10+(c-'0');
    }
    *out=n;
    return 0;
}
/* Caller supplies a validated token array from ide_json_parse. */
static inline int libai_usage_ollama(const char *s,const ide_json_token *t,size_t count,libai_token_usage *out)
{
    libai_token_usage u={0,0,0};
    if (!out) return -1;
    *out=u;
    if (!s||!t||!count||t[0].kind!=IDE_JSON_OBJECT||t[0].next!=count) return -1;
    for (size_t i=1;i<count;) {
        if (t[i].kind!=IDE_JSON_STRING||i+1>=count||t[i].end<t[i].start) return -1;
        size_t n=t[i].end-t[i].start;
        unsigned flag=0;
        if (n==19 && !memcmp(s+t[i].start,"\"prompt_eval_count\"",19)) flag=LIBAI_USAGE_INPUT;
        if (n==12 && !memcmp(s+t[i].start,"\"eval_count\"",12)) flag=LIBAI_USAGE_OUTPUT;
        size_t v=i+1;
        if (t[v].next<=v||t[v].next>count) return -1;
        if (flag) {
            if ((u.known&flag)||libai_usage_number(s,t[v],flag==LIBAI_USAGE_INPUT?&u.input:&u.output)) return -1;
            u.known|=flag;
        }
        i=t[v].next;
    }
    *out=u;
    return 0;
}
#endif
