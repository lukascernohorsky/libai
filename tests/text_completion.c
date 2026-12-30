/* SPDX-License-Identifier: Apache-2.0 */
#ifdef LIBAI_TEST_INSTALLED_HEADERS
#include <libai/libai.h>
#else
#include "libai.h"
#endif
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
    libai_text_completion_summary total={0};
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
            ide_provider_result result=libai_text_completion_execute(&p,&q,&output,&completion);
            assert(result==expected[f.scenario]);
            const libai_text_completion_summary before=total;
            assert(libai_text_completion_summary_add(&total,result,&completion)==(result==IDE_PROVIDER_OK?0:-1));
            if (result!=IDE_PROVIDER_OK) assert(!memcmp(&before,&total,sizeof total));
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
    assert(libai_text_completion_summary_valid(&total));
    assert(total.unicode.text.completions==12 && total.unicode.text.empty_completions==4 &&
        total.unicode.text.bytes==32 && total.unicode.text.lines==8 &&
        total.unicode.scalars==24);
    assert(total.usage.completions==12 && total.usage.input_measured==8 &&
        total.usage.output_measured==4 && total.usage.input_tokens==168 &&
        total.usage.output_tokens==28);
    libai_token_usage complete;
    assert(!libai_usage_summary_complete(&total.usage,&complete) && !complete.known);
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

    /* Disjoint period, true captured response and known token counts. */
    libai_text_completion_summary day={0};
    assert(!libai_text_completion_summary_add(&day,IDE_PROVIDER_OK,&completion));
    assert(!libai_usage_summary_complete(&day.usage,&complete) && complete.known==3);
    const libai_text_completion_summary old_day=day;
    assert(!libai_text_completion_summary_merge(&total,&day));
    assert(total.unicode.text.completions==13 && total.unicode.text.bytes==36 &&
        total.unicode.scalars==27 && total.usage.input_tokens==210);
    assert(!memcmp(&old_day,&day,sizeof day));
    libai_text_completion_summary before=total;
    libai_text_completion_summary empty={0};
    assert(!libai_text_completion_summary_merge(&total,&empty));
    assert(!memcmp(&before,&total,sizeof total));
    assert(libai_text_completion_summary_merge(&total,&total));
    assert(!memcmp(&before,&total,sizeof total));

    /* Invalid status, view shape, UTF-8 count, usage mask, and mixed periods. */
    const libai_text_completion good=completion;
    assert(libai_text_completion_summary_add(NULL,IDE_PROVIDER_OK,&good));
    assert(libai_text_completion_summary_add(&total,IDE_PROVIDER_OK,NULL));
    for (unsigned i=0;i<8;i++) {
        completion=good;
        switch(i) {
        case 0: completion.error.code=IDE_PROVIDER_PROTOCOL; break;
        case 1: completion.error.http_status=200; break;
        case 2: completion.output.has_text=2; break;
        case 3: completion.output.text.data=NULL; break;
        case 4: completion.output.text.len--; break;
        case 5: completion.output.has_text=0; break;
        case 6: completion.scalars=0; break;
        default: completion.usage.known=4; break;
        }
        assert(libai_text_completion_summary_add(&total,IDE_PROVIDER_OK,&completion));
        assert(!memcmp(&before,&total,sizeof total));
    }
    day.usage.completions++;
    assert(!libai_text_completion_summary_valid(&day));
    assert(libai_text_completion_summary_merge(&total,&day));
    assert(!memcmp(&before,&total,sizeof total));
    assert(!libai_text_completion_summary_valid(NULL));
    /* Ensure overflow after the first half would succeed is atomic. */
    day=old_day;
    day.usage.input_tokens=SIZE_MAX;
    before=day;
    assert(libai_text_completion_summary_add(&day,IDE_PROVIDER_OK,&good));
    assert(!memcmp(&before,&day,sizeof day));
    assert(libai_text_completion_summary_merge(&day,&old_day));
    assert(!memcmp(&before,&day,sizeof day));

    /* A large, internally consistent text count can fail first-half merge. */
    day=(libai_text_completion_summary){.unicode={.text={.completions=1,
        .lf_terminated=1,.bytes=SIZE_MAX,.line_breaks=SIZE_MAX,.lines=SIZE_MAX},
        .scalars=SIZE_MAX},.usage={.completions=1}};
    assert(libai_text_completion_summary_valid(&day));
    before=day;
    assert(libai_text_completion_summary_add(&day,IDE_PROVIDER_OK,&good));
    assert(!memcmp(&before,&day,sizeof day));
    assert(libai_text_completion_summary_merge(&day,&old_day));
    assert(!memcmp(&before,&day,sizeof day));

    char retained[5]={'X','X','X','X','X'};
    libai_text_completion snapshot={0};
    size_t needed=0;
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&good,NULL,0,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_SHORT && needed==5);
    assert(!snapshot.output.has_text && retained[0]=='X');
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&good,retained,4,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_SHORT && needed==5);
    assert(retained[0]=='X' && retained[4]=='X' && !snapshot.output.has_text);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&good,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_OK);
    assert(snapshot.output.text.data==retained && snapshot.output.text.len==4 && snapshot.scalars==3 && snapshot.usage.input==42 && !memcmp(retained,"A\xc4\x8d\n",5));
    const libai_text_completion copy_before=snapshot;
    libai_text_completion altered=good;
    altered.scalars=4;
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&altered,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID && !needed);
    altered=good; altered.output.text=(ide_provider_text){"A\xff\x8d\n",4};
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&altered,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID);
    altered=good; altered.output.has_text=0; altered.output.text=(ide_provider_text){0};
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&altered,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_UNCAPTURED);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_REMOTE,&good,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&good,NULL,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&good,retained,sizeof retained,NULL,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID);
    assert(!memcmp(&copy_before,&snapshot,sizeof snapshot) && !memcmp(retained,"A\xc4\x8d\n",5));
    f.scenario=3;
    assert(libai_text_completion_execute(&p,&q,&output,&completion)==IDE_PROVIDER_REMOTE);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_REMOTE,&completion,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_INVALID);
    assert(!memcmp(&copy_before,&snapshot,sizeof snapshot) && !memcmp(retained,"A\xc4\x8d\n",5));
    f.scenario=9;
    assert(libai_text_completion_execute(&p,&q,&output,&completion)==IDE_PROVIDER_OK);
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&completion,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_OK && needed==1 && !retained[0] && snapshot.output.has_text && !snapshot.output.text.len);
    /* Length-delimited data, including an embedded NUL. */
    altered=(libai_text_completion){.output={.text={"a\0b",3},.metrics={3,0,1,0},.has_text=1},.scalars=3};
    assert(libai_text_completion_snapshot(IDE_PROVIDER_OK,&altered,retained,sizeof retained,&snapshot,&needed)==LIBAI_TEXT_SNAPSHOT_OK && needed==4 && !memcmp(retained,"a\0b\0",4));
    return 0;
}
