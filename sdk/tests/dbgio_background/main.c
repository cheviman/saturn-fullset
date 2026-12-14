/**
 *    Name:         main.c
 *    Description:  The program of the test of dbgio's opaque background (#445): dbgio's text over a light picture,
 *                  with the background asked for or not (scene.h), which dbgio_background.py checks dot by dot.
 *                  CMakeLists.txt gives each disc its define.
 *    Version:      0.1.1
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *                  14-12-2026 (0.1.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>

#include "scene.h"

#ifndef DBGIO_BACKGROUND_CASE
#define DBGIO_BACKGROUND_CASE	SCENE_CASE_ON
#endif

// The line of text, as dbgio_background.py has it.
#define TEXT			"LOAD  60 FIELDS  OK"

// The back screen's colour word, the last of VRAM-B1.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)

#if DBGIO_BACKGROUND_CASE != SCENE_CASE_MODE2
// A cell of 16 colours: 4 bytes a row, the left dot in the high nibble (ST-058-R2 4.3, p. 53).
#define TILE_BYTES		32
#define ROW_BYTES		4
#define CODE_A			0x11
#define CODE_B			0x22
#define PALETTE_ENTRIES		16
#define PICTURE_PRIORITY	2

static uint8_t _tile[TILE_BYTES] __aligned(4);
static plane_cell_t _map[PLANE_PAGE_CELLS * PLANE_PAGE_CELLS];
static uint16_t _palette[PALETTE_ENTRIES];
static plane_layer_t _layer;

static void
_picture_set(void)
{
	static plane_t plane;
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	for (uint32_t i = 0; i < TILE_BYTES; i++) {
		_tile[i] = ((i % ROW_BYTES) < (SCENE_STRIPE / 2)) ? CODE_A : CODE_B;
	}
	for (uint32_t i = 0; i < (PLANE_PAGE_CELLS * PLANE_PAGE_CELLS); i++) {
		_map[i] = PLANE_CELL(0, 0, 0);
	}
	_palette[CODE_A & 0xF] = RGB1555(1, SCENE_A_R, SCENE_A_G, SCENE_A_B).raw;
	_palette[CODE_B & 0xF] = RGB1555(1, SCENE_B_R, SCENE_B_G, SCENE_B_B).raw;

	plane = (plane_t){
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_16,
		.tiles = _tile,
		.tile_count = 1,
		.map = _map,
		.map_width = PLANE_PAGE_CELLS,
		.map_height = PLANE_PAGE_CELLS,
		.palettes = _palette,
		.palette_count = 1,
		.priority = PICTURE_PRIORITY,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	config.cram_first = 0;
	// One block: dbgio's colours are the last of the colour RAM (dbgio.h), which a claim to its end would take.
	config.cram_count = PLANE_CRAM_BLOCK;
	plane_layer_set(&_layer, &plane, 1, &config);
}
#endif

void
main(void)
{
#if DBGIO_BACKGROUND_CASE == SCENE_CASE_MODE2
	vdp2_cram_mode_set(VDP2_CRAM_MODE_2);
	vdp2_sync();
	vdp2_sync_wait();
#endif

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
#if DBGIO_BACKGROUND_CASE != SCENE_CASE_OFF
	dbgio_vdp2_background_set(RGB1555(1, SCENE_BG_R, SCENE_BG_G, SCENE_BG_B));
#endif
	dbgio_dev_font_load();
#if DBGIO_BACKGROUND_CASE == SCENE_CASE_CLEARED
	dbgio_vdp2_background_clear();
	dbgio_dev_font_load();
#endif

#if DBGIO_BACKGROUND_CASE != SCENE_CASE_MODE2
	_picture_set();
#endif

	// The console's cursor escape, ESC [ row ; col H, counts from 1.
	dbgio_printf("\x1b[%u;%uH" TEXT, (unsigned int)(SCENE_ROW + 1), (unsigned int)(SCENE_COL + 1));
	dbgio_printf("\x1b[%u;%uH" TEXT, (unsigned int)(SCENE_ERASED_ROW + 1), (unsigned int)(SCENE_COL + 1));
	dbgio_printf("\x1b[%u;%uH\x1b[0K", (unsigned int)(SCENE_ERASED_ROW + 1), (unsigned int)(SCENE_ERASED_COL + 1));
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
#if DBGIO_BACKGROUND_CASE == SCENE_CASE_MODE2
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, SCENE_LIGHT_R, SCENE_LIGHT_G, SCENE_LIGHT_B));
#else
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
#endif
	vdp2_tvmd_display_set();
}
