/**
 *    Name:         layer.c
 *    Description:  Two planes of the 2D layer over one tile set (#1067): the scene of main.c through plane_layer_set, with
 *                  NBG1's plane saying NBG0's tiles are its own (plane_t.cg_shared). planes_shared.py checks the cycle
 *                  patterns, the tiles in VRAM and the frame. PLANES_LAYER_CASE names the others: a set that ends in
 *                  the middle of a bank, with the planes' names after it and NBG1 over a part of it, and two controls
 *                  that must stop on an assert, a set each and a set shared with a later plane.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>

#include "scene.h"

#define CASE_WHOLE		0
#define CASE_TAIL		1
// The same planes with a set each: 512 KB of tiles.
#define CASE_APART		2
// NBG0's plane says NBG1's tiles, which is the later one.
#define CASE_LATER		3
#ifndef PLANES_LAYER_CASE
#define PLANES_LAYER_CASE	CASE_WHOLE
#endif

#if PLANES_LAYER_CASE == CASE_TAIL
#define TILES_NBG0		SCENE_TAIL_TILES
#define TILES_NBG1		SCENE_TAIL_TILES_NBG1
#else
#define TILES_NBG0		SCENE_TILES
#define TILES_NBG1		SCENE_TILES
#endif

// The page is 32 x 32 tiles of 16x16 dots (Table 4.4, p. 64), and the map fills it.
#define MAP_TILES		32
// A tile is four cells of 8x8 dots, a byte a dot, top left, top right, bottom left, bottom right (Figure 4.7, p. 59).
#define TILE_CELLS		4
#define CELL_DOTS		8
#define TILE_BYTES		(TILE_CELLS * CELL_DOTS * CELL_DOTS)
#define COLOURS			256

// The back screen's word: the last of VRAM-B1, in the bytes the layer keeps.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x1FFFE)

static uint8_t _tiles[TILES_NBG0 * TILE_BYTES] __aligned(4);
static plane_cell_t _maps[2][MAP_TILES * MAP_TILES];
static uint16_t _palette[COLOURS];
static plane_layer_t _layer;

static void
_tiles_make(void)
{
	uint8_t *dot = &_tiles[TILE_BYTES];

	// Tile 0 is the transparent code, as the program's memory starts.
	for (uint32_t t = 1; t < TILES_NBG0; t++) {
		for (uint32_t c = 0; c < TILE_CELLS; c++) {
			const uint32_t left = (c & 1) * CELL_DOTS;
			const uint32_t top = (c >> 1) * CELL_DOTS;

			for (uint32_t d = 0; d < CELL_DOTS * CELL_DOTS; d++) {
				const uint32_t x = left + (d % CELL_DOTS);
				const uint32_t y = top + (d / CELL_DOTS);

				*dot++ = (uint8_t)(1 + (t * SCENE_CODE_T + x * SCENE_CODE_X + y * SCENE_CODE_Y) % SCENE_CODES);
			}
		}
	}
}

static void
_maps_make(void)
{
	for (uint32_t i = 0; i < MAP_TILES * MAP_TILES; i++) {
		const uint32_t x = i % MAP_TILES;
		const uint32_t y = i / MAP_TILES;

		_maps[0][i] = (((x + y) & 1) != 0) ? 0 : PLANE_CELL(1 + (x * SCENE_NBG0_X + y * SCENE_NBG0_Y +
		    SCENE_NBG0_FIRST) % (TILES_NBG0 - 1), 0, 0);
		_maps[1][i] = PLANE_CELL(1 + (x * SCENE_NBG1_X + y * SCENE_NBG1_Y + SCENE_NBG1_FIRST) % (TILES_NBG1 - 1),
		    0, 0);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static plane_t planes[2];

	for (uint32_t c = 0; c < COLOURS; c++) {
		_palette[c] = RGB1555(1, c % 32, (c * SCENE_GREEN_NUM / SCENE_GREEN_DEN) % 32, 31 - (c / SCENE_BLUE_DEN)).raw;
	}
	_tiles_make();
	_maps_make();
	planes[0] = (plane_t){
		.screen = VDP2_SCRN_NBG0,
		.colours = PLANE_BANKS_COLOURS_256,
		.tiles = _tiles,
		.tile_count = TILES_NBG0,
		.big = true,
		.map = _maps[0],
		.map_width = MAP_TILES,
		.map_height = MAP_TILES,
		.palettes = _palette,
		.palette_count = 1,
		.priority = 2,
		.pn_bank = PLANE_BANKS_ANY,
		.cg_bank = PLANE_BANKS_ANY
	};
	planes[1] = planes[0];
	planes[1].screen = VDP2_SCRN_NBG1;
	planes[1].map = _maps[1];
	planes[1].priority = 1;
	planes[1].tile_count = TILES_NBG1;
#if PLANES_LAYER_CASE == CASE_LATER
	planes[0].cg_shared = PLANE_BANKS_CG_SHARED(1);
#elif PLANES_LAYER_CASE != CASE_APART
	planes[1].cg_shared = PLANE_BANKS_CG_SHARED(0);
	planes[1].tiles = NULL;
#endif
	plane_layer_set(&_layer, planes, 2, &PLANE_LAYER_CONFIG_DEFAULT);
	assert(plane_vram_get(&_layer, VDP2_SCRN_NBG0) == plane_vram_get(&_layer, VDP2_SCRN_NBG1));
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
