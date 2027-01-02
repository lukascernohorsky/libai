/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

static int content(libai_utf8_meter *meter,const char *s,size_t n)
{
    return libai_utf8_meter_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){s,n},meter);
}
static int done(libai_utf8_meter *meter)
{
    return libai_utf8_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},meter);
}
static void no_result(libai_utf8_meter *meter,ide_provider_result result)
{
    libai_utf8_metrics m={{1,1,1,1},1};
    assert(libai_utf8_meter_finish(meter,result,&m)==-1);
    assert(!m.text.bytes && !m.text.line_breaks && !m.text.lines &&
        !m.text.ends_with_lf && !m.scalars);
}
static libai_utf8_metrics count(const char *s,size_t n,size_t split)
{
    libai_utf8_meter meter={0};
    libai_utf8_metrics m;
    assert(!content(&meter,s,split));
    assert(!content(&meter,s+split,n-split));
    assert(!done(&meter));
    assert(!libai_utf8_meter_finish(&meter,IDE_PROVIDER_OK,&m));
    assert(libai_utf8_metrics_valid(&m) && m.text.bytes==n);
    libai_utf8_metrics whole;
    assert(!libai_utf8_measure((ide_provider_text){s,n},&whole));
    assert(whole.scalars==m.scalars && whole.text.bytes==m.text.bytes &&
        whole.text.lines==m.text.lines && whole.text.line_breaks==m.text.line_breaks &&
        whole.text.ends_with_lf==m.text.ends_with_lf);
    return m;
}
/* Independent encoding from scalar values; exercise every Unicode scalar,
 * including noncharacters (valid Unicode scalars), at every byte split. */
