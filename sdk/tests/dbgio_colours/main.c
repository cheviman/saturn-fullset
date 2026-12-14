/**
 *    Name:         main.c
 *    Description:  The dbgio colours test's program (#355): sets its colour RAM mode, leaves NBG3's colour RAM
 *                  address offset where a plane had it, and prints dbgio's text; or puts a plane's palette over
 *                  dbgio's colours, after dbgio or before it. dbgio_colours.py reads registers, colour RAM, the
 *                  page and the frame.
 *    Version:      0.1.1
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *                  14-12-2026 (0.1.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>

#include "scene.h"

// hello's back screen, for a person looking at the frame.
#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

#ifndef DBGIO_COLOURS_MODE
#define DBGIO_COLOURS_MODE	VDP2_CRAM_MODE_1
#endif

#ifndef DBGIO_COLOURS_CASE
#define DBGIO_COLOURS_CASE	SCENE_CASE_TEXT
#endif

// The text: letters and digits, so most of the font's colours are on the screen.
#define TEXT			"dbgio colours 0123 ABCD"

// A 256-entry block of colour RAM: 200H bytes in modes 0 and 1, 400H in mode 2 (Figure 3.10, p. 44; p. 217).
#define CRAM_BLOCK_BYTES	0x200
#define CRAM_BLOCK_BYTES_RGB888	0x400

// The assert discs' plane on NBG0: one 8x8 tile of 256 colours, 8 bits a dot, and a 64x64 map of it.
#define TILE_BYTES		64
#define MAP_CELLS		64
#define PLANE_PRIORITY		2

static uint8_t _tile[TILE_BYTES] __aligned(4);
static plane_cell_t _map[MAP_CELLS * MAP_CELLS];
static uint16_t _palette[SCENE_PLANE_CRAM_COUNT];
static plane_layer_t _layer;

static vdp2_cram_t
_cram_block(uint32_t block)
{
	const uint32_t bytes = (DBGIO_COLOURS_MODE == VDP2_CRAM_MODE_2) ? CRAM_BLOCK_BYTES_RGB888 : CRAM_BLOCK_BYTES;

	return (vdp2_cram_t)VDP2_CRAM_ADDR(0) + (block * bytes);
}

#if (DBGIO_COLOURS_CASE == SCENE_CASE_PLANES_AFTER) || (DBGIO_COLOURS_CASE == SCENE_CASE_DBGIO_AFTER)
static void
_plane_set(void)
{
	static plane_t plane;
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	for (uint32_t i = 0; i < TILE_BYTES; i++) {
		_tile[i] = (uint8_t)i;
	}
	for (uint32_t i = 0; i < (MAP_CELLS * MAP_CELLS); i++) {
		_map[i] = PLANE_CELL(0, 0, 0);
	}
	for (uint32_t c = 0; c < SCENE_PLANE_CRAM_COUNT; c++) {
		_palette[c] = RGB1555(1, c & 31, (c >> 3) & 31, 31 - (c & 31)).raw;
	}

	plane = (plane_t){
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_256,
		.tiles = _tile,
		.tile_count = 1,
		.map = _map,
		.map_width = MAP_CELLS,
		.map_height = MAP_CELLS,
		.palettes = _palette,
		.palette_count = 1,
		.priority = PLANE_PRIORITY,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	config.cram_first = SCENE_PLANE_CRAM_FIRST;
	config.cram_count = SCENE_PLANE_CRAM_COUNT;
	plane_layer_set(&_layer, &plane, 1, &config);
}
#endif

void
main(void)
{
	vdp2_cram_mode_set(DBGIO_COLOURS_MODE);

#if DBGIO_COLOURS_CASE == SCENE_CASE_DBGIO_AFTER
	_plane_set();
#elif DBGIO_COLOURS_CASE != SCENE_CASE_PLANES_AFTER
	// What a plane on NBG3 leaves behind once the program has turned it off: its colour RAM address offset.
	vdp2_cram_offset_set(VDP2_SCRN_NBG3, _cram_block(SCENE_PLANE_OFFSET_BLOCK));
#endif
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();

#if DBGIO_COLOURS_CASE == SCENE_CASE_PLANES_AFTER
	_plane_set();
#endif

	dbgio_printf("\x1b[%u;1H%s", (unsigned int)(SCENE_TEXT_ROW + 1), TEXT);
	dbgio_flush();

#if DBGIO_COLOURS_CASE == SCENE_CASE_CONTROL
	vdp2_cram_offset_set(VDP2_SCRN_NBG3, _cram_block(SCENE_PLANE_OFFSET_BLOCK));
#endif

	vdp2_sync();
	vdp2_sync_wait();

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
