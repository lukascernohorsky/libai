/* SPDX-License-Identifier: Apache-2.0 */
#include "provider.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct { unsigned calls[3], events; ide_provider_event event; } fixture;

static int receive(ide_provider_event event,ide_provider_text text,void *arg)
{
    fixture *f=arg;
    if(text.len!=2 || memcmp(text.data,"ok",2)) return -1;
    ++f->events;
    f->event=event;
    return 0;
}
static ide_provider_result emit(fixture *f,const ide_provider_request *r,
    ide_provider_sink sink,void *arg,ide_provider_operation op)
{
    ++f->calls[op];
    if(r->operation!=op) return IDE_PROVIDER_FAILED;
    return sink(op==IDE_PROVIDER_MODELS?IDE_PROVIDER_MODEL:IDE_PROVIDER_CONTENT,
        (ide_provider_text){"ok",2},arg)?IDE_PROVIDER_SINK:IDE_PROVIDER_OK;
}
static ide_provider_result models(void *ctx,const ide_provider_request *r,ide_provider_sink s,void *arg)
{ return emit(ctx,r,s,arg,IDE_PROVIDER_MODELS); }
static ide_provider_result chat(void *ctx,const ide_provider_request *r,ide_provider_sink s,void *arg)
{ return emit(ctx,r,s,arg,IDE_PROVIDER_CHAT); }
static ide_provider_result stream(void *ctx,const ide_provider_request *r,ide_provider_sink s,void *arg)
{ return emit(ctx,r,s,arg,IDE_PROVIDER_STREAM); }

int main(void)
{
    const ide_provider_message message={IDE_PROVIDER_USER,{"hello",5}};
    for(unsigned mask=0;mask<8;++mask)
        for(unsigned op=0;op<3;++op) {
            fixture f={0};
            ide_provider p={.context=&f,.models=mask&1?models:NULL,
                .chat=mask&2?chat:NULL,.stream=mask&4?stream:NULL};
            ide_provider_request q={.operation=(ide_provider_operation)op};
            if(op!=IDE_PROVIDER_MODELS) {
                q.model=(ide_provider_text){"local",5};
                q.messages=&message;
                q.count=1;
            }
            unsigned supported=(mask>>op)&1u;
            CHECK(ide_provider_execute(&p,&q,receive,&f)==
                (supported?IDE_PROVIDER_OK:IDE_PROVIDER_UNSUPPORTED));
            for(unsigned i=0;i<3;++i)
                CHECK(f.calls[i]==(i==op?supported:0));
            CHECK(f.events==supported);
            if(supported) CHECK(f.event==(op==IDE_PROVIDER_MODELS?IDE_PROVIDER_MODEL:IDE_PROVIDER_CONTENT));
        }
    return 0;
}
