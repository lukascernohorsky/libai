/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>
#include <string.h>

static int send(ide_provider_sink sink,void *arg,const char *s,size_t n)
{
    return sink(IDE_PROVIDER_CONTENT,(ide_provider_text){s,n},arg);
}

/* Ordinary in-process provider fixture. Split UTF-8 bytes at each possible
 * boundary so that assembly is independent of callback fragmentation. */
typedef struct {
    const char *text;
    size_t length,split;
    int mode;
} fixture;
static ide_provider_result run(void *arg,const ide_provider_request *r,
    ide_provider_sink sink,void *context)
{
    fixture *f=arg;
    assert(r->operation==IDE_PROVIDER_STREAM || r->operation==IDE_PROVIDER_CHAT);
    if (send(sink,context,f->text,f->split)) return IDE_PROVIDER_SINK;
    if (send(sink,context,f->text+f->split,f->length-f->split)) return IDE_PROVIDER_SINK;
    if (f->mode==1) return IDE_PROVIDER_OK; /* missing DONE */
    if (sink(IDE_PROVIDER_DONE,(ide_provider_text){0},context)) return IDE_PROVIDER_SINK;
    if (f->mode==2) return IDE_PROVIDER_FAILED;
    return IDE_PROVIDER_OK;
}

int main(void)
{
    const char multilingual[]="Příliš žluťoučký kůň 🌍";
    const size_t n=sizeof(multilingual)-1;
    char buffer[sizeof(multilingual)];
    libai_text_capture c;
    const ide_provider_text unwritten={"unwritten",9};
    ide_provider_text view=unwritten;
    fixture fixture_data={multilingual,n,0,0};
    ide_provider provider={.context=&fixture_data,.chat=run,.stream=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    ide_provider_request request={.operation=IDE_PROVIDER_STREAM,.model={"model",5},
        .messages=&message,.count=1};
    assert(!libai_text_capture_init(&c,buffer,sizeof(buffer)));
    for (size_t split=0;split<=n;split++) {
        fixture_data.split=split;
        assert(!libai_text_capture_reset(&c));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_capture_sink,&c);
        /* A fresh sentinel makes each iteration prove that finish writes its output. */
        view=unwritten;
        assert(result==IDE_PROVIDER_OK && !libai_text_capture_finish(&c,result,&view));
        assert(view.len==n && view.data==buffer && !memcmp(view.data,multilingual,n+1));
    }
    request.operation=IDE_PROVIDER_CHAT;
    assert(!libai_text_capture_reset(&c));
    view=unwritten;
    assert(!libai_text_capture_finish(&c,ide_provider_execute(&provider,&request,libai_text_capture_sink,&c),&view));
    assert(view.len==n && view.data==buffer && !memcmp(view.data,multilingual,n+1));

    /* A capacity exactly equal to content bytes lacks the NUL slot. */
    assert(!libai_text_capture_init(&c,buffer,n));
    assert(ide_provider_execute(&provider,&request,libai_text_capture_sink,&c)==IDE_PROVIDER_SINK);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_SINK,&view)==-1 && !view.data && !view.len && !buffer[0]);
    assert(!libai_text_capture_init(&c,buffer,sizeof(buffer)));
    for (int mode=1;mode<=2;mode++) {
        fixture_data.mode=mode;
        assert(!libai_text_capture_reset(&c));
        ide_provider_result result=ide_provider_execute(&provider,&request,libai_text_capture_sink,&c);
        view=unwritten;
        assert(libai_text_capture_finish(&c,result,&view)==-1 && !view.data && !view.len && !buffer[0]);
    }

    /* Empty completion is known and distinguishable from no result. */
    assert(!libai_text_capture_reset(&c));
    assert(!libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&c));
    view=unwritten;
    assert(!libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view) && view.data==buffer && !view.len && !buffer[0]);
    assert(libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&c)==-1);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1 && !view.data && !view.len);
    assert(!libai_text_capture_reset(&c));
    assert(libai_text_capture_sink(IDE_PROVIDER_MODEL,(ide_provider_text){"model",5},&c)==-1);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1 && !view.data && !view.len);

    assert(!libai_text_capture_reset(&c));
    const char binary[]={'a','\0','b'};
    assert(!send(libai_text_capture_sink,&c,binary,sizeof(binary)));
    assert(!libai_text_capture_sink(IDE_PROVIDER_DONE,(ide_provider_text){0},&c));
    view=unwritten;
    assert(!libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view));
    assert(view.data==buffer && view.len==sizeof(binary) && !memcmp(view.data,binary,sizeof(binary)) && !buffer[sizeof(binary)]);
    assert(libai_text_capture_init(&c,buffer,0)==-1);
    assert(libai_text_capture_reset(&c)==-1);
    view=unwritten;
    assert(libai_text_capture_finish(&c,IDE_PROVIDER_OK,&view)==-1 && !view.data && !view.len);
    return 0;
}
