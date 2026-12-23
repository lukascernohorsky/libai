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
    p.chat = stub;
    if (libai_provider_capabilities(&p) != LIBAI_CAP_CHAT) return 2;
    p.models = stub;
    if (libai_provider_capabilities(&p) != (LIBAI_CAP_CHAT | LIBAI_CAP_MODELS)) return 3;
    p.stream = stub;
    return libai_provider_capabilities(&p) !=
        (LIBAI_CAP_CHAT | LIBAI_CAP_MODELS | LIBAI_CAP_STREAM);
}
