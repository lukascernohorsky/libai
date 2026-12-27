/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_TOKEN_USAGE_JSON_H
#define LIBAI_TOKEN_USAGE_JSON_H
#include "token_usage.h"
#include "json.h"
#include "json_strings.h"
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
        unsigned flag=0;
        if (key(s,t[i],"prompt_eval_count")) flag=LIBAI_USAGE_INPUT;
        if (key(s,t[i],"eval_count")) flag=LIBAI_USAGE_OUTPUT;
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
/* Parse usage object in llama.cpp/OpenAI-compatible responses. */
static inline int libai_usage_compatible(const char *s,const ide_json_token *t,size_t count,libai_token_usage *out)
{
    libai_token_usage u={0,0,0};
    if (!out) return -1;
    *out=u;
    if (!s||!t||!count||t[0].kind!=IDE_JSON_OBJECT||t[0].next!=count) return -1;
    int seen=0;
    for (size_t i=1;i<count;) {
        size_t v=i+1;
        if (v>=count||t[i].kind!=IDE_JSON_STRING||t[v].next<=v||t[v].next>count) return -1;
        if (key(s,t[i],"usage")) {
            if (seen++) return -1;
            if (t[v].kind==IDE_JSON_NULL) {i=t[v].next;continue;}
            if (t[v].kind!=IDE_JSON_OBJECT) return -1;
            for (size_t j=v+1;j<t[v].next;) {
                size_t k=j+1;
                if (k>=t[v].next||t[j].kind!=IDE_JSON_STRING||t[k].next<=k||t[k].next>t[v].next) return -1;
                unsigned flag=0;
                if (key(s,t[j],"prompt_tokens")) flag=LIBAI_USAGE_INPUT;
                if (key(s,t[j],"completion_tokens")) flag=LIBAI_USAGE_OUTPUT;
                if (flag) {
                    if ((u.known&flag)||libai_usage_number(s,t[k],flag==LIBAI_USAGE_INPUT?&u.input:&u.output)) return -1;
                    u.known|=flag;
                }
                j=t[k].next;
            }
        }
        i=t[v].next;
    }
    *out=u;
    return 0;
}
/* Cache fields are optional provider measurements, not inferred from other
 * counters. Caller passed a validated token array and its ordinary usage. */
static inline int libai_completion_cache_consistent(const libai_completion_details *d)
{
    return !d->cached_input_known || !(d->usage.known & LIBAI_USAGE_INPUT) ||
        d->cached_input<=d->usage.input;
}
static inline int libai_completion_ollama_cache(const char *s,const ide_json_token *t,size_t count,
    libai_token_usage usage,libai_completion_details *out)
{
    libai_completion_details d={.usage=usage};
    *out=(libai_completion_details){0};
    int seen=0;
    for(size_t i=1;i<count;i=t[i+1].next) {
        if(!key(s,t[i],"prompt_eval_cached_count")) continue;
        if(seen++) return -1;
        if(t[i+1].kind==IDE_JSON_NULL) continue;
        if(libai_usage_number(s,t[i+1],&d.cached_input)) return -1;
        d.cached_input_known=1;
    }
    if(!libai_completion_cache_consistent(&d)) return -1;
    *out=d;
    return 0;
}
static inline int libai_completion_compatible_cache(const char *s,const ide_json_token *t,size_t count,
    libai_token_usage usage,libai_completion_details *out)
{
    libai_completion_details d={.usage=usage};
    *out=(libai_completion_details){0};
    int seen_usage=0,seen_details=0,seen_cache=0;
    for(size_t i=1;i<count;i=t[i+1].next) {
        if(!key(s,t[i],"usage")) continue;
        if(seen_usage++) return -1;
        size_t u=i+1;
        if(t[u].kind==IDE_JSON_NULL) continue;
        if(t[u].kind!=IDE_JSON_OBJECT) return -1;
        for(size_t j=u+1;j<t[u].next;j=t[j+1].next) {
            if(!key(s,t[j],"prompt_tokens_details")) continue;
            if(seen_details++) return -1;
            size_t detail=j+1;
            if(t[detail].kind==IDE_JSON_NULL) continue;
            if(t[detail].kind!=IDE_JSON_OBJECT) return -1;
            for(size_t k=detail+1;k<t[detail].next;k=t[k+1].next) {
                if(!key(s,t[k],"cached_tokens")) continue;
                if(seen_cache++) return -1;
                if(t[k+1].kind==IDE_JSON_NULL) continue;
                if(libai_usage_number(s,t[k+1],&d.cached_input)) return -1;
                d.cached_input_known=1;
            }
        }
    }
    if(!libai_completion_cache_consistent(&d)) return -1;
    *out=d;
    return 0;
}
#endif
