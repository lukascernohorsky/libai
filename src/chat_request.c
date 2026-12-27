/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_request.h"
#include "ollama_request.h"
#include "json.h"
#include "json_strings.h"
#include <stdlib.h>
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

/* Append only fixed trusted field names and decimal numerals. Integer
 * formatting with an explicit dot produces the same wire bytes in every
 * LC_NUMERIC locale; no floating-point value is ever serialized. */
static int field_name(writer *w,const char *name,int *comma)
{
    if(*comma && !literal(w,",")) return 0;
    *comma=1;
    return literal(w,"\"") && literal(w,name) && literal(w,"\":");
}
static int integer_field(writer *w,const char *name,size_t value,int *comma)
{
    char number[32];
    int n=snprintf(number,sizeof number,"%zu",value);
    return n>0 && (size_t)n<sizeof number && field_name(w,name,comma) &&
        put(w,number,(size_t)n);
}
static int milli_field(writer *w,const char *name,unsigned value,int *comma)
{
    char number[16];
    int n=snprintf(number,sizeof number,"%u.%03u",value/1000u,value%1000u);
    return n>0 && (size_t)n<sizeof number && field_name(w,name,comma) &&
        put(w,number,(size_t)n);
}
static int sampling_fields(writer *w,libai_sampling_options opts,int *comma)
{
    return (!(opts.enabled & LIBAI_SAMPLING_TEMPERATURE) ||
            milli_field(w,"temperature",opts.temperature_milli,comma)) &&
        (!(opts.enabled & LIBAI_SAMPLING_TOP_P) ||
            milli_field(w,"top_p",opts.top_p_milli,comma)) &&
        (!(opts.enabled & LIBAI_SAMPLING_TOP_K) ||
            integer_field(w,"top_k",opts.top_k,comma)) &&
        (!(opts.enabled & LIBAI_SAMPLING_SEED) ||
            integer_field(w,"seed",opts.seed,comma));
}
int libai_stop_sequences_valid(libai_stop_sequences stop)
{
    if(stop.count>LIBAI_STOP_MAX_COUNT || (stop.count && !stop.items)) return 0;
    for(size_t i=0;i<stop.count;++i) {
        const ide_chat_text item=stop.items[i];
        if(!item.data || !item.len || item.len>LIBAI_STOP_MAX_BYTES) return 0;
        for(size_t j=0;j<item.len;++j) {
            unsigned char c=(unsigned char)item.data[j];
            if((c<32 && c!='\t' && c!='\n' && c!='\r') || c==127) return 0;
        }
        /* The shared UTF-8 writer validates without allocating or writing. */
        writer w={NULL,0,IDE_JSON_MAX_BYTES};
        if(!quoted(&w,item)) return 0;
        for(size_t j=0;j<i;++j)
            if(item.len==stop.items[j].len && !memcmp(item.data,stop.items[j].data,item.len)) return 0;
    }
    return 1;
}
static int stop_field(writer *w,libai_stop_sequences stop,int *comma)
{
    if(!stop.count) return 1;
    if(!field_name(w,"stop",comma) || !literal(w,"[")) return 0;
    for(size_t i=0;i<stop.count;++i)
        if((i && !literal(w,",")) || !quoted(w,stop.items[i])) return 0;
    return literal(w,"]");
}
static int request_options(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,int ollama,size_t context_tokens,size_t output_tokens,
    libai_sampling_options sampling,libai_response_format format,libai_stop_sequences stop,
    char *out,size_t cap,size_t *len)
{
    if(!len) return -1;
    *len=0;
    if(context_tokens>INT_MAX || output_tokens>INT_MAX ||
        !libai_sampling_options_valid(sampling) || !libai_response_format_valid(format) ||
        !libai_stop_sequences_valid(stop)) return -1;
    size_t base;
    if(ide_chat_request(model,m,count,stream,out,cap,&base)) return -1;
    if(!context_tokens && !output_tokens && !sampling.enabled && !stop.count && format==LIBAI_RESPONSE_TEXT) {
        *len=base;
        return 0;
    }
    /* Replace the outer closing brace. Both rendering and measuring use
     * the same writer and the existing 1 MiB encoded request limit. */
    writer w={out,base-1,out?cap-1:IDE_JSON_MAX_BYTES};
    if(w.cap>IDE_JSON_MAX_BYTES) w.cap=IDE_JSON_MAX_BYTES;
    if(context_tokens || output_tokens || sampling.enabled || stop.count) {
        int comma=1;
        if(ollama) {
            if(!literal(&w,",\"options\":{")) return -1;
            comma=0;
            if(context_tokens && !integer_field(&w,"num_ctx",context_tokens,&comma)) return -1;
        }
        if(output_tokens && !integer_field(&w,ollama?"num_predict":"max_tokens",output_tokens,&comma))
            return -1;
        if(!sampling_fields(&w,sampling,&comma) || !stop_field(&w,stop,&comma) ||
            (ollama && !literal(&w,"}"))) return -1;
    }
    if(format==LIBAI_RESPONSE_JSON_OBJECT && !literal(&w,ollama?
        ",\"format\":\"json\"":",\"response_format\":{\"type\":\"json_object\"}")) return -1;
    if(!literal(&w,"}")) return -1;
    if(out) out[w.n]='\0';
    *len=w.n;
    return 0;
}
int libai_llama_request_stop(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,libai_llama_generation_options opts,
    libai_sampling_options sampling,libai_response_format format,libai_stop_sequences stop,
    char *out,size_t cap,size_t *len)
{
    return request_options(model,m,count,stream,0,0,opts.output_tokens,
        sampling,format,stop,out,cap,len);
}
int libai_llama_request_format(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,libai_llama_generation_options opts,
    libai_sampling_options sampling,libai_response_format format,char *out,size_t cap,size_t *len)
{
    return libai_llama_request_stop(model,m,count,stream,opts,sampling,format,
        (libai_stop_sequences){0},out,cap,len);
}
int libai_llama_request_sampling(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,libai_llama_generation_options opts,
    libai_sampling_options sampling,char *out,size_t cap,size_t *len)
{
    return libai_llama_request_format(model,m,count,stream,opts,sampling,
        LIBAI_RESPONSE_TEXT,out,cap,len);
}
int libai_llama_request_options(ide_chat_text model,const ide_chat_message *m,
    size_t count,int stream,libai_llama_generation_options opts,
    char *out,size_t cap,size_t *len)
{
    return libai_llama_request_sampling(model,m,count,stream,opts,
        (libai_sampling_options){0},out,cap,len);
}
int libai_ollama_request_stop(ide_ollama_text model,const ide_ollama_message *m,
    size_t count,int stream,libai_ollama_generation_options opts,
    libai_sampling_options sampling,libai_response_format format,libai_stop_sequences stop,
    char *out,size_t cap,size_t *len)
{
    return request_options(model,m,count,stream,1,opts.context_tokens,opts.output_tokens,
        sampling,format,stop,out,cap,len);
}
int libai_ollama_request_format(ide_ollama_text model,const ide_ollama_message *m,
    size_t count,int stream,libai_ollama_generation_options opts,
    libai_sampling_options sampling,libai_response_format format,char *out,size_t cap,size_t *len)
{
    return libai_ollama_request_stop(model,m,count,stream,opts,sampling,format,
        (libai_stop_sequences){0},out,cap,len);
}
int libai_ollama_request_sampling(ide_ollama_text model,const ide_ollama_message *m,
    size_t count,int stream,libai_ollama_generation_options opts,
    libai_sampling_options sampling,char *out,size_t cap,size_t *len)
{
    return libai_ollama_request_format(model,m,count,stream,opts,sampling,
        LIBAI_RESPONSE_TEXT,out,cap,len);
}

ide_provider_result libai_json_object_validate(ide_provider_text text)
{
    if(!text.data) return IDE_PROVIDER_INVALID;
    if(text.len>IDE_JSON_MAX_BYTES) return IDE_PROVIDER_LIMIT;
    if(!text.len) return IDE_PROVIDER_PROTOCOL;
    ide_json_token *tokens=malloc(LIBAI_JSON_OBJECT_MAX_TOKENS*sizeof *tokens);
    if(!tokens) return IDE_PROVIDER_MEMORY;
    size_t count;
    int invalid=ide_json_parse(text.data,text.len,tokens,LIBAI_JSON_OBJECT_MAX_TOKENS,&count) ||
        tokens[0].kind!=IDE_JSON_OBJECT || unique_keys(text.data,tokens,count);
    free(tokens);
    return invalid?IDE_PROVIDER_PROTOCOL:IDE_PROVIDER_OK;
}
