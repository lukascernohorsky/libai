/* SPDX-License-Identifier: Apache-2.0 */
#ifndef LIBAI_H
#define LIBAI_H

#define LIBAI_API_VERSION_MAJOR 0
#define LIBAI_API_VERSION_MINOR 1
#define LIBAI_API_VERSION_PATCH 0

/* Experimental API. Existing ide_ symbols remain source compatible. */
#include "provider.h"
#include "http.h"
#include "ollama_tags.h"
#include "llama_provider.h"
#include "context_budget.h"
#include "model_context.h"
#include "model_list.h"
#include "context_policy.h"
#include "context_session.h"
#include "context_estimate.h"
#include "provider_capabilities.h"

#endif
