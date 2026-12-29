/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include "vdp-internal.h"

#include <stddef.h>


struct state_vdp1 __state_vdp1;
struct state_vdp2 __state_vdp2;

/* vdp2_regs_shadow (vdp2/map.h) is the state itself, read as its first member, the register shadow (#571). */
static_assert(offsetof(struct state_vdp2, shadow_regs) == 0);
extern vdp2_ioregs_t vdp2_regs_shadow __attribute__((alias("__state_vdp2")));

void
__vdp2_commit_regs(scu_dma_level_t level, const vdp2_ioregs_t *regs)
{
    /* No purge before the transfer (#667): the SH-2's cache writes through
     * (SH7604 Hardware Manual 8.4.2, p. 219), so memory already holds what the
     * CPU wrote to the shadow, and the DMA reads memory. The purge, run
     * uncached, cost the V-blank-in handler about 600 cycles a commit on the
     * native. */
    scu_dma_level_end_set(level, NULL, NULL);

    scu_dma_transfer(level, (void *)VDP2(0x0000), regs->buffer, sizeof(vdp2_ioregs_t));
}

void
__vdp2_commit(scu_dma_level_t level)
{
    __vdp2_commit_regs(level, &_state_vdp2()->shadow_regs);

    if (__vdp2_split_commit != NULL) {
        __vdp2_split_commit();
    }
}

void
__vdp2_commit_wait(scu_dma_level_t level)
{
    scu_dma_level_wait(level);
}
