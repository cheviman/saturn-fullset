/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <cpu/dmac.h>

#include <vdp2/cram.h>

#include "vdp-internal.h"

/* The colour RAM mode the kept start sets, as its vdp2_cram_mode_set(1) did before #568: CRMD 1 (ST-058-R2, RAM
 * Control Register, p. 45), the mode vdp2_vram.c's coefficient table in colour RAM asks for (RAMCTL_CRMD_COEFF_TABLE). */
#define VDP2_CRAM_KEPT_MODE 1U

void
__vdp2_cram_init(void)
{
    vdp2_cram_mode_set(1);

    cpu_dmac_memset(0, (void *)VDP2_CRAM(0x0000), 0x00000000, VDP2_CRAM_SIZE);
}

/* __vdp2_cram_init without the clear, color RAM left as it is (__vdp_init_kept, vdp_init.c, #269). Its lines again rather than
 * a call from __vdp2_cram_init, which changed the code of every Janus program (#269's A.BIN control). */
void
__vdp2_cram_kept_init(void)
{
    /* Mode 1 in the shadow only (#568): the kept start writes no VDP2 register, the program's first state sends
     * RAMCTL with the rest of the registers. */
    _state_vdp2()->shadow_regs.ramctl &= 0xCFFF;
    _state_vdp2()->shadow_regs.ramctl |= VDP2_CRAM_KEPT_MODE << 12;
}

vdp2_cram_mode_t
vdp2_cram_mode_get(void)
{
    return ((_state_vdp2()->shadow_regs.ramctl >> 12) & 0x03);
}

void
vdp2_cram_mode_set(vdp2_cram_mode_t mode)
{
    volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

    _state_vdp2()->shadow_regs.ramctl &= 0xCFFF;
    _state_vdp2()->shadow_regs.ramctl |= mode << 12;

    vdp2_ioregs->ramctl = _state_vdp2()->shadow_regs.ramctl;
}

void
vdp2_cram_offset_set(vdp2_scrn_t scroll_screen, vdp2_cram_t cram)
{
    /* The offset is three bits in every mode (CRAOFA/CRAOFB, ST-058-R2 p. 217): 256 entries, 200H bytes in modes 0
     * and 1, 400H in mode 2 (four bytes an entry, Figure 3.10). Mode 2's shift was left unmasked, so the CPU
     * address's 25F00000H base reached the other screens' fields (#309). */
    cram = ((((vdp2_cram_mode_get()) == 2)
      ? (cram >> 10)
      : (cram >> 9))) & 0x07;

    switch (scroll_screen) {
    case VDP2_SCRN_NBG0:
        _state_vdp2()->shadow_regs.craofa &= 0xFFF8;
        _state_vdp2()->shadow_regs.craofa |= cram;
        break;
    case VDP2_SCRN_NBG1:
        _state_vdp2()->shadow_regs.craofa &= 0xFF8F;
        _state_vdp2()->shadow_regs.craofa |= cram << 4;
        break;
    case VDP2_SCRN_NBG2:
        _state_vdp2()->shadow_regs.craofa &= 0xF8FF;
        _state_vdp2()->shadow_regs.craofa |= cram << 8;
        break;
    case VDP2_SCRN_NBG3:
        _state_vdp2()->shadow_regs.craofa &= 0x8FFF;
        _state_vdp2()->shadow_regs.craofa |= cram << 12;
        break;
    case VDP2_SCRN_RBG0:
    case VDP2_SCRN_RBG0_PA:
    case VDP2_SCRN_RBG0_PB:
        _state_vdp2()->shadow_regs.craofb &= 0xFFF8;
        _state_vdp2()->shadow_regs.craofb |= cram;
        break;
    case VDP2_SCRN_SPRITE:
        _state_vdp2()->shadow_regs.craofb &= 0xFF8F;
        _state_vdp2()->shadow_regs.craofb |= cram << 4;
        break;
    default:
        break;
    }
}
