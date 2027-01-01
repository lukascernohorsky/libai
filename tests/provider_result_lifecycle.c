/* SPDX-License-Identifier: Apache-2.0 */
#include "provider.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct {
    ide_provider_result result;
    libai_token_usage usage;
    long status;
    unsigned calls, clean, events, reject;
} fixture;

static int sink(ide_provider_event e,ide_provider_text t,void *arg)
{
    fixture *f=arg;
    if(e!=IDE_PROVIDER_CONTENT || t.len!=2 || memcmp(t.data,"ok",2)) return -1;
    ++f->events;
    return f->reject!=0;
}

static ide_provider_result run(void *ctx,const ide_provider_request *r,ide_provider_sink s,void *arg)
{
    fixture *f=ctx;
    ++f->calls;
    if(r->error && r->error->code==IDE_PROVIDER_OK && !r->error->http_status &&
       r->usage && !r->usage->known && !r->usage->input && !r->usage->output) ++f->clean;
    if(r->error && f->result==IDE_PROVIDER_HTTP_STATUS) r->error->http_status=f->status;
    if(r->usage) *r->usage=f->usage;
    if(f->result==IDE_PROVIDER_OK && s(IDE_PROVIDER_CONTENT,(ide_provider_text){"ok",2},arg))
        return IDE_PROVIDER_SINK;
    return f->result;
}

/* Exercise the public dispatcher with intentionally imperfect ordinary
 * in-memory adapters. No transport, model service, or external operation. */
typedef enum {
    GUARD_OK, GUARD_PRE_CANCEL, GUARD_CANCEL_BEFORE,
    GUARD_CANCEL_IN_SINK, GUARD_CANCEL_AFTER, GUARD_CANCEL_NO_EVENT,
    GUARD_REJECT_IGNORED, GUARD_REJECT_HTTP, GUARD_CANCEL_AND_REJECT,
    GUARD_CANCEL_HTTP, GUARD_REJECT_NO_TOKEN, GUARD_HTTP_FAILURE
} guard_case;

typedef struct {
    guard_case kind;
    ide_provider_operation operation;
    ide_cancel *cancel;
    unsigned calls,events;
    int first,second;
} guard_fixture;

static int receive_guarded(ide_provider_event event,ide_provider_text text,void *arg)
{
    guard_fixture *f=arg;
    if (!f->events || f->operation==IDE_PROVIDER_MODELS) {
        if (event!=(f->operation==IDE_PROVIDER_MODELS?IDE_PROVIDER_MODEL:IDE_PROVIDER_CONTENT) ||
            !text.data || text.len!=1 || text.data[0]!='x') return -1;
    } else if (event!=IDE_PROVIDER_DONE || text.len) return -1;
    ++f->events;
    if (f->kind==GUARD_CANCEL_IN_SINK || f->kind==GUARD_CANCEL_AND_REJECT)
        ide_cancel_request(f->cancel);
    return f->kind==GUARD_REJECT_IGNORED || f->kind==GUARD_REJECT_HTTP ||
        f->kind==GUARD_CANCEL_AND_REJECT || f->kind==GUARD_REJECT_NO_TOKEN;
}

