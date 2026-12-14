/**
 *    Name:         screen.c
 *    Description:  The performance meter's test of showing and hiding it (#29): a plane, sprites and colours of the
 *                  program's own, with the plane's colours in the colour RAM dbgio's text uses. A shows and hides
 *                  the meter, and sdk/tests/perf_meter.py compares the dumps before, with it and after. Built with
 *                  TEST_WITHOUT, it is the same program with no meter.
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *                  14-12-2026 (0.1.1: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <draw_list.h>
#include <perf_meter.h>
#include <scroll_plane.h>

#include "perf_meter_test.h"

#ifndef TEST_WITHOUT
#define TEST_WITHOUT		0
#endif

// Colour RAM's mode, which Janus doesn't leave at 1 as it says (#389). With 0, the last half of its 4 KB is a copy of
// the first (ST-058-R2 3.4, p. 43).
#ifndef TEST_CRAM_MODE
#define TEST_CRAM_MODE		VDP2_CRAM_MODE_1
#endif

#define TILES			16
#define CELL_DOTS		8
#define CELL_BYTES		64	// 8 bits a dot
#define MAP_CELLS		64
#define COLOURS			256
// The plane's 256 colours end colour RAM (2048 entries in mode 1 and 1024 in mode 0), and its tiles use the last 16,
// dbgio's (bytes FE0H to FFFH, #355).
#define CRAM_FIRST		(((TEST_CRAM_MODE == VDP2_CRAM_MODE_0) ? 1024 : 2048) - COLOURS)
#define FIRST_CODE		240
#define CODES			16
#define SPRITES			4
#define SPRITE_SIDE		40

static uint8_t _tiles[TILES * CELL_BYTES] __aligned(4);
static plane_cell_t _map[MAP_CELLS * MAP_CELLS];
static uint16_t _palette[COLOURS];
static plane_layer_t _layer;

static void
_plane_make(void)
{
	static plane_t plane;
	plane_layer_config_t config = PLANE_LAYER_CONFIG_DEFAULT;

	for (uint32_t t = 0; t < TILES; t++) {
		for (uint32_t i = 0; i < CELL_BYTES; i++) {
			_tiles[(t * CELL_BYTES) + i] = (uint8_t)(FIRST_CODE + (((i % CELL_DOTS) + (i / CELL_DOTS) + t) % CODES));
		}
	}
	for (uint32_t i = 0; i < (MAP_CELLS * MAP_CELLS); i++) {
		_map[i] = PLANE_CELL((i + (i / MAP_CELLS)) % TILES, 0, 0);
	}
	for (uint32_t c = 0; c < CODES; c++) {
		_palette[FIRST_CODE + c] = RGB1555(1, (2 * c) & 31, 31 - c, (5 * c) & 31).raw;
	}

	plane = (plane_t){
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_256,
		.tiles = _tiles,
		.tile_count = TILES,
		.map = _map,
		.map_width = MAP_CELLS,
		.map_height = MAP_CELLS,
		.palettes = _palette,
		.palette_count = 1,
		.priority = 2,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	config.cram_first = CRAM_FIRST;
	config.cram_count = COLOURS;
	plane_layer_set(&_layer, &plane, 1, &config);
}

static void
_sprites_draw(void)
{
	draw_list_begin(NULL);
	for (uint32_t s = 0; s < SPRITES; s++) {
		const int16_t x = (int16_t)(20 + (s * 70));
		const int16_t y = (int16_t)(30 + (s * 40));
		const draw_list_shape_t shape = {
			.kind = DRAW_LIST_SHAPE_POLYGON,
			.points = {
				INT16_VEC2_INITIALIZER(x, y),
				INT16_VEC2_INITIALIZER(x + SPRITE_SIDE, y),
				INT16_VEC2_INITIALIZER(x + SPRITE_SIDE, y + SPRITE_SIDE),
				INT16_VEC2_INITIALIZER(x, y + SPRITE_SIDE)
			},
			.color = RGB1555(1, 8 * s, 10, 31 - (8 * s)).raw
		};

		draw_list_shape_add(&shape, (uint16_t)s);
	}
	draw_list_submit();
}

void
main(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_cram_mode_set(TEST_CRAM_MODE);
	vdp1_env_default_set();

	// Sprites over the plane, and the meter's text over both.
	for (uint32_t s = 0; s < 8; s++) {
		vdp2_sprite_priority_set((vdp2_sprite_register_t)s, 5);
	}

	draw_list_init();
	input_init();

#if !TEST_WITHOUT
	const perf_meter_config_t config = {
		.buttons = INPUT_A,
		.row = TEST_SCREEN_ROW
	};

	perf_meter_init(&config);
#endif

	_plane_make();
	vdp2_tvmd_display_set();

	while (true) {
		input_update();
		_sprites_draw();
		vdp1_sync();
		vdp2_sync();
		vdp1_sync_wait();
		vdp2_sync_wait();
#if !TEST_WITHOUT
		perf_meter_update();
#endif
	}
}