static size_t encode(unsigned cp,char out[4])
{
    if (cp<=0x7fu) {out[0]=(char)cp; return 1;}
    if (cp<=0x7ffu) {
        out[0]=(char)(0xc0u|(cp>>6));
        out[1]=(char)(0x80u|(cp&63u)); return 2;
    }
    if (cp<=0xffffu) {
        out[0]=(char)(0xe0u|(cp>>12));
        out[1]=(char)(0x80u|((cp>>6)&63u));
        out[2]=(char)(0x80u|(cp&63u)); return 3;
    }
    out[0]=(char)(0xf0u|(cp>>18));
    out[1]=(char)(0x80u|((cp>>12)&63u));
    out[2]=(char)(0x80u|((cp>>6)&63u));
    out[3]=(char)(0x80u|(cp&63u)); return 4;
}
static void all_scalars(void)
{
    for (unsigned cp=0;cp<=0x10ffffu;++cp) {
        if (cp>=0xd800u && cp<=0xdfffu) continue;
        char buf[4];
        size_t n=encode(cp,buf);
        for (size_t split=0;split<=n;++split) {
            libai_utf8_metrics m=count(buf,n,split);
            assert(m.scalars==1 && m.text.lines==1 &&
                m.text.line_breaks==(cp==10u) && m.text.ends_with_lf==(cp==10u));
        }
    }
    /* Every possible two-byte string: either two ASCII scalars or one
     * canonical two-byte UTF-8 scalar, never a partial sequence. */
    for (unsigned a=0;a<256u;++a) for (unsigned b=0;b<256u;++b) {
        char buf[2]={(char)a,(char)b};
        const int valid=(a<=0x7fu && b<=0x7fu) ||
            (a>=0xc2u && a<=0xdfu && b>=0x80u && b<=0xbfu);
        libai_utf8_meter meter={0};
        libai_utf8_metrics m;
        int failed=content(&meter,buf,1) || content(&meter,buf+1,1) || done(&meter);
        assert((!failed)==valid);
        if (!valid) no_result(&meter,IDE_PROVIDER_OK);
        else {
            assert(!libai_utf8_meter_finish(&meter,IDE_PROVIDER_OK,&m));
            assert(m.scalars==(a<=0x7fu?2u:1u));
        }
    }
}
static void malformed(void)
{
    static const struct {unsigned char data[5]; size_t len;} cases[]={
        {{0x80},1},{{0xbf},1},{{0xc0,0x80},2},{{0xc1,0xbf},2},
        {{0xc2},1},{{0xc2,0x7f},2},{{0xe0,0x9f,0xbf},3},
        {{0xed,0xa0,0x80},3},{{0xed,0xbf,0xbf},3},
        {{0xe1,0x80},2},{{0xe1,0x80,'x'},3},{{0xf0,0x8f,0xbf,0xbf},4},
        {{0xf4,0x90,0x80,0x80},4},{{0xf5,0x80,0x80,0x80},4},
        {{0xf4,0x8f,0xbf},3},{{0xff},1},{{'a',0x80},2},
        {{0xf8,0x88,0x80,0x80,0x80},5}
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        for (size_t split=0;split<=cases[i].len;++split) {
            libai_utf8_meter meter={0};
            const char *s=(const char *)cases[i].data;
            int first=content(&meter,s,split);
            libai_utf8_meter previous=meter;
            int second=first?first:content(&meter,s+split,cases[i].len-split);
            if (!second) assert(done(&meter)==-1);
            else if (!first) {
                /* A rejected fragment does not publish even its prefix. */
                assert(meter.text.bytes==previous.text.bytes &&
                    meter.scalars==previous.scalars && meter.pending==previous.pending);
            }
            no_result(&meter,IDE_PROVIDER_OK);
            assert(!libai_utf8_meter_reset(&meter));
            assert(!content(&meter,"x",1) && !done(&meter));
        }
    }
    libai_utf8_meter meter={0};
    assert(!content(&meter,"ab",2));
    no_result(&meter,IDE_PROVIDER_OK); /* no DONE */
    assert(!done(&meter));
    no_result(&meter,IDE_PROVIDER_FAILED);
    assert(done(&meter)==-1);
    no_result(&meter,IDE_PROVIDER_OK);
    assert(!libai_utf8_meter_reset(&meter));
    assert(libai_utf8_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){"x",1},&meter)==-1);
    assert(!libai_utf8_meter_reset(&meter));
    assert(libai_utf8_meter_sink(IDE_PROVIDER_MODEL,(ide_provider_text){0},&meter)==-1);
    assert(!libai_utf8_meter_reset(&meter));
    assert(content(&meter,NULL,1)==-1);
    assert(!libai_utf8_meter_reset(&meter));
    /* Valid aggregate near size_t boundary, then reject addition. */
    meter.text.bytes=meter.scalars=SIZE_MAX;
    assert(libai_utf8_meter_valid(&meter));
    assert(content(&meter,"x",1)==-1 && meter.text.bytes==SIZE_MAX &&
        meter.scalars==SIZE_MAX);
    assert(!libai_utf8_meter_reset(&meter));
    meter.pending=2;
    assert(content(&meter,"x",1)==-1);
}
typedef struct {const char *bytes;size_t n,split;} fixture;
static ide_provider_result run(void *arg,const ide_provider_request *r,
    ide_provider_sink sink,void *context)
{
    fixture *f=arg;
    assert(r->operation==IDE_PROVIDER_STREAM);
    if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->bytes,f->split},context) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->bytes+f->split,f->n-f->split},context) ||
        sink(IDE_PROVIDER_DONE,(ide_provider_text){0},context)) return IDE_PROVIDER_SINK;
    return IDE_PROVIDER_OK;
}
static void output_and_summary(void)
{
    const char sample[]={'A',0,(char)0xc5,(char)0xbd,(char)0xe2,(char)0x82,(char)0xac,
        (char)0xf0,(char)0x9f,(char)0x98,(char)0x80,'e',(char)0xcc,(char)0x81,'\r','\n'};
    char buffer[sizeof(sample)+1];
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_STREAM,.model={"model",5},
        .messages=&message,.count=1};
    fixture f={sample,sizeof(sample),0};
    ide_provider provider={.context=&f,.stream=run};
    libai_utf8_summary all={0},a={0},b={0};
    libai_utf8_meter meter={0};
    const libai_text_output_result unwritten={.has_text=1,.text={"unwritten",9},
        .metrics={.bytes=SIZE_MAX,.line_breaks=SIZE_MAX,.lines=SIZE_MAX,.ends_with_lf=2}};
    for (size_t split=0;split<=sizeof(sample);++split) {
        f.split=split;
        libai_text_output output;
        libai_text_output_result captured=unwritten;
        libai_utf8_metrics m={0};
        assert(!libai_utf8_meter_reset(&meter));
        assert(!libai_text_output_init(&output,buffer,sizeof(buffer),libai_utf8_meter_sink,&meter));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_output_sink,&output);
        assert(result==IDE_PROVIDER_OK);
        assert(!libai_text_output_finish(&output,result,&captured));
        assert(!libai_utf8_meter_finish(&meter,result,&m));
        assert(captured.text.data==buffer && captured.text.len==sizeof(sample) &&
            !memcmp(captured.text.data,sample,sizeof(sample)));
        assert(m.text.bytes==captured.metrics.bytes && m.text.line_breaks==1 &&
            m.text.lines==1 && m.text.ends_with_lf && m.scalars==9);
        assert(!libai_utf8_summary_add(&all,0,&m));
        assert(!libai_utf8_summary_add(split<5?&a:&b,0,&m));
    }
    const char broken[]={'a',(char)0xf0,(char)0x80};
    f=(fixture){broken,sizeof(broken),2};
    libai_text_output bad_output;
    libai_text_output_result bad_captured=unwritten;
    assert(!libai_utf8_meter_reset(&meter));
    assert(!libai_text_output_init(&bad_output,buffer,sizeof(buffer),libai_utf8_meter_sink,&meter));
    ide_provider_result bad_result=ide_provider_execute(&provider,&request,libai_text_output_sink,&bad_output);
    assert(bad_result==IDE_PROVIDER_SINK);
    assert(libai_text_output_finish(&bad_output,bad_result,&bad_captured)==-1);
    assert(!buffer[0] && !bad_captured.text.data && !bad_captured.metrics.bytes);
    no_result(&meter,bad_result);
    const libai_utf8_metrics empty=count("",0,0),nonempty=count("x",1,0);
    assert(!libai_utf8_summary_add(&all,0,&empty) && !libai_utf8_summary_add(&a,0,&empty));
    assert(!libai_utf8_summary_add(&all,0,&nonempty) && !libai_utf8_summary_add(&b,0,&nonempty));
    libai_utf8_summary saved=b;
    assert(!libai_utf8_summary_merge(&a,&b));
    assert(a.scalars==all.scalars && a.text.bytes==all.text.bytes &&
        a.text.lines==all.text.lines && a.text.completions==all.text.completions);
    assert(b.scalars==saved.scalars && b.text.completions==saved.text.completions);
    assert(libai_utf8_summary_merge(&a,&a)==-1);
    assert(libai_utf8_summary_add(&a,-1,&empty)==-1);
    assert(a.scalars==all.scalars && a.text.completions==all.text.completions);
    libai_utf8_metrics invalid={{5,0,1,0},1};
    assert(libai_utf8_summary_add(&a,0,&invalid)==-1);
    a=(libai_utf8_summary){{1,0,0,SIZE_MAX,0,1},SIZE_MAX};
    assert(libai_utf8_summary_valid(&a));
    assert(libai_utf8_summary_add(&a,0,&nonempty)==-1 &&
        a.text.completions==1 && a.scalars==SIZE_MAX);
    a=(libai_utf8_summary){{2,0,0,6,0,2},1};
    assert(!libai_utf8_summary_valid(&a));
}
/* Presentation uses explicit scalar byte lengths as an independent
 * reference; the original buffer is not NUL-terminated and contains a
 * BOM, embedded NUL, a combining accent, emoji, CRLF and final LF. */
