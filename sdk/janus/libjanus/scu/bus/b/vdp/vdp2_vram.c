/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <string.h>

#include <cpu/dmac.h>

#include <vdp2/cram.h>
#include <vdp2/vram.h>

#include "vdp-internal.h"

/* RAMCTL, 18000EH (ST-058-R2, RAM Control Register, p. 45): CRKTE is bit 15,
 * CRMD bits 13-12, VRBMD and VRAMD bits 9 and 8, the RDBS fields bits 7-0 */
#define RAMCTL_CRKTE_SHIFT      15
#define RAMCTL_CRKTE            (1U << RAMCTL_CRKTE_SHIFT)
#define RAMCTL_VRAM_MODE_SHIFT  8
#define RAMCTL_VRAM_MODE_MASK   (0x3U << RAMCTL_VRAM_MODE_SHIFT)
/* The colour RAM mode the coefficient table in colour RAM takes (p. 45) */
#define RAMCTL_CRMD_COEFF_TABLE VDP2_CRAM_MODE_1

static vdp2_vram_ctl_t _vdp2_vram_ctl = {
    .coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
    .vram_mode   = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
};

void
__vdp2_vram_init(void)
{
    _state_vdp2()->vram_ctl = &_vdp2_vram_ctl;

    vdp2_vram_control_set(&_vdp2_vram_ctl);
    vdp2_vram_cycp_clear();

    cpu_dmac_memset(0, (void *)VDP2_VRAM(0x0000), 0x00000000, VDP2_VRAM_SIZE);
}

/* __vdp2_vram_init without the clear, VDP2 VRAM left as it is (__vdp_init_kept, vdp_init.c, #269). Its lines again rather than
 * a call from __vdp2_vram_init, which changed the code of every Janus program (#269's A.BIN control). */
void
__vdp2_vram_kept_init(void)
{
    _state_vdp2()->vram_ctl = &_vdp2_vram_ctl;

    /* vdp2_vram_control_set's shadow lines without its writes of VRSIZE and RAMCTL (#568): the kept start writes no
     * VDP2 register, the program's first state sends them with the rest. */
    _state_vdp2()->shadow_regs.ramctl &= ~RAMCTL_CRKTE;
    _state_vdp2()->shadow_regs.ramctl |= _vdp2_vram_ctl.coeff_table << RAMCTL_CRKTE_SHIFT;
    _state_vdp2()->shadow_regs.ramctl &= ~RAMCTL_VRAM_MODE_MASK;
    _state_vdp2()->shadow_regs.ramctl |= _vdp2_vram_ctl.vram_mode << RAMCTL_VRAM_MODE_SHIFT;
    _state_vdp2()->shadow_regs.vrsize = 0x0000;
    vdp2_vram_cycp_clear();
}

void
vdp2_vram_control_set(const vdp2_vram_ctl_t *vram_ctl)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    assert(vram_ctl != NULL);

    /* The manual (ST-058-R2, RAM Control Register, p. 45) asks for Color
     * RAM mode 1 whenever CRKTE is 1. libyaul cleared CRMD's low bit and
     * set bit coeff_table instead, which is RDBSA0's: Janus's mode 1, set by
     * __vdp2_cram_init just before, became mode 0 in every program that
     * doesn't set its own, and RDBSA0 became 01B, a coefficient table bank
     * for RBG0 (#389: RAMCTL 0301H on the native, 30-11-2026). The mode and
     * the RDBS bits are left as they are; with the coefficients in colour
     * RAM, the mode must already be 1 */
    assert((vram_ctl->coeff_table != VDP2_VRAM_CTL_COEFF_TABLE_CRAM) ||
      (vdp2_cram_mode_get() == RAMCTL_CRMD_COEFF_TABLE) ||
      !"vdp2_vram_control_set: the coefficient table in colour RAM takes colour RAM mode 1 (ST-058-R2 p. 45)");

    /* Coefficient table storage: CRKTE */
    _state_vdp2()->shadow_regs.ramctl &= ~RAMCTL_CRKTE;
    _state_vdp2()->shadow_regs.ramctl |= vram_ctl->coeff_table << RAMCTL_CRKTE_SHIFT;

    /* VRAM mode: VRBMD and VRAMD */
    _state_vdp2()->shadow_regs.ramctl &= ~RAMCTL_VRAM_MODE_MASK;
    _state_vdp2()->shadow_regs.ramctl |= vram_ctl->vram_mode << RAMCTL_VRAM_MODE_SHIFT;

    vdp2_ioregs->vrsize = 0x0000;
    vdp2_ioregs->ramctl = _state_vdp2()->shadow_regs.ramctl;

    /* The control the program gave, not the bytes of the pointer to it
     * (libyaul's memcpy from &vram_ctl, #187). An assignment and not a
     * memcpy: __vdp2_vram_init passes the state's own control, and an
     * assignment between the same object is defined (C11 6.5.16.1p3) where
     * memcpy's is not */
    *_state_vdp2()->vram_ctl = *vram_ctl;
}

