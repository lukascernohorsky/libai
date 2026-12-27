/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_request.h"
#include "json.h"
#include <string.h>
#include <limits.h>
#include <stdio.h>
typedef struct { char *p; size_t n, cap; } writer;
static int put(writer *w, const char *p, size_t n)
{
    if(n > w->cap-w->n) return 0;
    if(w->p) memcpy(w->p+w->n,p,n);
    w->n+=n; return 1;
}
static int literal(writer *w,const char *p) { return put(w,p,strlen(p)); }
static size_t utf8(const unsigned char *p,size_t n)
{
    unsigned c=p[0], v, min; size_t k;
    if(c>=0xc2 && c<=0xdf) {k=2;v=c&31u;min=0x80;}
    else if(c>=0xe0 && c<=0xef) {k=3;v=c&15u;min=0x800;}
    else if(c>=0xf0 && c<=0xf4) {k=4;v=c&7u;min=0x10000;}
    else return 0;
    if(n<k) return 0;
    for(size_t j=1;j<k;++j) {
        if((p[j]&0xc0u)!=0x80u) return 0;
        v=(v<<6)|(p[j]&63u);
    }
    return v>=min && v<=0x10ffff && !(v>=0xd800 && v<=0xdfff) ? k : 0;
}
static int quoted(writer *w,ide_chat_text s)
{
    static const char hex[]="0123456789abcdef";
    if((!s.data && s.len) || s.len>IDE_JSON_MAX_BYTES || !literal(w,"\"")) return 0;
    for(size_t i=0;i<s.len;) {
        unsigned c=(unsigned char)s.data[i];
        if(c<32) {
            char e[6]={'\\','u','0','0',hex[c>>4],hex[c&15]};
            if(!put(w,e,6)) return 0;
            ++i;
        } else if(c=='"' || c=='\\') {
            char e[2]={'\\',(char)c};
            if(!put(w,e,2)) return 0;
            ++i;
        } else {
            size_t k=c<128?1:utf8((const unsigned char *)s.data+i,s.len-i);
            if(!k || !put(w,s.data+i,k)) return 0;
            i+=k;
        }
    }
    return literal(w,"\"");
}
int ide_chat_request(ide_chat_text model,const ide_chat_message *m,size_t count,
    int stream,char *out,size_t cap,size_t *len)
{
    static const char *const roles[]={"system","user","assistant"};
    if(!len) return -1;
    *len=0;
    if((!out && cap) || (out && !cap) || !model.data || !model.len || !m || !count ||
       count>1024 || (stream!=0 && stream!=1)) return -1;
    writer w={out,0,out?cap-1:IDE_JSON_MAX_BYTES};
    if(w.cap>IDE_JSON_MAX_BYTES) w.cap=IDE_JSON_MAX_BYTES;
    if(!literal(&w,"{\"model\":") || !quoted(&w,model) ||
       !literal(&w,",\"messages\":[")) return -1;
    for(size_t i=0;i<count;++i) {
        if((unsigned)m[i].role>=3u ||
           (i && !literal(&w,",")) ||
           !literal(&w,"{\"role\":\"") || !literal(&w,roles[m[i].role]) ||
           !literal(&w,"\",\"content\":") || !quoted(&w,m[i].content) ||
           !literal(&w,"}")) return -1;
    }
    if(!literal(&w,stream?"],\"stream\":true}":"],\"stream\":false}")) return -1;
    if(out) out[w.n]='\0';
    *len=w.n; return 0;
}

int libai_llama_request_options(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,libai_llama_generation_options opts,
    char *out,size_t cap,size_t *len)
{
    if (!len) return -1;
    *len=0;
    if (opts.output_tokens>INT_MAX) return -1;
    if (ide_chat_request(model,m,count,stream,out,cap,len)) return -1;
    if (!opts.output_tokens) return 0;
    size_t start=*len-1;
    char suffix[64];
    int n=snprintf(suffix,sizeof suffix,",\"max_tokens\":%zu}",opts.output_tokens);
    *len=0;
    if (n<0 || (size_t)n>=sizeof suffix || (out && (size_t)n>=cap-start) ||
        (size_t)n>IDE_JSON_MAX_BYTES-start) return -1;
    if(out) memcpy(out+start,suffix,(size_t)n+1);
    *len=start+(size_t)n;
    return 0;
}
