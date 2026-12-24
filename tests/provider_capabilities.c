/* SPDX-License-Identifier: Apache-2.0 */
#include "provider_capabilities.h"
static ide_provider_result stub(void *ctx, const ide_provider_request *r,
    ide_provider_sink sink, void *arg)
{
    (void)ctx; (void)r; (void)sink; (void)arg;
    return IDE_PROVIDER_OK;
}
int main(void)
{
    ide_provider p = {0};
    if (libai_provider_capabilities(NULL) || libai_provider_capabilities(&p)) return 1;
    for (unsigned mask = 0; mask < 8; ++mask) {
        p.models = (mask & LIBAI_CAP_MODELS) ? stub : NULL;
        p.chat = (mask & LIBAI_CAP_CHAT) ? stub : NULL;
        p.stream = (mask & LIBAI_CAP_STREAM) ? stub : NULL;
        if (libai_provider_capabilities(&p) != mask) return 2;
    }
    return 0;
}
