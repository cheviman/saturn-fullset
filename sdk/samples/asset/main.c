/**
 *    Name:         main.c
 *    Description:  The asset sample (#33): a PNG the build converts with satasset (saturn_add_asset), shown as a
 *                  VDP2 bitmap. Its frame is checked against the PNG's own pixels. The bit map is a plane of the
 *                  2D layer (#122).
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>
#include "picture.h"

// The 512x256 bitmap's stride in pixels, used for row addressing.
#define BITMAP_WIDTH 512
#define BITMAP_HEIGHT 256
// The back screen, which shows through the transparent pixels: make_expected.py expects it there.
#define BACK_COLOR RGB1555(1, 8, 8, 8)
// Top-left corner of the picture within the 512x256 bitmap.
// make_expected.py uses the same place: change one, change the other.
#define PICTURE_X 128
#define PICTURE_Y 64

static plane_layer_t layer;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_32768,
			.bitmap = true,
			.picture = picture,
			.picture_width = PICTURE_WIDTH,
			.picture_height = PICTURE_HEIGHT,
			.priority = 1,
			.opaque = false,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = VDP2_VRAM_BANK_A0
		}
	};

	plane_layer_set(&layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	// Scroll so the picture's top-left dot is at the screen's (PICTURE_X, PICTURE_Y).
	plane_scroll_set(&layer, VDP2_SCRN_NBG0, FIX16(-PICTURE_X), FIX16(-PICTURE_Y));

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