static void page_views(void)
{
    const char sample[]={(char)0xef,(char)0xbb,(char)0xbf,'A',0,(char)0xc4,(char)0x8d,
        (char)0xe2,(char)0x82,(char)0xac,(char)0xf0,(char)0x9f,(char)0x98,(char)0x80,
        'e',(char)0xcc,(char)0x81,'\r','\n','B','\n'};
    const size_t widths[]={3,1,1,2,3,4,1,2,1,1,1,1};
    const size_t count=sizeof widths/sizeof widths[0];
    libai_utf8_page_iterator it={0};
    libai_utf8_page page={0};
    size_t required=99,controls=0;
    assert(libai_utf8_page_next(&it,4,&page,&required)==LIBAI_UTF8_PAGE_INVALID && !required);
    assert(!libai_utf8_page_begin((ide_provider_text){0},&it));
    assert(libai_utf8_page_next(&it,0,&page,&required)==LIBAI_UTF8_PAGE_END && !required);
    assert(!it.total.text.bytes && !it.total.scalars);
    for (size_t budget=0;budget<=sizeof sample+3;++budget) {
        assert(!libai_utf8_page_begin((ide_provider_text){sample,sizeof sample},&it));
        assert(it.total.text.bytes==sizeof sample && it.total.scalars==count &&
            it.total.text.lines==2 && it.total.text.line_breaks==2 && it.total.text.ends_with_lf);
        size_t row=0,offset=0,total_breaks=0;
        while (row<count) {
            size_t cap=budget==sizeof sample+3?SIZE_MAX:budget;
            if (cap<widths[row]) {
                unsigned char before[sizeof it],displayed[sizeof page];
                memcpy(before,&it,sizeof it); memcpy(displayed,&page,sizeof page);
                assert(libai_utf8_page_next(&it,cap,&page,&required)==LIBAI_UTF8_PAGE_SHORT &&
                    required==widths[row] && !memcmp(before,&it,sizeof it) &&
                    !memcmp(displayed,&page,sizeof page));
                /* Retry exactly what was requested, without advancing on
                 * the short budget or splitting a scalar. */
                cap=required;
                ++controls;
            }
            size_t bytes=0,next=row;
            while (next<count && widths[next]<=cap-bytes) bytes+=widths[next++];
            assert(next>row);
            libai_utf8_metrics measured={0};
            assert(libai_utf8_page_next(&it,cap,&page,&required)==LIBAI_UTF8_PAGE_OK && !required);
            assert(page.text.data==sample+offset && page.text.len==bytes &&
                page.byte_offset==offset && page.scalar_offset==row && page.last==(next==count) &&
                it.byte_offset==offset+bytes && it.scalar_offset==next);
            assert(!libai_utf8_measure(page.text,&measured));
            assert(page.metrics.text.bytes==bytes && page.metrics.scalars==next-row &&
                page.metrics.scalars==measured.scalars && page.metrics.text.lines==measured.text.lines &&
                page.metrics.text.line_breaks==measured.text.line_breaks &&
                page.metrics.text.ends_with_lf==measured.text.ends_with_lf);
            total_breaks+=page.metrics.text.line_breaks;
            offset+=bytes; row=next;
            ++controls;
        }
        assert(offset==sizeof sample && row==count && total_breaks==it.total.text.line_breaks);
        unsigned char before[sizeof it],displayed[sizeof page];
        memcpy(before,&it,sizeof it); memcpy(displayed,&page,sizeof page);
        assert(libai_utf8_page_next(&it,0,&page,&required)==LIBAI_UTF8_PAGE_END && !required &&
            !memcmp(before,&it,sizeof it) && !memcmp(displayed,&page,sizeof page));
        assert(libai_utf8_page_next(&it,SIZE_MAX,&page,NULL)==LIBAI_UTF8_PAGE_END &&
            !memcmp(before,&it,sizeof it) && !memcmp(displayed,&page,sizeof page));
        assert(libai_utf8_page_next(&it,3,NULL,&required)==LIBAI_UTF8_PAGE_INVALID &&
            !required && !memcmp(before,&it,sizeof it));
        /* An ordinary incomplete text at a fragment boundary is refused
         * at begin, never advertised as a completed response. */
        assert(libai_utf8_page_begin((ide_provider_text){sample,1},&it)==-1 && !memcmp(before,&it,sizeof it));
        assert(libai_utf8_page_begin((ide_provider_text){NULL,1},&it)==-1 && !memcmp(before,&it,sizeof it));
    }
    assert(controls>80);
}

