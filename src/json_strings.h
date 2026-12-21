/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_JSON_STRINGS_H
#define IDE_JSON_STRINGS_H
#include "json.h"
/* Iterate decoded bytes of a previously validated string. */
typedef struct {
    const unsigned char *p;
    size_t i, end;
    unsigned char pending[4];
    unsigned pos, len;
} reader;
static inline reader read_token(const char *p, ide_json_token t)
{
    reader r = {0};
    r.p = (const unsigned char *)p;
    r.i = t.start + 1;
    r.end = t.end - 1;
    return r;
}
static inline unsigned hex(reader *r)
{
    unsigned v = 0;
    for (unsigned j = 0; j < 4; ++j) {
        unsigned c = r->p[r->i++];
        v = v * 16 + (c <= '9' ? c-'0' :
            c <= 'F' ? c-'A'+10 : c-'a'+10);
    }
    return v;
}
static inline int byte(reader *r)
{
    if (r->pos < r->len) return r->pending[r->pos++];
    if (r->i == r->end) return -1;
    unsigned c = r->p[r->i++];
    if (c != '\\') return (int)c;
    c = r->p[r->i++];
    switch (c) {
    case 'b': return 8;
    case 'f': return 12;
    case 'n': return 10;
    case 'r': return 13;
    case 't': return 9;
    case 'u':
        c = hex(r);
        if (c >= 0xd800 && c <= 0xdbff) {
            r->i += 2;
            c = 0x10000 + ((c-0xd800)<<10) + hex(r)-0xdc00;
        }
        if (c < 128) return (int)c;
        r->len = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        for (unsigned j = r->len-1; j > 0; --j) {
            r->pending[j] = (unsigned char)(0x80 | (c & 63));
            c >>= 6;
        }
        r->pending[0] = (unsigned char)((r->len == 2 ? 0xc0 :
            r->len == 3 ? 0xe0 : 0xf0) | c);
        r->pos = 1;
        return r->pending[0];
    default: return (int)c;
    }
}
static inline int equal(reader a, reader b)
{
    int x, y;
    do { x = byte(&a); y = byte(&b); } while (x == y && x >= 0);
    return x == y;
}
static inline int key(const char *p, ide_json_token t, const char *name)
{
    reader r = read_token(p,t);
    while (*name) if (byte(&r) != (unsigned char)*name++) return 0;
    return byte(&r) == -1;
}
static inline int decode(const char *p, ide_json_token t, char *out,
    size_t cap, size_t *len)
{
    if (t.kind != IDE_JSON_STRING || !out || !cap) return -1;
    reader r = read_token(p,t);
    size_t n = 0;
    int c;
    while ((c = byte(&r)) >= 0) {
        if (n == cap-1) return -1;
        out[n++] = (char)c;
    }
    out[n] = 0;
    *len = n;
    return 0;
}
static inline int unique_keys(const char *p,const ide_json_token *t,size_t count)
{
    for(size_t i=0;i<count;++i) {
        if(t[i].kind!=IDE_JSON_OBJECT) continue;
        for(size_t a=i+1;a<t[i].next;a=t[a+1].next)
            for(size_t b=t[a+1].next;b<t[i].next;b=t[b+1].next)
                if(equal(read_token(p,t[a]),read_token(p,t[b]))) return -1;
    }
    return 0;
}
#endif
