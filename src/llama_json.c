/* SPDX-License-Identifier: Apache-2.0 */
#include "llama_json.h"
#include "json_strings.h"
#include "token_usage_json.h"
static size_t field(const char *p,const ide_json_token *t,size_t obj,const char *name)
{
    if(t[obj].kind!=IDE_JSON_OBJECT) return 0;
    for(size_t i=obj+1;i<t[obj].next;i=t[i+1].next)
        if(key(p,t[i],name)) return i+1;
    return 0;
}
int libai_llama_decode_detailed_frame(const char *p,size_t n,int streaming,ide_json_token *t,size_t cap,
    char *content,size_t cc,ide_llama_reply *out,int *ignored_metadata,libai_completion_details *details)
{
    if(details) *details=(libai_completion_details){0};
    if(ignored_metadata) *ignored_metadata=0;
    if(!out) return -1;
    *out=(ide_llama_reply){0};
    if(cap>1024u) cap=1024u;
    size_t count;
    if(ide_json_parse(p,n,t,cap,&count) || t[0].kind!=IDE_JSON_OBJECT ||
        unique_keys(p,t,count)) return -1;
    size_t choices=field(p,t,0,"choices"), error=field(p,t,0,"error");
    if(error) {
        if(choices || t[error].kind!=IDE_JSON_OBJECT) return -1;
        out->remote_error=1;
        return 0;
    }
    if(!choices || t[choices].kind!=IDE_JSON_ARRAY) return -1;
    if(streaming && t[choices].next==choices+1) {
        ide_llama_reply v={0};
        libai_completion_details d={0};
        if(libai_usage_compatible(p,t,count,&v.usage) ||
            (details && libai_completion_compatible_cache(p,t,count,v.usage,&d)) ||
            (!v.usage.known && !d.cached_input_known)) return -1;
        v.usage_only=1;
        *out=v;
        if(details) *details=d;
        return 0;
    }
    size_t item=choices+1;
    if(item>=t[choices].next || t[item].kind!=IDE_JSON_OBJECT ||
        t[item].next!=t[choices].next) return -1;
    size_t index=field(p,t,item,"index");
    if(!index || t[index].kind!=IDE_JSON_NUMBER ||
        t[index].end-t[index].start!=1 || p[t[index].start]!='0') return -1;
    size_t msg=field(p,t,item,streaming?"delta":"message");
    if(!msg || t[msg].kind!=IDE_JSON_OBJECT ||
        field(p,t,item,streaming?"message":"delta")) return -1;
    size_t reason=field(p,t,item,"finish_reason");
    ide_llama_reply v={0};
    libai_completion_details d={0};
    if(libai_usage_compatible(p,t,count,&v.usage) ||
        (details && libai_completion_compatible_cache(p,t,count,v.usage,&d))) return -1;
    if(!reason) return -1;
    if(t[reason].kind!=IDE_JSON_NULL) {
        if(t[reason].kind!=IDE_JSON_STRING) return -1;
        if(key(p,t[reason],"length") || key(p,t[reason],"content_filter"))
            v.truncated=1;
        else if(!key(p,t[reason],"stop")) return -1;
        v.finished=1;
    }
    size_t role=field(p,t,msg,"role");
    if(role && (t[role].kind!=IDE_JSON_STRING || !key(p,t[role],"assistant")))
        return -1;
    size_t tools=field(p,t,msg,"tool_calls"), function=field(p,t,msg,"function_call");
    /* An explicit empty tool list represents no tools, just like omission
     * or null. Still reject actual calls and malformed list types. */
    if((tools && t[tools].kind!=IDE_JSON_NULL &&
        (t[tools].kind!=IDE_JSON_ARRAY || t[tools].next!=tools+1)) ||
        (function && t[function].kind!=IDE_JSON_NULL)) return -1;
    size_t metadata=field(p,t,msg,"reasoning_content");
    if(metadata && t[metadata].kind!=IDE_JSON_STRING && t[metadata].kind!=IDE_JSON_NULL) return -1;
    int nonempty_metadata=metadata && t[metadata].kind==IDE_JSON_STRING &&
        t[metadata].end-t[metadata].start>2;
    size_t refusal=field(p,t,msg,"refusal");
    if(refusal && t[refusal].kind!=IDE_JSON_STRING && t[refusal].kind!=IDE_JSON_NULL) return -1;
    int nonempty_refusal=refusal && t[refusal].kind==IDE_JSON_STRING &&
        t[refusal].end-t[refusal].start>2;
    size_t data=field(p,t,msg,"content");
    if(data && t[data].kind!=IDE_JSON_STRING && t[data].kind!=IDE_JSON_NULL) return -1;
    if(nonempty_refusal) {
        /* An explicit refusal isn't an ordinary answered completion. Do
         * not copy its text or the associated content, reasoning or usage. */
        if(!streaming && (!v.finished || !role)) return -1;
        out->remote_error=1;
        return 0;
    }
    if(data && t[data].kind!=IDE_JSON_NULL) {
        if(decode(p,t[data],content,cc,&v.content_len)) return -1;
        v.has_content=1;
    }
    if(!streaming && (!v.has_content || !v.finished || !role)) return -1;
    /* A genuinely empty delta can be a no-op compatible stream frame.
     * It does not complete the stream (finish_reason and [DONE] are still
     * required), and arbitrary unknown-field-only deltas remain invalid. */
    if(streaming && !v.has_content && !v.finished && !role && !nonempty_metadata &&
        t[msg].next!=msg+1) return -1;
    *out=v;
    if(details && !v.truncated) *details=d;
    if(ignored_metadata) *ignored_metadata=nonempty_metadata;
    return 0;
}
int libai_llama_decode_frame(const char *p,size_t n,int streaming,ide_json_token *t,size_t cap,
    char *content,size_t cc,ide_llama_reply *out,int *ignored_metadata)
{
    return libai_llama_decode_detailed_frame(p,n,streaming,t,cap,content,cc,out,ignored_metadata,NULL);
}
int ide_llama_decode(const char *p,size_t n,int streaming,ide_json_token *t,size_t cap,
    char *content,size_t cc,ide_llama_reply *out)
{
    return libai_llama_decode_frame(p,n,streaming,t,cap,content,cc,out,NULL);
}
