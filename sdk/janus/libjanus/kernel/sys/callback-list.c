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

#include <cpu/cache.h>
#include <cpu/intc.h>

#include <cpu-internal.h>

#include "callback-list-internal.h"

/* SR's interrupt mask that holds off every interrupt but the NMI (SH7604 hardware manual, the status register's
 * I3-I0: the NMI's level 16 is above any mask) */
#define MASK_ALL 15

/* A31-A29 of an address, its partition (SH7604 hardware manual, table 7.3, p. 134): 000 the cache area, 001 its
 * cache-through alias, the same memory. A slot in another partition (the cache's data array used as RAM, which is a
 * CPU's own) is reached at its own address */
#define PARTITION_SHIFT              29
#define PARTITION_CACHE_THROUGH_LAST 1

/* The lock both CPUs take to read or write a shared slot: 0 when free, bit 7 set by the TAS.B that took it. TAS.B doesn't
 * release the bus between its read and its write (7.10, p. 202), so of two CPUs that try at once one gets the byte at
 * 0; its read is cache-through (8.4.4, p. 221), and the byte is written back through its cache-through address, so
 * neither CPU's cache keeps a copy. atomic.c's lock, the same way (#497), but a byte of its own: a callback never waits
 * for an atomic of the other CPU. In .bss, 0 before the slave can start (__sys_init clears it first) */
static uint8_t _callback_lock;

#define CALLBACK_LOCK ((volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_callback_lock))

static void _default_handler(void *work);
static uint8_t _lock_take(void);
static void _lock_give(uint8_t sr_mask);
static volatile callback_t *_slot_through(const callback_t *callback);
static void _slot_store(callback_t *callback, callback_handler_t handler, void *work);
static void _pair_write(callback_t *callback, callback_handler_t handler, void *work);
static void _shared_pair_write(callback_t *callback, callback_handler_t handler, void *work);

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

void
callback_list_process_clear(callback_list_t *callback_list)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    /* Each slot is read and cleared with this CPU's interrupts masked, and called after: an add of an interrupt, or of
     * a callback of this list, is made before the read and called here, or after it and kept for the next time. With
     * callback_list_process and then callback_list_clear, one made between a slot's call and the clear was cleared
     * without a call (#781). The mask's restore has a "memory" clobber (cpu_reg_sr_set): the reads and stores stay
     * inside it */
    for (uint32_t i = 0; i < callback_list->count; i++) {
        callback_t * const callback = &callback_list->callbacks[i];
        const uint8_t sr_mask = cpu_intc_mask_get();

        cpu_intc_mask_set(MASK_ALL);

        const callback_handler_t handler = callback->handler;
        void * const work = callback->work;

        callback->handler = _default_handler;
        callback->work = NULL;

        cpu_intc_mask_set(sr_mask);

        handler(work);
    }
}

void
callback_list_shared_process_clear(callback_list_t *callback_list)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    /* callback_list_process_clear's step under the lock, the slot read through its cache-through address: an add of
     * the other CPU too is made before the take and called here, or after it and kept for the next time (#781) */
    for (uint32_t i = 0; i < callback_list->count; i++) {
        callback_t * const callback = &callback_list->callbacks[i];
        const uint8_t sr_mask = _lock_take();
        const volatile callback_t * const through = _slot_through(callback);
        const callback_handler_t handler = through->handler;
        void * const work = through->work;

        _slot_store(callback, _default_handler, NULL);
        _lock_give(sr_mask);

        handler(work);
    }
}

callback_id_t
callback_list_callback_add(callback_list_t *callback_list,
    callback_handler_t handler, void *work)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    /* The free slot is found and taken with this CPU's interrupts masked: before #781 an interrupt that added between
     * the scan and the store took the same slot, and one of the two adds was lost */
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(MASK_ALL);

    uint32_t id;
    for (id = 0; id < callback_list->count; id++) {
        callback_t * const callback = &callback_list->callbacks[id];

        if (callback->handler == _default_handler) {
            callback->handler = (handler != NULL) ? handler : _default_handler;
            callback->work = work;

            break;
        }
    }

    cpu_intc_mask_set(sr_mask);

    assert(id != callback_list->count);

    return (id != callback_list->count) ? (callback_id_t)id : -1;
}

