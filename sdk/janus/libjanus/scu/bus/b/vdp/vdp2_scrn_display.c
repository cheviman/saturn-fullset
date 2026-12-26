/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <cpu/intc.h>

#include <vdp2/fields.h>
#include <vdp2/scrn.h>
#include <vdp2/tvmd.h>

#include "vdp-internal.h"

vdp2_scrn_disp_t
vdp2_scrn_display_get(void)
{
    return _state_vdp2()->shadow_regs.bgon;
}

void
vdp2_scrn_display_set(vdp2_scrn_disp_t disp_mask)
{
    _state_vdp2()->shadow_regs.bgon = disp_mask;
}

void
vdp2_scrn_external_set(bool enable, vdp2_scrn_ccc_t ccc, vdp2_scrn_external_area_t area)
{
    /* Masked: the pads' read of a Stunner writes EXLTEN from the V-blank-in handler */
    const uint32_t sr_mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);

    uint16_t exten;
    exten = __vdp2_exten & ~(VDP2_EXTEN_DASEL | VDP2_EXTEN_EXBGEN);

    if (enable) {
        assert(ccc != VDP2_SCRN_CCC_RGB_32768);

        /* N1CHCN's 11B, NBG1's 32,768 colours, is the external screen's 16,770,000 (ST-058-R2, 4.5) */
        const uint16_t chcn = (ccc == VDP2_SCRN_CCC_RGB_16770000) ? VDP2_SCRN_CCC_RGB_32768 : ccc;

        _state_vdp2()->shadow_regs.chctla &=
          ~((VDP2_FIELDS_CHCTLA_N1CHCN_MASK << VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT) | VDP2_FIELDS_CHCTLA_N1BMEN);
        _state_vdp2()->shadow_regs.chctla |= chcn << VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT;

        exten |= VDP2_EXTEN_EXBGEN;

        if (area == VDP2_SCRN_EXTERNAL_AREA_STANDARD) {
            exten |= VDP2_EXTEN_DASEL;
        }
    }

    __vdp2_exten = exten;

    _state_vdp2()->shadow_regs.exten = exten;

    cpu_intc_mask_set(sr_mask);
}
