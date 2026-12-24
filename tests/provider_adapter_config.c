/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "provider_capabilities.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static int sink(ide_provider_event event, ide_provider_text text, void *arg)
{
    (void)event;
    (void)text;
    ++*(unsigned *)arg;
    return 0;
}
int main(void)
{
    ide_ollama_config ollama = {.timeout_ms=5000};
    ide_llama_config llama = {.timeout_ms=5000};
    ide_provider adapters[] = {ide_ollama_provider(&ollama), ide_llama_provider(&llama),
        ide_ollama_provider(NULL), ide_llama_provider(NULL)};
    CHECK(adapters[0].context == &ollama && adapters[1].context == &llama);
    CHECK(adapters[2].context == NULL && adapters[3].context == NULL);
    const ide_provider_message message = {IDE_PROVIDER_USER,{"hello",5}};
    for (size_t i=0; i<sizeof adapters/sizeof adapters[0]; ++i) {
        CHECK(libai_provider_capabilities(&adapters[i]) ==
            (LIBAI_CAP_MODELS | LIBAI_CAP_CHAT | LIBAI_CAP_STREAM));
        const ide_provider_operation ops[] = {IDE_PROVIDER_MODELS, IDE_PROVIDER_CHAT, IDE_PROVIDER_STREAM};
        for (size_t j=0; j<sizeof ops/sizeof ops[0]; ++j) {
            unsigned events = 0;
            ide_provider_request q = {.operation=ops[j]};
            if (q.operation != IDE_PROVIDER_MODELS) {
                q.model = (ide_provider_text){"local",5};
                q.messages = &message;
                q.count = 1;
            }
            CHECK(ide_provider_execute(&adapters[i], &q, sink, &events) == IDE_PROVIDER_INVALID);
            CHECK(events == 0);
        }
    }
    /* Configured capabilities are queryable without contacting a server.
     * Adapter-level capability flags still describe supported methods. */
    const char *const endpoints[]={NULL,"","http://localhost:11434/api"};
    const long timeouts[]={0,5000};
    CHECK(!libai_ollama_config_capabilities(NULL));
    CHECK(!libai_llama_config_capabilities(NULL));
    for (size_t t=0;t<sizeof timeouts/sizeof *timeouts;++t)
        for (size_t m=0;m<sizeof endpoints/sizeof *endpoints;++m)
            for (size_t c=0;c<sizeof endpoints/sizeof *endpoints;++c) {
                unsigned expected=t?((m==2?LIBAI_CAP_MODELS:0u) |
                    (c==2?LIBAI_CAP_CHAT|LIBAI_CAP_STREAM:0u)):0u;
                ollama=(ide_ollama_config){endpoints[m],timeouts[t],endpoints[c]};
                llama=(ide_llama_config){endpoints[m],timeouts[t],endpoints[c]};
                CHECK(libai_ollama_config_capabilities(&ollama)==expected);
                CHECK(libai_llama_config_capabilities(&llama)==expected);
                CHECK(libai_provider_capabilities(&adapters[0])==7u);
                CHECK(libai_provider_capabilities(&adapters[1])==7u);
            }
    /* Explicitly unavailable operations reject empty configured URLs locally. */
    ollama=(ide_ollama_config){"",5000,""};
    llama=(ide_llama_config){"",5000,""};
    for (size_t i=0;i<2;++i) {
        unsigned events=0;
        ide_provider_request q={.operation=IDE_PROVIDER_MODELS};
        CHECK(ide_provider_execute(&adapters[i],&q,sink,&events)==IDE_PROVIDER_INVALID);
        q.operation=IDE_PROVIDER_CHAT;
        q.model=(ide_provider_text){"local",5};
        q.messages=&message;
        q.count=1;
        CHECK(ide_provider_execute(&adapters[i],&q,sink,&events)==IDE_PROVIDER_INVALID);
        q.operation=IDE_PROVIDER_STREAM;
        CHECK(ide_provider_execute(&adapters[i],&q,sink,&events)==IDE_PROVIDER_INVALID);
        CHECK(!events);
    }
    return 0;
}
