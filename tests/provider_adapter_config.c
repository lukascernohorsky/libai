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
    return 0;
}
