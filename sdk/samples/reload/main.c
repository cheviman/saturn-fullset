/**
 *    Name:         main.c
 *    Description:  The reload sample (#28): a PNG the build converts with satasset (saturn_add_asset's RELOAD), shown as a
 *                  VDP2 bit map, and shown again each time janus reload sends it converted anew (docs/pc-link.md).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    janus reload <project> --port <port> --speed 52488
 *
 *    The program gives the server the assets that may change and asks, once a frame, whether one did. The new picture is
 *    then where the old one was in work RAM, and the program puts it in VRAM as it does with any other.
 */

#include <janus.h>
#include <scroll_plane.h>
#include "picture.h"

#define BACK_COLOR	RGB1555(1, 8, 8, 8)

// The bit map's row, in dots: the smallest VDP2 bit map that holds the picture (ST-058-R2, 4.9).
#define BITMAP_WIDTH	512
#define PICTURE_X	128
#define PICTURE_Y	64

// 26.8741 MHz, the CPU's clock at 320 dots, over 512 (docs/pc-link.md has the rates).
#define RATE		52488

// The new data waits here until all of it has come and its check is right.
#define STAGING_SIZE	(sizeof(picture) + PC_LINK_STAGING_RUN_SIZE)

static plane_layer_t _layer;
static uint8_t _staging[STAGING_SIZE] __aligned(4);

static void
_picture_put(void)
{
	volatile uint16_t * const vram = (volatile uint16_t *)plane_vram_get(&_layer, VDP2_SCRN_NBG0);

	for (uint32_t y = 0; y < PICTURE_HEIGHT; y++) {
		for (uint32_t x = 0; x < PICTURE_WIDTH; x++) {
			vram[(y * BITMAP_WIDTH) + x] = picture[(y * PICTURE_WIDTH) + x];
		}
	}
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

	static const pc_link_asset_t * const assets[] = { &picture_reload };

	const pc_link_config_t config = {
		.rate = RATE,
		.staging = { _staging, STAGING_SIZE }
	};

	plane_layer_set(&_layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	plane_scroll_set(&_layer, VDP2_SCRN_NBG0, FIX16(-PICTURE_X), FIX16(-PICTURE_Y));

	(void)pc_link_assets_set(assets, 1);
	(void)pc_link_open(&config);

	while (true) {
		pc_link_poll();

		if (pc_link_asset_changed(&picture_reload)) {
			_picture_put();
		}

		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACK_COLOR);
	vdp2_tvmd_display_set();
}
