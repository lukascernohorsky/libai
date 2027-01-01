/* SPDX-License-Identifier: Apache-2.0 */
#include "provider.h"
#include "version.h"
/* The build systems pass the same literal version used for their package
 * metadata. Check the actual preprocessor result without adding any
 * exported symbols or running a target executable. */
#if defined(LIBAI_EXPECT_VERSION_MAJOR) || defined(LIBAI_EXPECT_VERSION_MINOR) || defined(LIBAI_EXPECT_VERSION_PATCH)
_Static_assert(LIBAI_API_VERSION_MAJOR == LIBAI_EXPECT_VERSION_MAJOR,
               "libai build metadata and C API major version differ");
_Static_assert(LIBAI_API_VERSION_MINOR == LIBAI_EXPECT_VERSION_MINOR,
               "libai build metadata and C API minor version differ");
_Static_assert(LIBAI_API_VERSION_PATCH == LIBAI_EXPECT_VERSION_PATCH,
               "libai build metadata and C API patch version differ");
#endif
#define MAX_BYTES 1048576u
#define MAX_MESSAGES 1024u

/* Enforce the caller's synchronous event boundary even for a custom
 * provider that accidentally continues after cancellation or refusal.
 * The adapter still owns its operation and must stop promptly. */
typedef struct {
    ide_provider_sink sink;
    void *arg;
    const ide_cancel *cancel;
    int rejected;
} dispatch_guard;

static int dispatch_event(ide_provider_event event,ide_provider_text text,void *arg)
{
    dispatch_guard *guard=arg;
    if (guard->rejected || ide_cancelled(guard->cancel)) return -1;
    int result=guard->sink(event,text,guard->arg);
    if (result) {
        guard->rejected=1;
        return result;
    }
    return ide_cancelled(guard->cancel)?-1:0;
}
static ide_provider_result dispatch(const ide_provider *p, const ide_provider_request *r,
    ide_provider_sink sink, void *arg)
{
    ide_provider_run run;
    if (!p || !r || !sink) return IDE_PROVIDER_INVALID;
    switch (r->operation) {
    case IDE_PROVIDER_MODELS:
        if (r->model.len || r->count || r->messages) return IDE_PROVIDER_INVALID;
        run=p->models;
        break;
    case IDE_PROVIDER_CHAT:
    case IDE_PROVIDER_STREAM: {
        size_t remaining=MAX_BYTES;
        if (!r->model.data || !r->model.len || r->model.len>remaining ||
            !r->messages || !r->count || r->count>MAX_MESSAGES)
            return IDE_PROVIDER_INVALID;
        remaining-=r->model.len;
        for (size_t i=0;i<r->count;++i) {
            const ide_provider_message *m=&r->messages[i];
            if ((unsigned)m->role>IDE_PROVIDER_ASSISTANT ||
                (!m->content.data && m->content.len) || m->content.len>remaining)
                return IDE_PROVIDER_INVALID;
            remaining-=m->content.len;
        }
        run=r->operation==IDE_PROVIDER_CHAT?p->chat:p->stream;
        break;
    }
    default: return IDE_PROVIDER_INVALID;
    }
    if (!run) return IDE_PROVIDER_UNSUPPORTED;
    if(ide_cancelled(r->cancel)) return IDE_PROVIDER_CANCELLED;
    dispatch_guard guard={sink,arg,r->cancel,0};
    ide_provider_result result=run(p->context,r,dispatch_event,&guard);
    /* Match the built-in adapters' final cancellation check. A custom
     * adapter cannot publish success after caller cancellation or refusal. */
    if (ide_cancelled(r->cancel)) return IDE_PROVIDER_CANCELLED;
    if (guard.rejected && result==IDE_PROVIDER_OK) return IDE_PROVIDER_SINK;
    return result;
}

ide_provider_result ide_provider_execute(const ide_provider *p,const ide_provider_request *r,
    ide_provider_sink sink,void *arg)
{
    if(r && r->error) *r->error=(ide_provider_error){IDE_PROVIDER_OK,0};
    if(r && r->usage) *r->usage=(libai_token_usage){0};
    ide_provider_result result=dispatch(p,r,sink,arg);
    if(r && r->error) {
        r->error->code=result;
        if(result!=IDE_PROVIDER_HTTP_STATUS) r->error->http_status=0;
    }
    if(r && r->usage && result!=IDE_PROVIDER_OK) *r->usage=(libai_token_usage){0};
    return result;
}
const char *ide_provider_result_message(ide_provider_result result)
{
    switch(result) {
    case IDE_PROVIDER_OK: return "Success";
    case IDE_PROVIDER_INVALID: return "Invalid request or configuration";
    case IDE_PROVIDER_UNSUPPORTED: return "Unsupported operation";
    case IDE_PROVIDER_CANCELLED: return "Request cancelled";
    case IDE_PROVIDER_TRANSPORT: return "Transport failed";
    case IDE_PROVIDER_HTTP_STATUS: return "HTTP request rejected";
    case IDE_PROVIDER_LIMIT: return "Response size limit exceeded";
    case IDE_PROVIDER_PROTOCOL: return "Invalid or incomplete provider response";
    case IDE_PROVIDER_REMOTE: return "Provider reported an error";
    case IDE_PROVIDER_SINK: return "Event consumer rejected data";
    case IDE_PROVIDER_MEMORY: return "Allocation failed";
    case IDE_PROVIDER_TIMEOUT: return "Request timed out";
    default: return "Provider operation failed";
    }
}
