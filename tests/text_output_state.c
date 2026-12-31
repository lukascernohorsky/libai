/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

static int observe(ide_provider_event event,ide_provider_text text,void *arg)
{
    size_t *calls=arg;
    (void)event;
    (void)text;
    ++*calls;
    return 0;
}

static void empty_result(libai_text_output_result r)
{
    assert(!r.has_text && !r.text.data && !r.text.len &&
        !r.metrics.bytes && !r.metrics.line_breaks && !r.metrics.lines &&
        !r.metrics.ends_with_lf);
}

static void capture_cases(void)
{
    char buffer[5];
    libai_text_capture c;
    const ide_provider_text unwritten={"unwritten",9};
    ide_provider_text view=unwritten;
    assert(!libai_text_capture_init(&c,buffer,sizeof(buffer)));
    c.done=2;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1);
    assert(!view.data && !view.len && !buffer[0]);
    assert(!libai_text_capture_reset(&c));
    assert(!libai_text_capture_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"ab",2},&c));
    assert(!libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&c));
    buffer[2]='x';
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1);
    assert(!view.data && !view.len && !buffer[0] && c.rejected);
    assert(!libai_text_capture_reset(&c));
    assert(!libai_text_capture_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"ab",2},&c));
    buffer[2]='x';
    assert(libai_text_capture_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"c",1},&c)==-1);
    assert(c.length==2 && c.rejected);
    assert(!libai_text_capture_reset(&c));
    /* Explicit lengths still allow embedded NUL. */
    assert(!libai_text_capture_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"a\0b",3},&c));
    assert(!libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&c));
    view=unwritten;
    assert(!libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view));
    assert(view.data==buffer && view.len==3 && !memcmp(view.data,"a\0b",4));
}

static void output_cases(void)
{
    char buffer[8];
    libai_text_output o;
    libai_text_output_result r={.has_text=1,.text={"unwritten",9},.metrics={.bytes=9,.lines=1}};
    size_t calls;
    for (unsigned kind=0;kind<6;++kind) {
        calls=0;
        assert(!libai_text_output_init(&o,buffer,sizeof(buffer),observe,&calls));
        assert(!libai_text_output_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"a",1},&o));
        assert(calls==1);
        switch (kind) {
        case 0: o.capture.length=0; buffer[0]='\0'; break;
        case 1: o.capture.done=1; break;
        case 2: o.meter.done=1; break;
        case 3: o.capture.rejected=1; break;
        case 4: o.meter.rejected=1; break;
        case 5: buffer[1]='x'; break;
        }
        assert(libai_text_output_sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"b",1},&o)==-1);
        assert(calls==1 && o.meter.rejected && o.capture.rejected);
        assert(libai_text_output_finish(&o,IDE_PROVIDER_OK,&r)==-1);
        empty_result(r);
        assert(!buffer[0]);
        assert(!libai_text_output_reset(&o));
        assert(!libai_text_output_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&o));
        assert(!libai_text_output_finish(&o,IDE_PROVIDER_OK,&r));
        assert(r.has_text && r.text.data==buffer && !r.text.len);
    }
    calls=0;
    assert(!libai_text_output_init(&o,NULL,0,observe,&calls));
    o.initialized=2;
    assert(libai_text_output_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&o)==-1);
    assert(!calls);
    assert(libai_text_output_finish(&o,IDE_PROVIDER_OK,&r)==-1);
    empty_result(r);
    assert(libai_text_output_reset(&o)==-1);
    assert(!libai_text_output_init(&o,NULL,0,observe,&calls));
    o.capture.capacity=1;
    assert(libai_text_output_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&o)==-1);
    assert(!calls);
    assert(libai_text_output_finish(&o,IDE_PROVIDER_OK,&r)==-1);
    empty_result(r);
}

int main(void)
{
    capture_cases();
    output_cases();
    return 0;
}