/* The intended use is a long read-only response. Use a genuine 1 MiB
 * fixture; each returned page is checked independently, and aggregate
 * bytes/scalars/LF agree with the single full-source measurement. */
static void large_page_views(void)
{
    static char source[1048576];
    const char unit[]={'A',(char)0xc4,(char)0x8d,(char)0xf0,(char)0x9f,(char)0x98,(char)0x80,'\n'};
    for (size_t i=0;i<sizeof source;i+=sizeof unit) memcpy(source+i,unit,sizeof unit);
    for (size_t budget=4095;budget<=4096;++budget) {
        libai_utf8_page_iterator it={0};
        libai_utf8_page page={0};
        size_t bytes=0,scalars=0,breaks=0,pages=0;
        assert(!libai_utf8_page_begin((ide_provider_text){source,sizeof source},&it));
        assert(it.total.scalars==524288 && it.total.text.line_breaks==131072);
        while (libai_utf8_page_next(&it,budget,&page,NULL)==LIBAI_UTF8_PAGE_OK) {
            libai_utf8_metrics measured={0};
            assert(page.byte_offset==bytes && page.scalar_offset==scalars &&
                page.text.data==source+bytes && page.text.len<=budget && page.text.len &&
                !libai_utf8_measure(page.text,&measured) &&
                page.metrics.scalars==measured.scalars &&
                page.metrics.text.line_breaks==measured.text.line_breaks);
            bytes+=page.text.len; scalars+=page.metrics.scalars; breaks+=page.metrics.text.line_breaks;
            assert(page.last==(bytes==sizeof source));
            if (bytes<sizeof source) {
                /* In this independent repeated layout the next scalar
                 * width is known from the original unit offset. */
                const size_t pos=bytes%sizeof unit;
                const size_t width=pos==0 || pos==7?1u:pos==1?2u:pos==3?4u:0u;
                assert(width && width>budget-page.text.len);
            }
            ++pages;
        }
        assert(bytes==sizeof source && scalars==it.total.scalars && breaks==it.total.text.line_breaks &&
            page.last && pages==(budget==4096?256u:257u));
        assert(libai_utf8_page_next(&it,budget,&page,NULL)==LIBAI_UTF8_PAGE_END);
    }
}

int main(void)
{
    libai_utf8_metrics empty;
    assert(!libai_utf8_measure((ide_provider_text){0},&empty));
    assert(!empty.text.bytes && !empty.scalars && !empty.text.lines);
    all_scalars();
    malformed();
    output_and_summary();
    page_views();
    large_page_views();
    return 0;
}
