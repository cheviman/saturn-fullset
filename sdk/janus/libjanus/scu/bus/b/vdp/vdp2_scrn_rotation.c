/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <vdp2/cram.h>
#include <vdp2/fields.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include "vdp-internal.h"

void
vdp2_scrn_rotation_cell_format_set(const vdp2_scrn_cell_format_t *cell_format,
  const vdp2_scrn_rotation_map_t *rotation_map)
{
    vdp2_scrn_cell_ccc_set(cell_format);
    vdp2_scrn_char_size_set(cell_format);
    vdp2_scrn_plane_size_set(cell_format);

    if (rotation_map->single) {
        vdp2_scrn_map_plane_set(cell_format, VDP2_SCRN_PLANE_A, rotation_map->plane);
        vdp2_scrn_map_plane_set(cell_format, VDP2_SCRN_PLANE_B, rotation_map->plane);

        /* Use the MPABR[AB] register to fill/copy the remaining 7 other
         * registers */
        const uint16_t *mpab_reg;
        mpab_reg = (uint16_t *)&_state_vdp2()->shadow_regs.mpabra;

        uint16_t *mp_reg;
        mp_reg = (uint16_t *)&_state_vdp2()->shadow_regs.mpcdra;

        if (cell_format->scroll_screen == VDP2_SCRN_RBG0_PB) {
            mpab_reg += 8;
            mp_reg += 8;
        }

        const uint16_t mpab_bits = *mpab_reg;

        *mp_reg++ = mpab_bits; /* CD */
        *mp_reg++ = mpab_bits; /* EF */
        *mp_reg++ = mpab_bits; /* GH */
        *mp_reg++ = mpab_bits; /* IJ */
        *mp_reg++ = mpab_bits; /* KL */
        *mp_reg++ = mpab_bits; /* MN */
        *mp_reg   = mpab_bits; /* OP */
    } else {
        for (uint32_t plane = 0; plane < 16; plane++) {
            vdp2_scrn_map_plane_set(cell_format, plane, rotation_map->base_addr[plane]);
        }
    }

    vdp2_scrn_pnd_set(cell_format);
}

/* RPMD's mode is bits 1 and 0 (ST-058-R2 6.3, Rotation Parameter Mode Register, p. 162): both are cleared before
 * the new mode goes in, so a mode 2 or 3 doesn't stay under a later 0 or 1 (#728). */
void
vdp2_scrn_rotation_rp_mode_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    _state_vdp2()->shadow_regs.rpmd &= (uint16_t)~VDP2_FIELDS_RPMD;
    _state_vdp2()->shadow_regs.rpmd |= rotation_params->rp_mode & VDP2_FIELDS_RPMD;
}

/* RPTA holds the table's address in words, not bytes (ST-058-R2 6.3, p. 158-159; Figure 6.4's example, p. 156):
 * vdp2_scrn_rotation_table_address_set's rule, the only one in Janus (#672). */
void
vdp2_scrn_rotation_rp_table_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    vdp2_scrn_rotation_table_address_set(rotation_params->rp_table_base);
}

void
vdp2_scrn_rotation_coeff_table_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    _state_vdp2()->shadow_regs.ktaof = 0x0000;

    const vdp2_scrn_coeff_params_t * const coeff_params =
      &rotation_params->coeff_params;

    if (!coeff_params->enable) {
        return;
    }

    assert(rotation_params->rp_table != NULL);

    switch (rotation_params->coeff_params.word_size) {
    case VDP2_SCRN_COEFF_WORD_SIZE_1:
        _state_vdp2()->shadow_regs.ktaof = (rotation_params->rp_table->kast >> 17) & 0x07;
        break;
    case VDP2_SCRN_COEFF_WORD_SIZE_2:
        _state_vdp2()->shadow_regs.ktaof = (rotation_params->rp_table->kast >> 18) & 0x07;
        break;
    default:
        break;
    }
}

