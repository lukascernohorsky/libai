/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>
typedef struct { unsigned scenario,calls,events; ide_cancel *cancel; } fixture;
static int observer(ide_provider_event event,ide_provider_text text,void *arg)
{
    fixture *f=arg;
    (void)text;
    ++f->events;
    if (f->scenario==5u && event==IDE_PROVIDER_CONTENT) return -1;
    if (f->scenario==6u && event==IDE_PROVIDER_DONE) ide_cancel_request(f->cancel);
    return 0;
}
static ide_provider_result reply(void *arg,const ide_provider_request *r,
    ide_provider_sink sink,void *sink_arg)
{
    fixture *f=arg;
    ++f->calls;
    assert(r->usage && r->error && !r->usage->known && !r->error->http_status);
    *r->usage=(libai_token_usage){42,7,3};
    if (f->scenario==4u) { r->error->http_status=429; return IDE_PROVIDER_HTTP_STATUS; }
    if (f->scenario==7u) r->usage->known=4;
    if (f->scenario==8u) *r->usage=(libai_token_usage){0,99,LIBAI_USAGE_INPUT};
    if (f->scenario==9u) *r->usage=(libai_token_usage){0};
    if (f->scenario!=9u) {
        if (sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"A\xc4",2},sink_arg)) return IDE_PROVIDER_SINK;
        if (f->scenario!=2u && sink(IDE_PROVIDER_CONTENT,(ide_provider_text){"\x8d\n",2},sink_arg)) return IDE_PROVIDER_SINK;
        if (f->scenario==3u) return IDE_PROVIDER_REMOTE;
    }
    if (f->scenario==1u) return IDE_PROVIDER_OK;
    if (sink(IDE_PROVIDER_DONE,(ide_provider_text){0},sink_arg)) return IDE_PROVIDER_SINK;
    return IDE_PROVIDER_OK;
}
int main(void)
{
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    fixture f={0};
    ide_provider p={.context=&f,.chat=reply,.stream=reply};
    libai_text_completion completion;
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"local",5},
        .messages=&message,.count=1,.error=&completion.error,.usage=&completion.usage};
    char buffer[5];
    libai_text_output output;
    const ide_provider_result expected[]={IDE_PROVIDER_OK,IDE_PROVIDER_PROTOCOL,
        IDE_PROVIDER_PROTOCOL,IDE_PROVIDER_REMOTE,IDE_PROVIDER_HTTP_STATUS,
        IDE_PROVIDER_SINK,IDE_PROVIDER_CANCELLED,IDE_PROVIDER_PROTOCOL,
        IDE_PROVIDER_OK,IDE_PROVIDER_OK};
    for (unsigned op=0;op<2;++op) for (unsigned capture=0;capture<2;++capture) {
        q.operation=op?IDE_PROVIDER_STREAM:IDE_PROVIDER_CHAT;
        assert(!libai_text_output_init(&output,capture?buffer:NULL,capture?sizeof buffer:0,observer,&f));
        for (f.scenario=0;f.scenario<10;++f.scenario) {
            ide_cancel cancel;
            ide_cancel_init(&cancel);
            f.cancel=&cancel;
            q.cancel=&cancel;
            f.events=0;
            assert(libai_text_completion_execute(&p,&q,&output,&completion)==expected[f.scenario]);
            assert(completion.error.code==expected[f.scenario]);
            assert(completion.error.http_status==(f.scenario==4?429:0));
            if (expected[f.scenario]!=IDE_PROVIDER_OK) {
                assert(!completion.output.has_text && !completion.output.text.data &&
                    !completion.output.metrics.bytes && !completion.scalars &&
                    !completion.usage.input && !completion.usage.output && !completion.usage.known);
                if(capture) assert(!buffer[0]);
                continue;
            }
            assert(completion.output.has_text==capture);
            assert(completion.output.metrics.bytes==(f.scenario==9?0:4));
            assert(completion.output.metrics.lines==(f.scenario==9?0:1));
            assert(completion.scalars==(f.scenario==9?0:3));
            if(capture) assert(completion.output.text.data==buffer &&
                completion.output.text.len==completion.output.metrics.bytes &&
                (f.scenario==9?!buffer[0]:!memcmp(buffer,"A\xc4\x8d\n",5)));
            if(f.scenario==8) assert(!completion.usage.input && !completion.usage.output && completion.usage.known==LIBAI_USAGE_INPUT);
            else if(f.scenario==9) assert(!completion.usage.known);
            else assert(completion.usage.input==42 && completion.usage.output==7 && completion.usage.known==3);
        }
    }
    assert(f.calls==40);
    q.cancel=NULL;
    f.scenario=0;
    assert(!libai_text_output_init(&output,buffer,4,NULL,NULL));
    assert(libai_text_completion_execute(&p,&q,&output,&completion)==IDE_PROVIDER_SINK);
    assert(!completion.output.text.data && !completion.usage.known && !buffer[0]);
    q.operation=IDE_PROVIDER_MODELS;
    assert(libai_text_completion_execute(&p,&q,&output,&completion)==IDE_PROVIDER_INVALID);
    assert(f.calls==41);
    q.operation=IDE_PROVIDER_CHAT;
    ide_provider_error error;
    libai_token_usage usage;
    q.error=&error; q.usage=&usage;
    assert(!libai_text_output_init(&output,buffer,sizeof buffer,NULL,NULL));
    assert(libai_text_completion_execute(&p,&q,&output,&completion)==IDE_PROVIDER_OK);
    assert(error.code==IDE_PROVIDER_OK && !error.http_status && usage.input==42 && usage.output==7 && usage.known==3);
    return 0;
}
