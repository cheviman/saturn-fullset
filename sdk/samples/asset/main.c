/**
 *    Name:         main.c
 *    Description:  The asset sample (#33): a PNG the build converts with satasset (saturn_add_asset), shown as a
 *                  VDP2 bitmap. Its frame is checked against the PNG's own pixels.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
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
	vdp2_scrn_bitmap_format_t nbg0 = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_RGB_32768,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = 0,
		.bitmap_base = VDP2_VRAM_ADDR(0, 0x00000)
	};
	vdp2_scrn_bitmap_format_set(&nbg0);

	//? This sample's frame is checked in htmlsaturn and not yet on the console, so the cycle
	//   pattern is unproven on hardware.
	// NBG0 reads its bitmap from banks A0 and A1; the other slots are no access.
	vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

	vdp2_vram_cycp_bank_t cycp_a1 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_a1);

	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
	// DISPTP, not DISP: VDP2_SCRN_DISP_NBG0 (0x0101) also sets BGON's N0TPON, which turns the
	// transparent code off and draws the cleared pixels black instead of letting the back screen through.
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);

	// Clear the bitmap to 0 so the back screen shows through transparent pixels.
	volatile uint32_t *bitmap_base = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0x00000);
	for (uint32_t i = 0; i < (BITMAP_WIDTH * BITMAP_HEIGHT) / 2; i++) {
		bitmap_base[i] = 0;
	}

	// Copy the picture into the bitmap, row by row.
	for (uint32_t y = 0; y < PICTURE_HEIGHT; y++) {
		volatile uint16_t *dst = (volatile uint16_t *)(VDP2_VRAM_ADDR(0, 0x00000) + ((PICTURE_Y + y) * BITMAP_WIDTH + PICTURE_X) * 2);
		for (uint32_t x = 0; x < PICTURE_WIDTH; x++) {
			dst[x] = picture[y * PICTURE_WIDTH + x];
		}
	}

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