callback_id_t
callback_list_shared_callback_add(callback_list_t *callback_list,
    callback_handler_t handler, void *work)
{
    assert(callback_list != NULL);
    assert(callback_list->callbacks != NULL);
    assert(callback_list->count > 0);

    /* The free slot is found and taken under one hold of the lock: two CPUs that add at once take two slots, and the
     * other CPU's callback_list_shared_process_clear can't clear the slot between the two (#781). The hold reads every
     * slot up to the free one, through its cache-through address, so the other CPU may wait that long: a few cycles a
     * slot */
    const uint8_t sr_mask = _lock_take();

    uint32_t id;
    for (id = 0; id < callback_list->count; id++) {
        callback_t * const callback = &callback_list->callbacks[id];

        if (_slot_through(callback)->handler == _default_handler) {
            _slot_store(callback, (handler != NULL) ? handler : _default_handler, work);

            break;
        }
    }

    _lock_give(sr_mask);

    assert(id != callback_list->count);

    return (id != callback_list->count) ? (callback_id_t)id : -1;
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

void
callback_shared_set(callback_t *callback, callback_handler_t handler, void *work)
{
    assert(callback != NULL);

    _shared_pair_write(callback, (handler != NULL) ? handler : _default_handler, work);
}

void
callback_shared_call(const callback_t *callback)
{
    assert(callback != NULL);

    /* The pair is read under the lock, through its cache-through address, and called after the lock is given back:
     * a handler may set a shared slot itself, and the lock is not taken twice */
    const uint8_t sr_mask = _lock_take();
    const volatile callback_t * const through = _slot_through(callback);
    const callback_handler_t handler = through->handler;
    void * const work = through->work;

    _lock_give(sr_mask);

    assert(handler != NULL);

    handler(work);
}

static void
_default_handler(void *work __unused)
{
}

/* Called by the master once the slave is stopped (cpu-internal.h's __cpu_dual_slave_stopped, #793): the lock, if taken,
 * is the slave's, as the master runs no stop path inside a hold (a hold is a few instructions with its CPU's
 * interrupts masked, and calls nothing). The byte is written through its cache-through address, as _lock_give does.
 *? A slave stopped inside callback_shared_set or callback_list_shared_callback_add may leave its slot half written:
 *? the handler of the new pair with the work of the old one. Nothing tells; the program that stops a slave while it
 *? sets a slot can't count on that slot */
void
__callback_lock_abandon(void)
{
    *CALLBACK_LOCK = 0;
}

/* The lock, taken with this CPU's interrupts masked: its holder gives it back after a few instructions, and no
 * interrupt of its own CPU can come in between and wait for it (so an NMI handler, level 16, must not call a slot:
 * it could find its own CPU holding the lock). The other CPU waits those few instructions. A slave stopped while it
 * holds the lock (the master's SSHOFF or clock change, the master's crash screen after a crash of the slave there)
 * would leave it taken for good: the master gives it back once the slave is stopped (__callback_lock_abandon, #793) */
static inline uint8_t __always_inline
_lock_take(void)
{
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(MASK_ALL);

    /* T is 1 when the byte was 0: the lock is this CPU's. Otherwise the other CPU has it: try again */
    __asm__ volatile ("1:\n"
                      "\ttas.b @%0\n"
                      "\tbf 1b"
        : /* No outputs */
        : "r" (CALLBACK_LOCK)
        : "t", "memory");

    return sr_mask;
}

static inline void __always_inline
_lock_give(uint8_t sr_mask)
{
    /* The slot's stores reach memory before this one: the CPU writes in order, and the cache writes through (8.4.2,
     * p. 219). The "memory" clobber keeps the compiler from moving them past it */
    __asm__ volatile ("" : : : "memory");
    *CALLBACK_LOCK = 0;

    cpu_intc_mask_set(sr_mask);
}

/* A slot as the other CPU's stores leave it: each SH-2's cache has no snoop function (8.5.3, p. 227), so a CPU that
 * read a slot keeps the line until it is replaced, and a pair the other CPU stored since is not seen through it */
static inline volatile callback_t * __always_inline
_slot_through(const callback_t *callback)
{
    const uintptr_t address = (uintptr_t)callback;

    if ((address >> PARTITION_SHIFT) <= PARTITION_CACHE_THROUGH_LAST) {
        return (volatile callback_t *)(address | CPU_CACHE_THROUGH);
    }

    return (volatile callback_t *)address;
}

/* Stored at the slot's own address: the cache writes through, so memory has the pair for the other CPU, and this
 * CPU's line, if it holds one, is updated with it (8.4.2, p. 219) */
static inline void __always_inline
_slot_store(callback_t *callback, callback_handler_t handler, void *work)
{
    volatile callback_t * const slot = callback;

    slot->handler = handler;
    slot->work = work;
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
 * slots: every read of one would be volatile, and callback_t is a public type.
 * The mask is this CPU's: every slot of Janus's is one CPU's (the SCU's interrupts reach the master alone, SCU
 * User's Manual figure 1.2, p. 3, and vdp_sync.c's and scu_dma.c's setters assert the master; cpu_dmac.c's and
 * cpu_sci.c's tables are each CPU's own). A slot both CPUs set takes _shared_pair_write (#781) */
static void
_pair_write(callback_t *callback, callback_handler_t handler, void *work)
{
    const uint8_t sr_mask = cpu_intc_mask_get();

    cpu_intc_mask_set(MASK_ALL);
    callback->handler = handler;
    callback->work = work;
    cpu_intc_mask_set(sr_mask);
}

/* _pair_write across the CPUs (#781): the mask is only this CPU's, so the lock keeps the other's
 * callback_shared_call out of the two stores, and that call reads the slot through its cache-through address, where a
 * cached read gave a pair the other CPU had replaced (sdk/tests/isr_race's dual disc). Not every slot this way: on
 * Janus's V-blank-in the lock and the reads past the cache made the handler about 200 master cycles longer
 * (sgl_handover on the native), and libsgl's slIntFunction ran past the V-blank-out in sgl_system's intf_f1_6400
 * (#794). The lock's give and the SR restore have "memory" clobbers, which keep the stores before the setter
 * returns, as _pair_write's restore does */
static void
_shared_pair_write(callback_t *callback, callback_handler_t handler, void *work)
{
    const uint8_t sr_mask = _lock_take();

    _slot_store(callback, handler, work);
    _lock_give(sr_mask);
}
