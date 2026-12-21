/* SPDX-License-Identifier: Apache-2.0 */
#include "json.h"
#include <string.h>
typedef struct {
    const unsigned char *p;
    size_t n, i, used, cap;
    ide_json_token *t;
} parser;
static int peek(parser *s) { return s->i < s->n ? s->p[s->i] : -1; }
static int take(parser *s, int c)
{
    if (peek(s) != c) return 0;
    ++s->i; return 1;
}
static void ws(parser *s)
{
    while (peek(s)==' ' || peek(s)=='\t' || peek(s)=='\r' || peek(s)=='\n') ++s->i;
}
static int hex4(parser *s, unsigned *v)
{
    *v=0;
    for (unsigned j=0;j<4;++j) {
        int c=peek(s), d;
        if(c>='0' && c<='9') d=c-'0';
        else if(c>='a' && c<='f') d=c-'a'+10;
        else if(c>='A' && c<='F') d=c-'A'+10;
        else return 0;
        ++s->i; *v=*v*16u+(unsigned)d;
    }
    return 1;
}
static int utf8(parser *s, unsigned c)
{
    unsigned n, v, min;
    if(c>=0xc2 && c<=0xdf) {n=1;v=c&31u;min=0x80;}
    else if(c>=0xe0 && c<=0xef) {n=2;v=c&15u;min=0x800;}
    else if(c>=0xf0 && c<=0xf4) {n=3;v=c&7u;min=0x10000;}
    else return 0;
    while(n--) {
        int b=peek(s);
        if(b<0x80 || b>0xbf) return 0;
        ++s->i; v=(v<<6)|((unsigned)b&63u);
    }
    return v>=min && v<=0x10ffff && !(v>=0xd800 && v<=0xdfff);
}
static int string(parser *s)
{
    if(!take(s,'"')) return 0;
    while(s->i<s->n) {
        unsigned c=s->p[s->i++];
        if(c=='"') return 1;
        if(c<32) return 0;
        if(c=='\\') {
            int e=peek(s);
            if(e<0 || e==0) return 0;
            ++s->i;
            if(e=='u') {
                unsigned v,w;
                if(!hex4(s,&v)) return 0;
                if(v>=0xd800 && v<=0xdbff) {
                    if(!take(s,'\\') || !take(s,'u') || !hex4(s,&w) ||
                       w<0xdc00 || w>0xdfff) return 0;
                } else if(v>=0xdc00 && v<=0xdfff) return 0;
            } else if(!strchr("\"\\/bfnrt",e)) return 0;
        } else if(c>=128 && !utf8(s,c)) return 0;
    }
    return 0;
}
static int digit(int c) { return c>='0' && c<='9'; }
static int number(parser *s)
{
    take(s,'-');
    if(!take(s,'0')) {
        if(!digit(peek(s))) return 0;
        do {++s->i;} while(digit(peek(s)));
    }
    if(take(s,'.')) {
        if(!digit(peek(s))) return 0;
        do {++s->i;} while(digit(peek(s)));
    }
    if(take(s,'e') || take(s,'E')) {
        if(!take(s,'+')) take(s,'-');
        if(!digit(peek(s))) return 0;
        do {++s->i;} while(digit(peek(s)));
    }
    return 1;
}
static int literal(parser *s,const char *p)
{
    while(*p) if(!take(s,*p++)) return 0;
    return 1;
}
static int value(parser *s,unsigned depth)
{
    ws(s);
    if(depth>IDE_JSON_MAX_DEPTH || s->used==s->cap) return 0;
    size_t k=s->used++, start=s->i;
    int c=peek(s);
    ide_json_kind kind;
    if(c=='{' || c=='[') {
        int object=c=='{', close=object?'}':']';
        kind=object?IDE_JSON_OBJECT:IDE_JSON_ARRAY;
        ++s->i; ws(s);
        if(!take(s,close)) {
            for(;;) {
                if(object) {
                    if(peek(s)!='"' || !value(s,depth+1)) return 0;
                    ws(s); if(!take(s,':')) return 0;
                }
                if(!value(s,depth+1)) return 0;
                ws(s);
                if(take(s,close)) break;
                if(!take(s,',')) return 0;
                ws(s);
            }
        }
    } else if(c=='"') {kind=IDE_JSON_STRING;if(!string(s)) return 0;}
    else if(c=='t') {kind=IDE_JSON_TRUE;if(!literal(s,"true")) return 0;}
    else if(c=='f') {kind=IDE_JSON_FALSE;if(!literal(s,"false")) return 0;}
    else if(c=='n') {kind=IDE_JSON_NULL;if(!literal(s,"null")) return 0;}
    else {kind=IDE_JSON_NUMBER;if(!number(s)) return 0;}
    s->t[k]=(ide_json_token){kind,start,s->i,s->used};
    return 1;
}
int ide_json_parse(const char *p,size_t n,ide_json_token *t,size_t cap,size_t *count)
{
    if(!count) return -1;
    *count=0;
    if(!p || !t || n>IDE_JSON_MAX_BYTES) return -1;
    parser s={(const unsigned char *)p,n,0,0,cap,t};
    if(!value(&s,1)) return -1;
    ws(&s);
    if(s.i!=n) return -1;
    *count=s.used; return 0;
}
