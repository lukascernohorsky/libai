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
    return ide_provider_result_message(IDE_PROVIDER_OK) == NULL;
}
