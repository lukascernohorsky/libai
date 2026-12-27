/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_json.h"
#include <string.h>

#include "json_strings.h"
#include "token_usage_json.h"

/* Bound quadratic duplicate checking independently of caller capacity. */
#define MAX_REPLY_TOKENS 1024u
int libai_ollama_decode_detailed_frame(const char *p, size_t n, ide_json_token *t,
    size_t cap, char *content, size_t cc, char *error, size_t ec,
    ide_ollama_reply *out,int *ignored_metadata,libai_completion_details *details)
{
    if (details) *details=(libai_completion_details){0};
    if (ignored_metadata) *ignored_metadata=0;
    size_t count;
    int nonempty_metadata=0;
    ide_ollama_reply v = {0};
    if (!out) return -1;
    *out = v;
    if (cap > MAX_REPLY_TOKENS) cap = MAX_REPLY_TOKENS;
    if (ide_json_parse(p,n,t,cap,&count) || t[0].kind != IDE_JSON_OBJECT)
        return -1;
    /* Reject duplicate decoded keys in every object, including unknown fields. */
    for (size_t i = 0; i < count; ++i) {
        if (t[i].kind != IDE_JSON_OBJECT) continue;
        for (size_t a = i+1; a < t[i].next; a = t[a+1].next)
            for (size_t b = t[a+1].next; b < t[i].next; b = t[b+1].next)
                if (equal(read_token(p,t[a]),read_token(p,t[b]))) return -1;
    }
    libai_completion_details d={0};
    if (libai_usage_ollama(p,t,count,&v.usage) ||
        (details && libai_completion_ollama_cache(p,t,count,v.usage,&d))) return -1;
    int has_reason = 0;
    for (size_t i = 1; i < count; i = t[i+1].next) {
        ide_json_token x = t[i+1];
        if (key(p,t[i],"done")) {
            if (x.kind != IDE_JSON_TRUE && x.kind != IDE_JSON_FALSE) return -1;
            v.has_done = 1; v.done = x.kind == IDE_JSON_TRUE;
        } else if (key(p,t[i],"done_reason")) {
            if (x.kind != IDE_JSON_STRING) return -1;
            if (!key(p,x,"")) {
                has_reason = 1;
                if (key(p,x,"length")) v.truncated = 1;
                else if (!key(p,x,"stop")) return -1;
            }
        } else if (key(p,t[i],"error")) {
            if (decode(p,x,error,ec,&v.error_len)) return -1;
            v.has_error = 1;
        } else if (key(p,t[i],"message")) {
            if (x.kind != IDE_JSON_OBJECT) return -1;
            for (size_t j = i+2; j < x.next; j = t[j+1].next) {
                ide_json_token y = t[j+1];
                if (key(p,t[j],"content")) {
                    if (decode(p,y,content,cc,&v.content_len)) return -1;
                    v.has_content = 1;
                } else if (key(p,t[j],"thinking")) {
                    if (y.kind!=IDE_JSON_STRING && y.kind!=IDE_JSON_NULL) return -1;
                    nonempty_metadata=y.kind==IDE_JSON_STRING && y.end-y.start>2;
                } else if (key(p,t[j],"role")) {
                    if (y.kind != IDE_JSON_STRING || !key(p,y,"assistant")) return -1;
                } else if (key(p,t[j],"tool_calls")) {
                    if (y.kind != IDE_JSON_NULL &&
                        (y.kind != IDE_JSON_ARRAY || y.next != j+2)) return -1;
                } else if (key(p,t[j],"function_call") && y.kind != IDE_JSON_NULL) return -1;
            }
        }
    }
    if (v.has_error ? (v.has_content || v.has_done || has_reason || nonempty_metadata) : !v.has_done) return -1;
    if (has_reason && !v.done) return -1;
    *out = v;
    if (details && !v.has_error && !v.truncated) *details=d;
    if (ignored_metadata) *ignored_metadata=nonempty_metadata;
    return 0;
}
int libai_ollama_decode_frame(const char *p,size_t n,ide_json_token *t,size_t cap,
    char *content,size_t cc,char *error,size_t ec,ide_ollama_reply *out,int *ignored_metadata)
{
    return libai_ollama_decode_detailed_frame(p,n,t,cap,content,cc,error,ec,out,ignored_metadata,NULL);
}
int ide_ollama_decode(const char *p,size_t n,ide_json_token *t,size_t cap,
    char *content,size_t cc,char *error,size_t ec,ide_ollama_reply *out)
{
    return libai_ollama_decode_frame(p,n,t,cap,content,cc,error,ec,out,NULL);
}

#include "ollama_tags.h"
#include <stdlib.h>
/* Validate the entire response before emitting any model. */
ide_provider_result ide_ollama_tags_decode(const char *p, size_t n,
    ide_provider_sink sink, void *arg)
{
    ide_json_token *t = malloc(4096u * sizeof *t);
    char name[1024];
    size_t count, array = 0, len;
    ide_provider_result result = IDE_PROVIDER_PROTOCOL;
    if (!t) return IDE_PROVIDER_MEMORY;
    if (!sink) {result=IDE_PROVIDER_INVALID;goto done;}
    if (ide_json_parse(p,n,t,4096,&count) ||
        t[0].kind != IDE_JSON_OBJECT) goto done;
    for (size_t i=0; i<count; ++i) {
        if (t[i].kind != IDE_JSON_OBJECT) continue;
        for (size_t a=i+1; a<t[i].next; a=t[a+1].next)
            for (size_t b=t[a+1].next; b<t[i].next; b=t[b+1].next)
                if (equal(read_token(p,t[a]),read_token(p,t[b]))) goto done;
    }
    for (size_t i=1; i<count; i=t[i+1].next) {
        if (key(p,t[i],"error")) {
            if (t[i+1].kind==IDE_JSON_STRING) result=IDE_PROVIDER_REMOTE;
            goto done;
        }
        if (key(p,t[i],"models")) array=i+1;
    }
    if (!array || t[array].kind != IDE_JSON_ARRAY) goto done;
    for (int pass=0; pass<2; ++pass) {
        for (size_t i=array+1; i<t[array].next; i=t[i].next) {
            size_t field=0, model=0;
            if (t[i].kind != IDE_JSON_OBJECT) goto done;
            for (size_t j=i+1; j<t[i].next; j=t[j+1].next) {
                if (key(p,t[j],"name")) field=j+1;
                else if (key(p,t[j],"model")) model=j+1;
            }
            /* Preserve the established name field when present; accept the
             * model identifier as a fallback for model-only list entries. */
            if (!field) field=model;
            if (!field || decode(p,t[field],name,sizeof name,&len) || !len)
                goto done;
            for (size_t j=0; j<len; ++j)
                if ((unsigned char)name[j]<32 || name[j]==127) goto done;
            if (pass && sink(IDE_PROVIDER_MODEL,(ide_provider_text){name,len},arg)) {
                result=IDE_PROVIDER_SINK;goto done;
            }
        }
    }
    result=IDE_PROVIDER_OK;
done:
    free(t);
    return result;
}
