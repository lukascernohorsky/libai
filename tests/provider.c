/* SPDX-License-Identifier: Apache-2.0 */
#include "provider.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failure line %d\n",__LINE__); return 1; } } while (0)
typedef struct { int calls, events, reject; ide_provider_event event; } fixture;
static int sink(ide_provider_event e, ide_provider_text t, void *arg)
{
    fixture *f=arg;
    ++f->events;
    f->event=e;
    return f->reject || t.len!=3 || memcmp(t.data,"a\0b",3);
}
static ide_provider_result run(void *ctx,const ide_provider_request *r,ide_provider_sink s,void *arg)
{
    fixture *f=ctx;
    ++f->calls;
    return s(r->operation==IDE_PROVIDER_MODELS?IDE_PROVIDER_MODEL:IDE_PROVIDER_CONTENT,
        (ide_provider_text){"a\0b",3},arg)?IDE_PROVIDER_FAILED:IDE_PROVIDER_OK;
}
int main(void)
{
    fixture f={0};
    ide_provider p={&f,run,run,NULL};
    ide_provider_request r={.operation=IDE_PROVIDER_MODELS};
    ide_provider_error err={IDE_PROVIDER_HTTP_STATUS,503};
    r.error=&err;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_OK);
    CHECK(err.code==IDE_PROVIDER_OK && !err.http_status);
    CHECK(f.calls==1 && f.events==1 && f.event==IDE_PROVIDER_MODEL);
    ide_provider_message m={IDE_PROVIDER_USER,{"hi",2}};
    r=(ide_provider_request){.operation=IDE_PROVIDER_CHAT,.model={"local",5},.messages=&m,.count=1};
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_OK);
    CHECK(f.calls==2 && f.event==IDE_PROVIDER_CONTENT);
    r.operation=IDE_PROVIDER_STREAM;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_UNSUPPORTED && f.calls==2);
    p.stream=run;
    f.reject=1;
    r.error=&err;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_FAILED && f.calls==3);
    CHECK(err.code==IDE_PROVIDER_FAILED && !err.http_status);
    m.role=(ide_provider_role)99;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_INVALID);
    m.role=IDE_PROVIDER_USER;
    m.content.len=1048576u;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_INVALID);
    m.content=(ide_provider_text){NULL,1};
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_INVALID);
    r.count=1025;
    CHECK(ide_provider_execute(&p,&r,sink,&f)==IDE_PROVIDER_INVALID);
    CHECK(ide_provider_execute(NULL,&r,sink,&f)==IDE_PROVIDER_INVALID);
    CHECK(f.calls==3);
    CHECK(err.code==IDE_PROVIDER_INVALID && !err.http_status);
    CHECK(!strcmp(ide_provider_result_message(IDE_PROVIDER_TIMEOUT),"Request timed out"));
    return 0;
}