static ide_provider_result run_guarded(void *ctx,const ide_provider_request *r,
    ide_provider_sink s,void *arg)
{
    guard_fixture *f=ctx;
    ++f->calls;
    if (r->usage) *r->usage=(libai_token_usage){19,7,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    if (f->kind==GUARD_CANCEL_BEFORE || f->kind==GUARD_CANCEL_NO_EVENT)
        ide_cancel_request(f->cancel);
    if (f->kind==GUARD_CANCEL_NO_EVENT) return IDE_PROVIDER_OK;
    /* Deliberately ignore the first sink return in this fixture: dispatch
     * must not forward a second callback once the boundary has closed. */
    f->first=s(r->operation==IDE_PROVIDER_MODELS?IDE_PROVIDER_MODEL:IDE_PROVIDER_CONTENT,
        (ide_provider_text){"x",1},arg)!=0;
    f->second=r->operation==IDE_PROVIDER_MODELS?
        s(IDE_PROVIDER_MODEL,(ide_provider_text){"x",1},arg)!=0:
        s(IDE_PROVIDER_DONE,(ide_provider_text){0},arg)!=0;
    if (f->kind==GUARD_CANCEL_AFTER || f->kind==GUARD_CANCEL_HTTP)
        ide_cancel_request(f->cancel);
    if (f->kind==GUARD_REJECT_HTTP || f->kind==GUARD_CANCEL_HTTP || f->kind==GUARD_HTTP_FAILURE) {
        if (r->error) r->error->http_status=429;
        return IDE_PROVIDER_HTTP_STATUS;
    }
    return IDE_PROVIDER_OK;
}

static int check_dispatch_guard(void)
{
    static const struct {
        guard_case kind;
        unsigned calls,events;
        int first,second;
        ide_provider_result expected;
    } cases[]={
        {GUARD_OK,1,2,0,0,IDE_PROVIDER_OK},
        {GUARD_PRE_CANCEL,0,0,-1,-1,IDE_PROVIDER_CANCELLED},
        {GUARD_CANCEL_BEFORE,1,0,1,1,IDE_PROVIDER_CANCELLED},
        {GUARD_CANCEL_IN_SINK,1,1,1,1,IDE_PROVIDER_CANCELLED},
        {GUARD_CANCEL_AFTER,1,2,0,0,IDE_PROVIDER_CANCELLED},
        {GUARD_CANCEL_NO_EVENT,1,0,-1,-1,IDE_PROVIDER_CANCELLED},
        {GUARD_REJECT_IGNORED,1,1,1,1,IDE_PROVIDER_SINK},
        {GUARD_REJECT_HTTP,1,1,1,1,IDE_PROVIDER_HTTP_STATUS},
        {GUARD_CANCEL_AND_REJECT,1,1,1,1,IDE_PROVIDER_CANCELLED},
        {GUARD_CANCEL_HTTP,1,2,0,0,IDE_PROVIDER_CANCELLED},
        {GUARD_REJECT_NO_TOKEN,1,1,1,1,IDE_PROVIDER_SINK},
        {GUARD_HTTP_FAILURE,1,2,0,0,IDE_PROVIDER_HTTP_STATUS}
    };
    const ide_provider_message message={IDE_PROVIDER_USER,{"hi",2}};
    for (unsigned op=0;op<3;++op) for(size_t i=0;i<sizeof cases/sizeof cases[0];++i) {
        ide_cancel cancel;
        ide_cancel_init(&cancel);
        if(cases[i].kind==GUARD_PRE_CANCEL) ide_cancel_request(&cancel);
        guard_fixture f={.kind=cases[i].kind,.operation=(ide_provider_operation)op,
            .cancel=&cancel,.first=-1,.second=-1};
        ide_provider provider={.context=&f,.models=run_guarded,.chat=run_guarded,.stream=run_guarded};
        ide_provider_error error={IDE_PROVIDER_HTTP_STATUS,503};
        libai_token_usage usage={77,88,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
        ide_provider_request q={.operation=(ide_provider_operation)op,
            .cancel=cases[i].kind==GUARD_REJECT_NO_TOKEN?NULL:&cancel,.error=&error,.usage=&usage};
        if(op!=IDE_PROVIDER_MODELS) {
            q.model=(ide_provider_text){"local",5};
            q.messages=&message;
            q.count=1;
        }
        ide_provider_result actual=ide_provider_execute(&provider,&q,receive_guarded,&f);
        if(actual!=cases[i].expected) {
            fprintf(stderr,"guard op=%u case=%u actual=%d expected=%d\n",op,(unsigned)cases[i].kind,
                (int)actual,(int)cases[i].expected);
            return 1;
        }
        CHECK(f.calls==cases[i].calls && f.events==cases[i].events);
        CHECK(f.first==cases[i].first && f.second==cases[i].second);
        CHECK(error.code==actual && error.http_status==(actual==IDE_PROVIDER_HTTP_STATUS?429:0));
        if(actual==IDE_PROVIDER_OK)
            CHECK(usage.input==19 && usage.output==7 && usage.known==(LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT));
        else CHECK(!usage.known && !usage.input && !usage.output);
    }
    return 0;
}

int main(void)
{
    CHECK(!check_dispatch_guard());
    fixture f={.result=IDE_PROVIDER_OK,.usage={123,0,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT}};
    ide_provider p={.context=&f,.chat=run};
    const ide_provider_message message={IDE_PROVIDER_USER,{"hello",5}};
    ide_provider_error error={IDE_PROVIDER_HTTP_STATUS,503};
    libai_token_usage usage={77,88,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    ide_provider_request q={.operation=IDE_PROVIDER_CHAT,.model={"local",5},
        .messages=&message,.count=1,.error=&error,.usage=&usage};
    CHECK(ide_provider_execute(&p,&q,sink,&f)==IDE_PROVIDER_OK);
    CHECK(error.code==IDE_PROVIDER_OK && !error.http_status && f.clean==1 && f.events==1);
    CHECK(usage.input==123 && !usage.output && usage.known==(LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT));
    size_t total;
    CHECK(!libai_usage_total(usage,&total) && total==123);
    f.usage=(libai_token_usage){0};
    CHECK(ide_provider_execute(&p,&q,sink,&f)==IDE_PROVIDER_OK);
    CHECK(libai_usage_total(usage,&total)==-1 && !total && !usage.known);
    f.usage=(libai_token_usage){12,1,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    const ide_provider_result failure[]={IDE_PROVIDER_HTTP_STATUS,IDE_PROVIDER_TIMEOUT,IDE_PROVIDER_REMOTE,IDE_PROVIDER_OK};
    for(size_t i=0;i<sizeof failure/sizeof failure[0];++i) {
        f.result=failure[i]; f.status=429; f.reject=(i==3);
        ide_provider_result expected=f.reject?IDE_PROVIDER_SINK:f.result;
        usage=(libai_token_usage){77,88,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
        CHECK(ide_provider_execute(&p,&q,sink,&f)==expected);
        CHECK(error.code==expected && error.http_status==(i==0?429:0));
        CHECK(!usage.known && !usage.input && !usage.output);
    }
    CHECK(f.calls==6 && f.clean==6 && f.events==3);
    q.operation=IDE_PROVIDER_STREAM;
    usage=(libai_token_usage){77,88,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    CHECK(ide_provider_execute(&p,&q,sink,&f)==IDE_PROVIDER_UNSUPPORTED);
    CHECK(error.code==IDE_PROVIDER_UNSUPPORTED && !error.http_status && !usage.known && !usage.input && !usage.output);
    ide_cancel cancel;
    ide_cancel_init(&cancel); ide_cancel_request(&cancel);
    q.operation=IDE_PROVIDER_CHAT; q.cancel=&cancel;
    usage=(libai_token_usage){77,88,LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT};
    CHECK(ide_provider_execute(&p,&q,sink,&f)==IDE_PROVIDER_CANCELLED);
    CHECK(error.code==IDE_PROVIDER_CANCELLED && !error.http_status && !usage.known && !usage.input && !usage.output);
    CHECK(f.calls==6 && f.clean==6 && f.events==3);
    q.cancel=NULL; f.result=IDE_PROVIDER_OK; f.reject=0;
    CHECK(ide_provider_execute(&p,&q,sink,&f)==IDE_PROVIDER_OK);
    CHECK(error.code==IDE_PROVIDER_OK && !error.http_status && usage.input==12 && usage.output==1 &&
        usage.known==(LIBAI_USAGE_INPUT|LIBAI_USAGE_OUTPUT));
    CHECK(f.calls==7 && f.clean==7 && f.events==4);
    return 0;
}
