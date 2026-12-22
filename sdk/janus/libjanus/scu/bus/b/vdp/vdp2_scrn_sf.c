/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <vdp2/scrn.h>

#include "vdp-internal.h"

/* vdp2_scrn_sf_type_t: bit 3 says a bitmap screen, bits 4 and 5 are the special color calculation and the special
 * priority bits, where a bitmap palette number register has NBG0's and RBG0's (BMPNA and BMPNB, ST-058-R2 p. 353). */
#define SF_TYPE_BITMAP          0x08
#define SF_TYPE_BITS            0x30
/* The same two bits in a pattern name control register: NxSCC is bit 8 and NxSPR bit 9 (PNCN0 to PNCR). */
#define SF_TYPE_PNC_SHIFT       4
/* NBG1's in BMPNA: bits 12 and 13. */
#define SF_TYPE_NBG1_BMP_SHIFT  8

/* The screen's place in the registers of one field a screen: NBG0 to NBG3, then RBG0. */
#define SF_INDEX_RBG0           4

void
vdp2_scrn_sf_set(vdp2_scrn_t scroll_screen, uint32_t sf_mode,
  vdp2_scrn_sf_type_t sf_type, vdp2_scrn_sf_code_t sf_code)
{
    vdp2_ioregs_t * const shadow_regs = &_state_vdp2()->shadow_regs;

    const bool is_format_cell = ((sf_type & SF_TYPE_BITMAP) == 0x00);
    const uint16_t type_bits = sf_type & SF_TYPE_BITS;

    uint32_t index;
    uint16_t *pnc_reg;
    uint16_t *bmp_reg;
    uint32_t bmp_shift;

    bmp_reg = NULL;
    bmp_shift = 0;

    switch (scroll_screen) {
    case VDP2_SCRN_NBG0:
        index = 0;
        pnc_reg = &shadow_regs->pncn0;
        bmp_reg = &shadow_regs->bmpna;
        break;
    case VDP2_SCRN_NBG1:
        index = 1;
        pnc_reg = &shadow_regs->pncn1;
        bmp_reg = &shadow_regs->bmpna;
        bmp_shift = SF_TYPE_NBG1_BMP_SHIFT;
        break;
    case VDP2_SCRN_NBG2:
        index = 2;
        pnc_reg = &shadow_regs->pncn2;
        break;
    case VDP2_SCRN_NBG3:
        index = 3;
        pnc_reg = &shadow_regs->pncn3;
        break;
    case VDP2_SCRN_RBG0:
    case VDP2_SCRN_RBG0_PA:
    case VDP2_SCRN_RBG0_PB:
        index = SF_INDEX_RBG0;
        pnc_reg = &shadow_regs->pncr;
        bmp_reg = &shadow_regs->bmpnb;
        break;
    default:
        assert(!"vdp2_scrn_sf_set: a scroll screen it doesn't take");
        return;
    }

    if (!is_format_cell && (bmp_reg == NULL)) {
        assert(!"vdp2_scrn_sf_set: NBG2 and NBG3 are never bitmaps");
        return;
    }

    shadow_regs->sfsel &= ~(1 << index);
    shadow_regs->sfsel |= (sf_code & 0x01) << index;

    shadow_regs->sfprmd &= ~(0x03 << (index * 2));
    shadow_regs->sfprmd |= (sf_mode & 0x03) << (index * 2);

    if (is_format_cell) {
        *pnc_reg &= ~(SF_TYPE_BITS << SF_TYPE_PNC_SHIFT);
        *pnc_reg |= type_bits << SF_TYPE_PNC_SHIFT;
    } else {
        *bmp_reg &= ~(SF_TYPE_BITS << bmp_shift);
        *bmp_reg |= type_bits << bmp_shift;
    }
}

void
vdp2_scrn_sf_codes_set(vdp2_scrn_sf_code_t code, vdp2_scrn_sf_code_range_t code_range)
{
    switch (code) {
    case VDP2_SCRN_SF_CODE_A:
        _state_vdp2()->shadow_regs.sfcode &= 0xFF00;
        _state_vdp2()->shadow_regs.sfcode |= (uint16_t)code_range;
        break;
    case VDP2_SCRN_SF_CODE_B:
        _state_vdp2()->shadow_regs.sfcode &= 0x00FF;
        _state_vdp2()->shadow_regs.sfcode |= (uint16_t)code_range << 8;
        break;
    default:
        break;
    }
}
