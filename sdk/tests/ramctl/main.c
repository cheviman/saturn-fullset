/**
 *    Name:         main.c
 *    Description:  The RAMCTL test's program (#389): a program that never sets its colour RAM mode, so the dump
 *                  holds RAMCTL as Janus's start leaves it; ramctl.py reads it. The control sets mode 0 itself.
 *    Version:      0.1.1
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *                  14-12-2026 (0.1.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// hello's back screen, for a person looking at the frame: ramctl.py reads the register, not the picture.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

#ifndef RAMCTL_CONTROL
#define RAMCTL_CONTROL		0
#endif

// The control's mode: 0, the one Janus's start left before #389 (RAMCTL CRMD, ST-058-R2 p. 45).
#define CONTROL_CRAM_MODE	VDP2_CRAM_MODE_0

void
main(void)
{
#if RAMCTL_CONTROL
	vdp2_cram_mode_set(CONTROL_CRAM_MODE);
#endif

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
