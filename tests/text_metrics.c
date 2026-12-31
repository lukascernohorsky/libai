/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

typedef struct {
    const char *text;
    size_t length,split;
    int failure;
} fixture;

static ide_provider_result run(void *Arg,const ide_provider_request *r,
    ide_provider_sink sink,void *arg)
{
    const fixture *f=Arg;
    assert(r->operation==IDE_PROVIDER_STREAM || r->operation==IDE_PROVIDER_CHAT);
    if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text,f->split},arg) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){0},arg) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text+f->split,f->length-f->split},arg))
        return IDE_PROVIDER_SINK;
    if (f->failure==1) return IDE_PROVIDER_OK;
    if (sink(IDE_PROVIDER_DONE,(ide_provider_text){0},arg)) return IDE_PROVIDER_SINK;
    return f->failure==2 ? IDE_PROVIDER_FAILED : IDE_PROVIDER_OK;
}

static void check(const char *text,size_t n,size_t breaks,size_t lines,unsigned lf)
{
    char buffer[128];
    libai_text_capture c;
    libai_text_meter meter={0};
    libai_text_capture_tee tee={&c,libai_text_meter_sink,&meter};
    const ide_provider_text unwritten={"unwritten",9};
    const libai_text_metrics unwritten_metrics={.bytes=SIZE_MAX,.line_breaks=SIZE_MAX,.lines=SIZE_MAX,.ends_with_lf=2};
    libai_text_metrics metrics=unwritten_metrics;
    ide_provider_text captured=unwritten;
    fixture f={text,n,0,0};
    ide_provider provider={.context=&f,.chat=run,.stream=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_STREAM,.model={"model",5},.messages=&message,.count=1};
    assert(n<sizeof(buffer) && !libai_text_capture_init(&c,buffer,sizeof(buffer)));
    for (size_t i=0;i<=n;++i) {
        f.split=i;
        assert(!libai_text_capture_reset(&c) && !libai_text_meter_reset(&meter));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_capture_tee_sink,&tee);
        assert(result==IDE_PROVIDER_OK);
        captured=unwritten;
        assert(!libai_text_capture_finish(&c,result,&captured) && captured.len==n);
        assert(captured.data==buffer && !memcmp(captured.data,text,n) && !captured.data[n]);
        metrics=unwritten_metrics;
        assert(!libai_text_meter_finish(&meter,result,&metrics));
        assert(metrics.bytes==n && metrics.line_breaks==breaks &&
            metrics.lines==lines && metrics.ends_with_lf==lf);
    }
    for (int fail=1;fail<=2;++fail) {
        f.failure=fail;
        assert(!libai_text_capture_reset(&c) && !libai_text_meter_reset(&meter));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_capture_tee_sink,&tee);
        captured=unwritten;
        assert(libai_text_capture_finish(&c,result,&captured)==-1 && !captured.data && !captured.len);
        metrics=unwritten_metrics;
        assert(libai_text_meter_finish(&meter,result,&metrics)==-1 && !metrics.bytes && !metrics.lines &&
            !metrics.line_breaks && !metrics.ends_with_lf);
    }
}

static int refuse_done(ide_provider_event event,ide_provider_text text,void *arg)
{
    if (event==IDE_PROVIDER_DONE) return -1;
    return libai_text_meter_sink(event,text,arg);
}
static int refuse_content(ide_provider_event event,ide_provider_text text,void *arg)
{
    if (event==IDE_PROVIDER_CONTENT) return -1;
    return libai_text_meter_sink(event,text,arg);
}
static void check_meter_states(void)
{
    unsigned possible[6][6][3]={0};
    for (unsigned len=0;len<=5;++len) for(unsigned mask=0;mask<(1u<<len);++mask) {
        unsigned breaks=0;
        for (unsigned j=0;j<len;++j) breaks+=(mask>>j)&1u;
        possible[len][breaks][len?((mask>>(len-1))&1u):0]=1;
    }
    for(unsigned b=0;b<=5;++b) for(unsigned l=0;l<=5;++l)
    for(unsigned end=0;end<=2;++end) for(unsigned done=0;done<=2;++done)
    for(unsigned rejected=0;rejected<=2;++rejected) {
        libai_text_meter original={b,l,end,done,rejected};
        libai_text_meter m=original; libai_text_metrics metric={0};
        int open=possible[b][l][end] && !done && !rejected;
        int complete=possible[b][l][end] && done==1 && !rejected;
        assert((libai_text_meter_finish(&m,IDE_PROVIDER_OK,&metric)==0)==complete);
        if (!complete) assert(!metric.bytes && !metric.line_breaks && !metric.lines && !metric.ends_with_lf);
        assert((libai_text_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&m)==0)==open);
        if (open) assert(!libai_text_meter_finish(&m,IDE_PROVIDER_OK,&metric));
        else assert(libai_text_meter_finish(&m,IDE_PROVIDER_OK,&metric)==-1);
        m=original;
        assert((libai_text_meter_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"x",1},&m)==0)==open);
        if (open) assert(m.bytes==b+1u && m.line_breaks==l && !m.ends_with_lf);
        else assert(m.bytes==b && m.line_breaks==l);
    }
}

int main(void)
{
    check_meter_states();
    const char multilingual[]="Příliš žluťoučký kůň 🌍\r\nHello\nlast";
    const char binary[]={'a','\0','b','\n'};
    check("",0,0,0,0);
    check("\n",1,1,1,1);
    check("one\r\ntwo\n",9,2,2,1);
    check("x\ry",3,0,1,0);
    check("\n\n",2,2,2,1);
    check(multilingual,sizeof(multilingual)-1,2,3,0);
    check(binary,sizeof(binary),1,1,1);
    char buffer[4];
    libai_text_capture c;
    libai_text_meter meter={0};
    libai_text_capture_tee tee={&c,refuse_done,&meter};
    const ide_provider_text unwritten={"unwritten",9};
    ide_provider_text view=unwritten;
    libai_text_metrics metrics={0};
    assert(!libai_text_capture_init(&c,buffer,sizeof(buffer)));
    assert(!libai_text_capture_tee_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"abc",3},&tee));
    assert(libai_text_capture_tee_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&tee)==-1);
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1 && !view.data && !view.len);
    assert(libai_text_meter_finish(&meter,IDE_PROVIDER_OK,&metrics)==-1);
    assert(!libai_text_capture_reset(&c) && !libai_text_meter_reset(&meter));
    tee.observer=libai_text_meter_sink;
    assert(libai_text_capture_tee_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"abcd",4},&tee)==-1);
    assert(!meter.bytes);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_SINK,&view)==-1 && !view.data && !view.len);
    assert(!libai_text_capture_reset(&c) && !libai_text_meter_reset(&meter));
    tee.observer=refuse_content;
    assert(libai_text_capture_tee_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"a",1},&tee)==-1);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_SINK,&view)==-1 && !view.data && !view.len);
    assert(!meter.bytes);
    /* Meter without a capture, independent of any buffer capacity. */
    assert(!libai_text_meter_reset(&meter));
    assert(!libai_text_meter_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"unbuffered\n",11},&meter));
    assert(!libai_text_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&meter));
    assert(!libai_text_meter_finish(&meter,IDE_PROVIDER_OK,&metrics));
    assert(metrics.bytes==11 && metrics.lines==1 && metrics.ends_with_lf);
    assert(libai_text_meter_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&meter)==-1);
    assert(libai_text_meter_finish(&meter,IDE_PROVIDER_OK,&metrics)==-1);
    return 0;
}
