/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_PROVIDER_CAPABILITIES_H
#define LIBAI_PROVIDER_CAPABILITIES_H
#include "provider.h"

enum {
    LIBAI_CAP_MODELS = 1u << 0,
    LIBAI_CAP_CHAT = 1u << 1,
    LIBAI_CAP_STREAM = 1u << 2
};

/* Adapter capabilities only; does not imply remote model support. */
static inline unsigned libai_provider_capabilities(const ide_provider *p)
{
    if (!p) return 0;
    return (p->models ? LIBAI_CAP_MODELS : 0u) |
           (p->chat ? LIBAI_CAP_CHAT : 0u) |
           (p->stream ? LIBAI_CAP_STREAM : 0u);
}
#endif