void
vdp2_vram_usage_set(const vdp2_vram_usage_t *vram_usage)
{
    _state_vdp2()->shadow_regs.ramctl &= 0xFF00;

    _state_vdp2()->shadow_regs.ramctl |= vram_usage->a0;
    _state_vdp2()->shadow_regs.ramctl |= vram_usage->a1 << 2;
    _state_vdp2()->shadow_regs.ramctl |= vram_usage->b0 << 4;
    _state_vdp2()->shadow_regs.ramctl |= vram_usage->b1 << 6;
}

vdp2_vram_cycp_t *
vdp2_vram_cycp_get(void)
{
    return (vdp2_vram_cycp_t *)&_state_vdp2()->shadow_regs.cyc[0];
}

void
vdp2_vram_cycp_set(const vdp2_vram_cycp_t *vram_cycp)
{
    assert(vram_cycp != NULL);

    vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &vram_cycp->pt[0]);
    vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &vram_cycp->pt[1]);
    vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &vram_cycp->pt[2]);
    vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &vram_cycp->pt[3]);
}

void
vdp2_vram_cycp_clear(void)
{
    vdp2_vram_cycp_bank_clear(VDP2_VRAM_BANK_A0);
    vdp2_vram_cycp_bank_clear(VDP2_VRAM_BANK_A1);
    vdp2_vram_cycp_bank_clear(VDP2_VRAM_BANK_B0);
    vdp2_vram_cycp_bank_clear(VDP2_VRAM_BANK_B1);
}

/* The cycle pattern registers are one longword a bank, A0, A1, B0 and B1 in that order (CYCA0 to CYCB1, 180010H to
 * 18001EH; ST-058-R2 3.3, VRAM Cycle Pattern Register, p. 39): a bank's index is its number's two low bits, the
 * same in the getter, the setter and the clear (#731). Below the asserts of the functions every program links
 * (vdp2_vram_control_set's), so their __LINE__ stays and those programs' hashes with it. */
#define CYCP_BANK_MASK          0x3U
/* Code 1111 is "no access" in every one of a bank's eight timings (p. 39) */
#define CYCP_NO_ACCESS          0xFFFFFFFFUL

vdp2_vram_cycp_bank_t *
vdp2_vram_cycp_bank_get(vdp2_vram_bank_t bank)
{
    return (vdp2_vram_cycp_bank_t *)&_state_vdp2()->shadow_regs.cyc[bank & CYCP_BANK_MASK];
}

void
vdp2_vram_cycp_bank_set(vdp2_vram_bank_t bank,
  const vdp2_vram_cycp_bank_t *cycp_bank)
{
    assert(cycp_bank != NULL);

    _state_vdp2()->shadow_regs.cyc[bank & CYCP_BANK_MASK] = cycp_bank->raw;
}

void
vdp2_vram_cycp_bank_clear(vdp2_vram_bank_t bank)
{
    _state_vdp2()->shadow_regs.cyc[bank & CYCP_BANK_MASK] = CYCP_NO_ACCESS;
}