void
vdp2_scrn_rotation_sop_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    switch (rotation_params->rp_mode) {
    case VDP2_SCRN_RP_MODE_0:
        _state_vdp2()->shadow_regs.plsz &= 0xF3FF;
        _state_vdp2()->shadow_regs.plsz |= rotation_params->rsop_type << 10;
        break;
    case VDP2_SCRN_RP_MODE_1:
        _state_vdp2()->shadow_regs.plsz &= 0x3FFF;
        _state_vdp2()->shadow_regs.plsz |= rotation_params->rsop_type << 14;
        break;
    case VDP2_SCRN_RP_MODE_2:
        break;
    case VDP2_SCRN_RP_MODE_3:
        break;
    default:
        break;
    }
}

void
vdp2_scrn_rotation_rp_read_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    const vdp2_scrn_coeff_params_t * const coeff_params =
      &rotation_params->coeff_params;

    switch (rotation_params->rp_mode) {
    case VDP2_SCRN_RP_MODE_0:
        _state_vdp2()->shadow_regs.rprctl &= 0xFFF8;

        if (coeff_params->enable) {
            _state_vdp2()->shadow_regs.rprctl |=  coeff_params->xst_read_enable |
              (coeff_params->yst_read_enable << 1) |
              (coeff_params->kast_read_enable << 2);
        }
        break;
    case VDP2_SCRN_RP_MODE_1:
        _state_vdp2()->shadow_regs.rprctl &= 0xF8FF;

        if (coeff_params->enable) {
            _state_vdp2()->shadow_regs.rprctl |= (coeff_params->xst_read_enable << 8) |
              (coeff_params->yst_read_enable << 9) |
              (coeff_params->kast_read_enable << 10);
        }
        break;
    default:
        break;
    }
}

/* KTCTL holds parameter A's coefficient fields in bits 4 to 0 and B's in bits 12 to 8 (ST-058-R2 6.4, Coefficient
 * Table Control Register, p. 168-169): each call clears its own parameter's fields, the other's kept, before writing
 * them, so a table once enabled can be turned off and its mode changed (#729). */
void
vdp2_scrn_rotation_coeff_params_set(const vdp2_scrn_rotation_params_t *rotation_params)
{
    const vdp2_scrn_coeff_params_t * const coeff_params =
      &rotation_params->coeff_params;

    switch (rotation_params->rp_mode) {
    case VDP2_SCRN_RP_MODE_0:
        _state_vdp2()->shadow_regs.ktctl &= (uint16_t)~VDP2_FIELDS_KTCTL_FIELDS;

        if (coeff_params->enable) {
            _state_vdp2()->shadow_regs.ktctl |= (coeff_params->enable << 0) |
              (coeff_params->lncl_enable << 4) |
              (coeff_params->word_size) |
              coeff_params->usage;
        }
        break;
    case VDP2_SCRN_RP_MODE_1:
        _state_vdp2()->shadow_regs.ktctl &= (uint16_t)~(VDP2_FIELDS_KTCTL_FIELDS << VDP2_FIELDS_KTCTL_RB_SHIFT);

        if (coeff_params->enable) {
            _state_vdp2()->shadow_regs.ktctl |= (coeff_params->enable << 8) |
              (coeff_params->lncl_enable << 12) |
              (coeff_params->word_size << 8) |
              (coeff_params->usage << 8);
        }
        break;
    default:
        break;
    }
}

/* The screen-over pattern name of one rotation parameter: OVPNRA (1800B8H) for parameter A, OVPNRB (1800BAH) for
 * parameter B, bits 15-0 each (VDP2 User's Manual ST-058-R2, 4.10, "Screen-Over Pattern Name Register", p. 116, and
 * the register map). The VDP2 shows it past the display area when PLSZ's RxOVR is 01, in cell format only, as a
 * 1-word pattern name with PNCR's lowest 10 bits as its supplement ("Display-Over Pattern Name", p. 115): every bit
 * of the word is the register's, so the whole word goes in (#571). */
void
vdp2_scrn_rotation_over_pattern_set(vdp2_scrn_t scroll_screen, uint16_t pnd)
{
    assert((scroll_screen == VDP2_SCRN_RBG0_PA) || (scroll_screen == VDP2_SCRN_RBG0_PB));

    switch (scroll_screen) {
    case VDP2_SCRN_RBG0_PA:
        _state_vdp2()->shadow_regs.ovpnra = pnd;
        break;
    case VDP2_SCRN_RBG0_PB:
        _state_vdp2()->shadow_regs.ovpnrb = pnd;
        break;
    default:
        break;
    }
}
