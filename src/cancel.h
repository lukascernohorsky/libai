/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IDE_CANCEL_H
#define IDE_CANCEL_H
#include <stdatomic.h>
#include <stdbool.h>
/* Initialize before sharing; keep alive until the request returns.
 * One token per operation; cancellation is sticky. */
typedef struct { atomic_bool requested; } ide_cancel;
static inline void ide_cancel_init(ide_cancel *c) { atomic_init(&c->requested,false); }
static inline void ide_cancel_request(ide_cancel *c) { atomic_store(&c->requested,true); }
static inline bool ide_cancelled(const ide_cancel *c) { return c && atomic_load(&c->requested); }
#endif
