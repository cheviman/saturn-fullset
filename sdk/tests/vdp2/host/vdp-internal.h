/**
 *    Name:         vdp-internal.h
 *    Description:  Stands in for Janus's vdp-internal.h when the VDP2 scroll screen setters are built on
 *                  the PC (vdp2_test): what vdp2_scrn_cell.c and vdp2_scrn_bitmap.c touch of the VDP
 *                  state is only the VDP2 register shadow, so VDP1's state, the SCU's DMA and the commit
 *                  tables, which bring in the SH-2's headers, are left out. vdp2_vram.c (#187) adds the
 *                  state's VRAM control and the register block's address (host/scu/map.h).
 *    Version:      0.2.0
 *    Created:      20-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_VDP_INTERNAL_H
#define VDP2_TEST_VDP_INTERNAL_H

#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include <scu/map.h>

// The fields the setters and vdp2_vram.c reach, of the same types as in Janus's struct state_vdp2: they reach
// them only by name, so the other fields' absence changes nothing they do.
struct state_vdp2 {
	vdp2_ioregs_t shadow_regs;
	vdp2_vram_ctl_t *vram_ctl;
};

// Janus's accessor, without its __always_inline: inlining is the SH-2 build's concern.
static inline struct state_vdp2 *
_state_vdp2(void)
{
	extern struct state_vdp2 __state_vdp2;

	return &__state_vdp2;
}

#endif
