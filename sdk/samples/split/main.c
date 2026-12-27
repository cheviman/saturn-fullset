/**
 *    Name:         main.c
 *    Description:  The split sample (#1097): a ground over a back, two scroll planes, with a water line that goes down and
 *                  up. Under it both planes take other palettes, the back is moved to a side and has a colour offset.
 *                  First with a frame each field, then with frames of three, and then with a status bar at the bottom,
 *                  which has neither the water nor the scroll. Between two parts the split is off for some frames.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include <janus.h>
#include <scroll_plane.h>
#include <vdp2/split.h>
#include "split.h"

#ifndef SPLIT_WHOLE
#define SPLIT_WHOLE 0
#endif

// The back screen's colour: the last word of VDP2 VRAM bank B1, where the samples keep it.
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x01FFFE)
// An 8 x 8 tile of 16 colours: a longword a row, 4 bits a dot.
#define TILE_ROWS 8
#define TILE_DOTS 8
#define DOT_BITS 4
// A map of a whole page, so nothing of it is copied while it scrolls.
#define MAP_CELLS PLANE_PAGE_CELLS
#define PALETTE_WORDS 16

// The ground's tiles: a hole, a block and the bar's.
#define GROUND_TILES 3
#define GROUND_BLOCK 1
#define GROUND_BAR 2
#define BACK_TILES 2

static uint32_t _ground_tiles[GROUND_TILES * TILE_ROWS];
static uint32_t _back_tiles[BACK_TILES * TILE_ROWS];
static plane_cell_t _ground_map[MAP_CELLS * MAP_CELLS];
static plane_cell_t _back_map[MAP_CELLS * MAP_CELLS];
static uint16_t _palettes[4][PALETTE_WORDS];

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

static void
_dot_set(uint32_t *tiles, uint32_t tile, uint32_t x, uint32_t y, uint32_t dot)
{
	tiles[(tile * TILE_ROWS) + y] |= dot << ((TILE_DOTS - 1 - x) * DOT_BITS);
}

static void
_picture_make(void)
{
	for (uint32_t y = 0; y < TILE_ROWS; y++) {
		for (uint32_t x = 0; x < TILE_DOTS; x++) {
			_dot_set(_ground_tiles, GROUND_BLOCK, x, y, 1 + ((x ^ y) & 7));
			_dot_set(_ground_tiles, GROUND_BAR, x, y, 9 + (y >> 1));
			_dot_set(_back_tiles, 0, x, y, 1 + ((x + y) & 7));
			_dot_set(_back_tiles, 1, x, y, 9 + ((x ^ y) >> 1));
		}
	}

	for (uint32_t row = 0; row < MAP_CELLS; row++) {
		for (uint32_t column = 0; column < MAP_CELLS; column++) {
			const bool block = ((row % 7) == 5) || (((column % 9) < 2) && ((row % 7) > 2));
			const uint16_t ground = (row >= SPLIT_BAR_ROW) ? GROUND_BAR : (block ? GROUND_BLOCK : 0);

			_ground_map[(row * MAP_CELLS) + column] = PLANE_CELL(ground, 0, 0);
			_back_map[(row * MAP_CELLS) + column] = PLANE_CELL(((column >> 2) + (row >> 1)) & 1, 0, 0);
		}
	}

	for (uint32_t i = 0; i < PALETTE_WORDS; i++) {
		// The ground, the back, and the two under the water
		_palettes[0][i] = RGB1555(1, 31 - i, 12 + i, 4).raw;
		_palettes[1][i] = RGB1555(1, 10 + i, 16 + (i >> 1), 31 - i).raw;
		_palettes[2][i] = RGB1555(1, 6, 10 + (i >> 1), 16 + (i >> 1)).raw;
		_palettes[3][i] = RGB1555(1, 8 + (i >> 1), 12 + (i >> 1), 24 - i).raw;
	}
}

static void
_scroll_x(vdp2_scrn_t screen, uint32_t x)
{
	vdp2_scrn_scroll_x_set(screen, FIX16(x % (MAP_CELLS * TILE_DOTS)));
}

// Under the line both planes take the water's palettes, and the back another scroll and colour offset B.
static void
_water(uint16_t line, uint32_t back_x)
{
	vdp2_split_begin(SPLIT_WHOLE ? 0 : line);
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(SPLIT_GROUND_WATER));
	vdp2_cram_offset_set(VDP2_SCRN_NBG1, VDP2_CRAM_ADDR(SPLIT_BACK_WATER));
	vdp2_scrn_coff_set(VDP2_SCRN_NBG1, VDP2_SCRN_COFF_B);
	_scroll_x(VDP2_SCRN_NBG1, back_x + SPLIT_WATER_SHIFT);
	vdp2_split_end();
}

// The bar is the ground's rows from SPLIT_BAR_ROW on, still, with the palette of over the water and no back.
static void
_bar(void)
{
	vdp2_split_begin(SPLIT_BAR_LINE);
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, VDP2_CRAM_ADDR(0));
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
	_scroll_x(VDP2_SCRN_NBG0, 0);
	// The dot of line l is the plane's l + scroll (SCYIN0, ST-058-R2 5.1)
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, FIX16((SPLIT_BAR_ROW * TILE_DOTS) - SPLIT_BAR_LINE));
	vdp2_split_end();
}

static uint32_t _frame;

// A frame: the planes' scroll, its splits, and the fields it stays. line is the water's, SPLIT_HEIGHT for none.
static void
_show(uint32_t line, bool bar, uint32_t fields)
{
	const uint32_t back_x = _frame >> 1;

	_scroll_x(VDP2_SCRN_NBG0, _frame);
	_scroll_x(VDP2_SCRN_NBG1, back_x);
	if (line < (bar ? SPLIT_BAR_LINE : SPLIT_HEIGHT)) {
		_water((uint16_t)line, back_x);
	}
	if (bar) {
		_bar();
	}

	// The frame is ready and the one before stays on the screen for its other fields
	if (fields > 1) {
		vdp2_tvmd_vblank_in_next_wait(fields - 1);
	}
	vdp2_sync();
	vdp2_sync_wait();
	_frame++;
}

// The water from the first line to the last and back.
static void
_part(uint32_t step, bool bar, uint32_t fields)
{
	const uint32_t last = SPLIT_HEIGHT - 1;

	for (uint32_t line = 0; line < last; line += step) {
		_show(line, bar, fields);
	}
	for (uint32_t moved = 0; moved < last; moved += step) {
		_show(last - moved, bar, fields);
	}
	for (uint32_t i = 0; i < SPLIT_NONE_FRAMES; i++) {
		_show(SPLIT_HEIGHT, false, 1);
	}
}

void
main(void)
{
	_picture_make();

	const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0, .colours = PLANE_BANKS_COLOURS_16,
			.tiles = _ground_tiles, .tile_count = GROUND_TILES,
			.map = _ground_map, .map_width = MAP_CELLS, .map_height = MAP_CELLS,
			.palettes = _palettes[0], .palette_count = 1,
			.priority = 3, .pn_bank = PLANE_BANKS_ANY, .cg_bank = PLANE_BANKS_ANY
		},
		{
			.screen = VDP2_SCRN_NBG1, .colours = PLANE_BANKS_COLOURS_16,
			.tiles = _back_tiles, .tile_count = BACK_TILES,
			.map = _back_map, .map_width = MAP_CELLS, .map_height = MAP_CELLS,
			.palettes = _palettes[1], .palette_count = 1,
			.priority = 2, .pn_bank = PLANE_BANKS_ANY, .cg_bank = PLANE_BANKS_ANY
		}
	};
	static plane_layer_t layer;

	plane_layer_set(&layer, planes, 2, &PLANE_LAYER_CONFIG_DEFAULT);
	// The page is the whole map from its first tile, so a plane's scroll register is the map's dot
	plane_scroll_set(&layer, VDP2_SCRN_NBG0, 0, 0);
	plane_scroll_set(&layer, VDP2_SCRN_NBG1, 0, 0);

	// The back has a colour offset in the whole picture: A, which is nothing, over the water, and B under it
	const vdp2_scrn_coff_rgb_t none = { .r = 0, .g = 0, .b = 0 };
	const vdp2_scrn_coff_rgb_t water = { .r = SPLIT_WATER_R, .g = SPLIT_WATER_G, .b = SPLIT_WATER_B };

	vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_A, &none);
	vdp2_scrn_coff_rgb_set(VDP2_SCRN_COFF_B, &water);
	vdp2_scrn_coff_set(VDP2_SCRN_NBG1, VDP2_SCRN_COFF_A);

	vdp_dma_enqueue((void *)VDP2_CRAM_ADDR(SPLIT_GROUND_WATER), _palettes[2], sizeof(_palettes[2]));
	vdp_dma_enqueue((void *)VDP2_CRAM_ADDR(SPLIT_BACK_WATER), _palettes[3], sizeof(_palettes[3]));
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		_frame = 0;
		_part(SPLIT_FAST_STEP, false, 1);
		_part(SPLIT_LONG_STEP, false, SPLIT_LONG_FIELDS);
		_part(SPLIT_FAST_STEP, true, 1);
	}
}
