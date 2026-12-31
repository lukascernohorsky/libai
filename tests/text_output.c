/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

typedef struct {
    const char *text;
    size_t length,split;
    int mode;
} fixture;
static ide_provider_result run(void *Arg,const ide_provider_request *r,
    ide_provider_sink sink,void *arg)
{
    const fixture *f=Arg;
    assert(r->operation==IDE_PROVIDER_STREAM || r->operation==IDE_PROVIDER_CHAT);
    if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text,f->split},arg) ||
        sink(IDE_PROVIDER_CONTENT,(ide_provider_text){f->text+f->split,f->length-f->split},arg))
        return IDE_PROVIDER_SINK;
    if (f->mode==1) return IDE_PROVIDER_OK;
    if (sink(IDE_PROVIDER_DONE,(ide_provider_text){0},arg)) return IDE_PROVIDER_SINK;
    return f->mode==2? IDE_PROVIDER_FAILED:IDE_PROVIDER_OK;
}
typedef struct {
    char text[64];
    size_t bytes,fragments,done;
    int reject;
} display_fixture;
static int display(ide_provider_event event,ide_provider_text text,void *arg)
{
    display_fixture *d=arg;
    if (event==IDE_PROVIDER_DONE) {
        ++d->done;
        return d->reject==2?-1:0;
    }
    assert(event==IDE_PROVIDER_CONTENT);
    ++d->fragments;
    if (d->reject==1) return -1;
    assert(text.len<=sizeof(d->text)-d->bytes);
    if (text.len) memcpy(d->text+d->bytes,text.data,text.len);
    d->bytes+=text.len;
    return 0;
}

static void rejected(libai_text_output_result observed)
{
    assert(!observed.has_text && !observed.text.data && !observed.text.len);
    assert(!observed.metrics.bytes && !observed.metrics.lines &&
        !observed.metrics.line_breaks && !observed.metrics.ends_with_lf);
}

int main(void)
{
    const char text[]="Žluťoučký 🌍\r\nLast";
    size_t n=sizeof(text)-1;
    char buffer[sizeof(text)];
    fixture f={text,n,0,0};
    ide_provider provider={.context=&f,.chat=run,.stream=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_STREAM,.model={"model",5},.messages=&message,.count=1};
    libai_text_output output;
    const libai_text_output_result unwritten={.has_text=1,.text={"unwritten",9},
        .metrics={.bytes=SIZE_MAX,.line_breaks=SIZE_MAX,.lines=SIZE_MAX,.ends_with_lf=2}};
    libai_text_output_result observed=unwritten;
    display_fixture d={0};
    for (unsigned options=0;options<4;++options) {
        unsigned capture=options&1u, live=options&2u;
        assert(!libai_text_output_init(&output,capture?buffer:NULL,capture?sizeof(buffer):0,
            live?display:NULL,&d));
        for (size_t split=0;split<=n;++split) {
            f.split=split;
            d=(display_fixture){0};
            assert(!libai_text_output_reset(&output));
            ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_output_sink,&output);
            observed=unwritten;
            assert(result==IDE_PROVIDER_OK && !libai_text_output_finish(&output,result,&observed));
            assert(observed.metrics.bytes==n && observed.metrics.line_breaks==1 && observed.metrics.lines==2);
            assert(observed.has_text==capture);
            if (capture) assert(observed.text.data==buffer && observed.text.len==n && !memcmp(buffer,text,n+1));
            else assert(!observed.text.data && !observed.text.len);
            if (live) assert(d.bytes==n && d.fragments==2 && d.done==1 && !memcmp(d.text,text,n));
            else assert(!d.bytes && !d.fragments && !d.done);
        }
    }

    /* Both collectors publish nothing after either provider or observer failure. */
    assert(!libai_text_output_init(&output,buffer,sizeof(buffer),display,&d));
    for (int fail=1;fail<=4;++fail) {
        f.mode=fail<=2?fail:0;
        d=(display_fixture){.reject=fail>=3?fail-2:0};
        assert(!libai_text_output_reset(&output));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_output_sink,&output);
        observed=unwritten;
        assert(libai_text_output_finish(&output,result,&observed)==-1 && !buffer[0]);
        rejected(observed);
        if (fail==3) assert(d.fragments==1 && !d.done);
        if (fail==4) assert(d.fragments==2 && d.done==1);
    }
    /* The observer can also refuse a metrics-only operation. */
    d=(display_fixture){.reject=1};
    assert(!libai_text_output_init(&output,NULL,0,display,&d));
    f.mode=0;
    assert(ide_provider_execute(&provider,&request,libai_text_output_sink,&output)==IDE_PROVIDER_SINK);
    observed=unwritten;
    assert(libai_text_output_finish(&output,IDE_PROVIDER_SINK,&observed)==-1);
    rejected(observed);
    f.mode=0; f.split=n;
    d=(display_fixture){0};
    assert(!libai_text_output_init(&output,buffer,n,display,&d));
    assert(ide_provider_execute(&provider,&request,libai_text_output_sink,&output)==IDE_PROVIDER_SINK);
    assert(!d.fragments && !d.done);
    observed=unwritten;
    assert(libai_text_output_finish(&output,IDE_PROVIDER_SINK,&observed)==-1 && !buffer[0]);
    rejected(observed);

    /* A complete empty response distinguishes retained text and metrics-only. */
    request.operation=IDE_PROVIDER_CHAT;
    f=(fixture){"",0,0,0};
    for (unsigned capture=0;capture<2;++capture) {
        assert(!libai_text_output_init(&output,capture?buffer:NULL,capture?sizeof(buffer):0,NULL,NULL));
        observed=unwritten;
        assert(!libai_text_output_finish(&output,
            ide_provider_execute(&provider,&request,libai_text_output_sink,&output),&observed));
        assert(!observed.metrics.bytes && !observed.metrics.lines && observed.has_text==capture);
        assert((observed.text.data!=NULL)==capture && !observed.text.len);
    }
    assert(libai_text_output_init(&output,buffer,0,NULL,NULL)==-1);
    assert(libai_text_output_reset(&output)==-1);
    assert(libai_text_output_init(&output,NULL,1,NULL,NULL)==-1);
    observed=unwritten;
    assert(libai_text_output_finish(&output,IDE_PROVIDER_OK,&observed)==-1);
    rejected(observed);
    return 0;
}
