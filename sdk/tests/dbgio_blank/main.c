/**
 *    Name:         main.c
 *    Description:  dbgio started on a VDP2 device, over a VRAM-B1 whose start holds a plane's dots, and nothing printed
 *                  (#1110): the frame must be the back screen alone. dbgio's page of pattern names went to VRAM at the
 *                  first flush, and until then a name of 0 there was the character at VRAM-B1's start.
 *                  CMakeLists.txt gives each disc its defines; dbgio_blank.py judges the frame.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// The device: 1 for DBGIO_DEV_VDP2_ASYNC, 0 for DBGIO_DEV_VDP2.
#ifndef DBGIO_BLANK_ASYNC
#define DBGIO_BLANK_ASYNC	0
#endif

// 1 for the control, which prints a word: the frame must have its dots.
#ifndef DBGIO_BLANK_TEXT
#define DBGIO_BLANK_TEXT	0
#endif

// 1 for a screen of 448 lines (double-density interlace), where the page's rows below the 32nd show too.
#ifndef DBGIO_BLANK_TALL
#define DBGIO_BLANK_TALL	0
#endif

// The back screen's colour word, the last of VRAM-B1.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)

// A plane's data at VRAM-B1's start, where a name of 0 points: dots of colour 1, in 16 colours or in 256.
#define PLANE_VRAM		VDP2_VRAM_ADDR(3, 0x00000)
#define PLANE_BYTES		0x2000
#define PLANE_DOTS		0x11111111

void
main(void)
{
	volatile uint32_t * const plane = (volatile uint32_t *)PLANE_VRAM;

	for (uint32_t i = 0; i < (PLANE_BYTES / sizeof(*plane)); i++) {
		plane[i] = PLANE_DOTS;
	}

	dbgio_init();
	dbgio_dev_default_init(DBGIO_BLANK_ASYNC ? DBGIO_DEV_VDP2_ASYNC : DBGIO_DEV_VDP2);
	dbgio_dev_font_load();
#if DBGIO_BLANK_TEXT
	dbgio_printf("SHOWN");
	dbgio_flush();
#endif
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(DBGIO_BLANK_TALL ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 16));
	vdp2_tvmd_display_set();
}
