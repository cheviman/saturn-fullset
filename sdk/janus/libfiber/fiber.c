/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <gamemath/defs.h>
#include <gamemath/uint32.h>

#include <cpu/intc.h>
#include <cpu/registers.h>

#include "fiber.h"

/* The SR bits a new fiber takes from the code that makes it (SH7604 Hardware Manual, 2.1.2, figure 2.2, p.16): the
 * interrupt mask I3-I0 and S, the MAC instruction's saturation, are how that code runs. T, Q and M are what one
 * instruction leaves for the next (a compare for its branch, a DIV1 step for the next one), and a C function reads
 * none of them on entry. The reserved bits read 0 and only 0 may be written to them. */
#define FIBER_SR_INHERITED_BITS (CPU_SR_I_BITS_MASK | CPU_SR_S_BIT_MASK)

extern void __context_save(fiber_t *fiber);
extern void __context_switch(fiber_t *from_fiber, fiber_t *to_fiber);

static fiber_t _fiber_parent;
static fiber_t * _fiber_current = &_fiber_parent;

static fiber_stack_alloc_t _stack_alloc = memalign;
static fiber_stack_free_t _stack_free   = free;

void
fiber_init(void)
{
    /* The pointer is held first and then cast: a cast applied to the call itself is what -Wbad-function-cast
     * warns about (#764) */
    void * const master_stack = cpu_dual_master_stack_get();

    _fiber_parent.reg_file.sp = (uintptr_t)master_stack;
    _fiber_parent.reg_file.vbr = cpu_reg_vbr_get();
}

void
fiber_stack_allocator_set(fiber_stack_alloc_t stack_alloc, fiber_stack_free_t stack_free)
{
    _stack_alloc = (stack_alloc != NULL) ? stack_alloc : memalign;
    _stack_free = (stack_free != NULL) ? stack_free : free;
}

int32_t
fiber_fiber_init(fiber_t *fiber, ssize_t stack_size, fiber_entry_t entry)
{
    const ssize_t round_stack_size = uint32_pow2_round_next(stack_size);

    fiber->size = clamp(round_stack_size, 16, 4096);
    fiber->stack = _stack_alloc(16, fiber->size);
    if (fiber->stack == NULL) {
        return -1;
    }

    /* The first switch to the fiber loads R0 to R15, PR and SR from its register file (context_switch.sx), so all
     * of it is set here, not left as the fiber_t held: one on the stack or in reused memory holds anything, and an
     * SR of all ones there started the entry with every interrupt masked (#767). R0 to R14 start at 0. */
    (void)memset(&fiber->reg_file, 0x00, sizeof(fiber->reg_file));

    /* The entry runs at the interrupt level of the code that made the fiber, the program's */
    fiber->reg_file.sr = cpu_reg_sr_get() & FIBER_SR_INHERITED_BITS;

    /* Stack grows towards zero */
    fiber->reg_file.sp = (uintptr_t)&fiber->stack[fiber->size];
    /* When context switching function returns, PC is set to PR, which is
     * why we set PR and not PC. There are no instructions that allow us to
     * manipulate PC */
    fiber->reg_file.pr = (uintptr_t)entry;
    fiber->reg_file.vbr = cpu_reg_vbr_get();

    return 0;
}

void
fiber_fiber_deinit(fiber_t *fiber)
{
    /* The block fiber_fiber_init took from the allocator: the saved stack pointer only points into it. Cleared
     * after it is given back, so a second deinit frees nothing (#732). */
    if (fiber->stack != NULL) {
        _stack_free(fiber->stack);

        fiber->stack = NULL;
        fiber->reg_file.sp = 0x00000000;
    }
}

void
fiber_yield(fiber_t *to)
{
    const uint8_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    if (to == NULL) {
        to = &_fiber_parent;
    }

    fiber_t * const fiber_previous = _fiber_current;

    _fiber_current = to;

    __context_switch(fiber_previous, _fiber_current);

    cpu_intc_mask_set(sr_mask);
}
