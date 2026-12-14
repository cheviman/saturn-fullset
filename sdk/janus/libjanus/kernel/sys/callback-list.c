/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <sys/callback-list.h>
#include <sys/cdefs.h>

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

#include <cpu/intc.h>

#include "callback-list-internal.h"

/* SR's interrupt mask that holds off every interrupt but the NMI (SH7604 hardware manual, the status register's
 * I3-I0: the NMI's level 16 is above any mask) */
#define MASK_ALL 15

static void _default_handler(void *work);
static void _pair_write(callback_t *callback, callback_handler_t handler, void *work);

callback_list_t *
callback_list_alloc(uint32_t count)
{
    return __callback_list_request_alloc(count, malloc);
}

void
callback_list_free(callback_list_t *callback_list)
{
    __callback_list_request_free(callback_list, free);
}

void
callback_list_init(callback_list_t *callback_list, callback_t *callbacks,
    uint32_t count)
{
    assert(callback_list != NULL);
    assert(callbacks != NULL);
    assert(count > 0);

    callback_list->count = count;
    callback_list->callbacks = callbacks;

    callback_list_clear(callback_list);
}

void
callback_list_process(callback_list_t *callback_list)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    callback_t *callback = callback_list->callbacks;
    const callback_t * const last_callback =
        &callback_list->callbacks[callback_list->count - 1];

    for (; callback <= last_callback; callback++) {
        callback_call(callback);
    }
}

void
callback_list_rev_process(callback_list_t *callback_list)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    callback_t *callback = &callback_list->callbacks[callback_list->count - 1];
    const callback_t * const first_callback = callback_list->callbacks;

    for (; callback >= first_callback; callback--) {
        callback_call(callback);
    }
}

callback_id_t
callback_list_callback_add(callback_list_t *callback_list,
    callback_handler_t handler, void *work)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    uint32_t id;
    for (id = 0; id < callback_list->count; id++) {
        if (callback_list->callbacks[id].handler != _default_handler) {
            continue;
        }

        callback_set(&callback_list->callbacks[id], handler, work);

        return id;
    }

    assert(id != callback_list->count);

    return -1;
}

void
callback_list_callback_remove(callback_list_t *callback_list, callback_id_t id)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);
    assert((uint32_t)id < callback_list->count);

    callback_init(&callback_list->callbacks[id]);
}

void
callback_list_clear(callback_list_t *callback_list)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    for (uint32_t i = 0; i < callback_list->count; i++) {
        callback_init(&callback_list->callbacks[i]);
    }
}

void
callback_init(callback_t *callback)
{
    assert(callback != NULL);

    _pair_write(callback, _default_handler, NULL);
}

void
callback_set(callback_t *callback, callback_handler_t handler, void *work)
{
    assert(callback != NULL);

    _pair_write(callback, (handler != NULL) ? handler : _default_handler, work);
}

static void
_default_handler(void *work __unused)
{
}

/* Interrupt handlers read the slots (vdp_sync.c's V-blank and VDP1 ones, vdp_dma's list, scu_dma.c's level ends,
 * cpu_dmac.c, cpu_sci.c). The pair is stored with SR's mask at 15, so an interrupt of this CPU sees the old pair or
 * the new one, never one's handler with the other's work: before #762 the two stores were plain, and one in between
 * called the new handler with the old work (sdk/tests/isr_race's callback disc on 56d0b648: 535 of 39173 calls).
 * One that asks meanwhile is taken a few instructions later, at the restore. Masked rather than the handler pointed
 * at the default while the work is stored: that way an interrupt in between would call neither pair, and a V-blank
 * handler would lose its frame's call; here none is lost, only delayed. scu_ic_ihr_set holds its two stores the same
 * way.
 * The restore's write of SR has a "memory" clobber (cpu_reg_sr_set), which also keeps the stores before the setter
 * returns, as #741's barrier did: the compiler never sees the slots called, and under LTO a program that set one,
 * printed and idled had the store dropped as dead (six setters of sdk/tests/isr_setters on e52f3cb3). Not volatile
 * slots: every read of one would be volatile, and callback_t is a public type */
//? The mask is this CPU's: a slot one SH-2 sets while the other's interrupt reads it is not covered.
static void
_pair_write(callback_t *callback, callback_handler_t handler, void *work)
{
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(MASK_ALL);
    callback->handler = handler;
    callback->work = work;
    cpu_intc_mask_set(sr_mask);
}
