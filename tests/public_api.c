/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include "libai.h"
#include <string.h>

int main(void)
{
    ide_provider_request req = {0};
    req.operation = IDE_PROVIDER_CHAT;
    if (LIBAI_API_VERSION_MAJOR != 0 || LIBAI_API_VERSION_MINOR != 1)
        return 1;
    if (req.operation != IDE_PROVIDER_CHAT)
        return 1;
    libai_context_budget budget = {1024, 256, 128};
    libai_model_context model = {4096, 1024};
    ide_provider provider = {0};
    size_t tokens = 0;
    if (libai_context_remaining(budget, &tokens) || tokens != 640)
        return 1;
    if (libai_model_context_effective(model) != 1024 ||
        libai_context_warn(model, 896, 128, 0) != 0)
        return 1;
    if (libai_estimate_tokens(17) != 5 ||
        libai_estimate_calibrated(100, 8, 2, &tokens) || tokens != 25)
        return 1;
    if (libai_provider_capabilities(&provider) != 0)
        return 1;
    return ide_provider_result_message(IDE_PROVIDER_OK) == NULL;
}
