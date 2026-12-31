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
int main(void)
{
    libai_utf8_metrics empty;
    assert(!libai_utf8_measure((ide_provider_text){0},&empty));
    assert(!empty.text.bytes && !empty.scalars && !empty.text.lines);
    all_scalars();
    malformed();
    output_and_summary();
    return 0;
}
