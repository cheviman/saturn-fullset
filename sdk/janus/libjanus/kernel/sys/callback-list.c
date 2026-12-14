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

#include "callback-list-internal.h"

static void _default_handler(void *work);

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

    callback->handler = _default_handler;
    callback->work = NULL;

    /* Kept, as callback_set's */
    __compiler_membar();
}

void
callback_set(callback_t *callback, callback_handler_t handler, void *work)
{
    assert(callback != NULL);

    callback->handler = (handler != NULL) ? handler : _default_handler;
    callback->work = work;

    /* Interrupt handlers read the slots (vdp_sync.c's V-blank and VDP1 ones, vdp_dma's list, scu_dma.c's level
     * ends, cpu_dmac.c, cpu_sci.c), and the compiler never sees them called. A program that sets one, does
     * something that reads nothing (prints) and idles had the store dropped as dead under LTO, and the interrupt
     * called the handler from before: six setters of sdk/tests/isr_setters on e52f3cb3 (#741). The barrier keeps the
     * store before the setter returns. A volatile slot would too, but every read of it would be volatile, and
     * callback_t is a public type */
    __compiler_membar();
}

static void
_default_handler(void *work __unused)
{
}
