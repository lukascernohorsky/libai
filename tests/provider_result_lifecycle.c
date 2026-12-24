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

int main(void)
{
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
