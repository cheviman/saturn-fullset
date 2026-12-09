/**
 *    Name:         vdp2_scrn_fields.c
 *    Description:  A scroll screen's fields written alone in the shadow from values as the manual codes them
 *                  (vdp2/scrn_fields.h, #613)
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each call reads the field's place from vdp2/fields.h and writes it through the register-level calls of
 *    vdp2/map.h (vdp2_regs.c), so the PC builds it beside the shadow alone (sdk/tests/sgl_registers.py,
 *    sdk/tests/vdp2).
 */

#include <assert.h>

#include <vdp2/fields.h>
#include <vdp2/map.h>
#include <vdp2/scrn_fields.h>

#include "vdp-internal.h"

/* The screens CHCTLA and CHCTLB hold, numbered as vdp2/fields.h numbers them. //ok, 09-12-2026 */
static uint32_t
_char_screen(vdp2_scrn_t scroll_screen)
{
    switch (scroll_screen) {
    case VDP2_SCRN_NBG0:
        return 0;
    case VDP2_SCRN_NBG1:
        return 1;
    case VDP2_SCRN_NBG2:
        return 2;
    case VDP2_SCRN_NBG3:
        return 3;
    case VDP2_SCRN_RBG0:
        return VDP2_FIELDS_SCREEN_RBG0;
    default:
        assert(!"vdp2_scrn_char_control_set: CHCTLA and CHCTLB hold NBG0 to NBG3 and RBG0 (ST-058-R2 4.5, p. 60)");
        return 0;
    }
}

void
vdp2_scrn_char_control_set(vdp2_scrn_t scroll_screen, uint32_t control)
{
    const uint32_t screen = _char_screen(scroll_screen);
    uint16_t field;
    const uint16_t value = vdp2_fields_char_control(screen, control, &field);

    vdp2_regs_bits_set(vdp2_fields_char_control_in_b(screen) ? CHCTLB : CHCTLA, field, value);
}
