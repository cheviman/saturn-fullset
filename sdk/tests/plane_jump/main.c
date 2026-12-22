/**
 *    Name:         main.c
 *    Description:  How many pattern names plane_scroll_set writes for a jump of the scroll, and whether the page is
 *                  the right one after it (#861). For each jump the page is filled with a mark no pattern name of the
 *                  map has, and what isn't the mark after the call was written; then the same jump from a page as
 *                  the library left it is compared with the page of a plane that walked there a few tiles at a time,
 *                  which never jumps. The lines go out over the SCI; plane_jump.py works the counts out apart.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <scroll_plane.h>

// plane_jump.py names the same sizes. The map's sides: one the page's own (64 cells), one that shares only part of
// it, so the page and the map repeat together after 192 cells.
#define MAP_WIDTH	64
#define MAP_HEIGHT	48
#define PAGE_CELLS	64
#define PAGE_ENTRIES	(PAGE_CELLS * PAGE_CELLS)
#define TILES		8
#define CELL_DOTS	8
// A walk's step, in cells: under a page's side, so each step writes only what enters.
#define WALK_CELLS	20
// Tile 32,767 isn't there: no pattern name of the map is all ones.
#define MARK		0xFFFFU

typedef struct {
	const char *name;
	int32_t x;
	int32_t y;
} jump_t;

// Cells, from START.
#define START_X		5
#define START_Y		7
static const jump_t _jumps[] = {
	{ "tile", 1, 0 },
	{ "map_across", 64, 0 },
	{ "map_across_back", -64, 0 },
	{ "maps_across_and_tile", 193, 0 },
	{ "map_across_less_tile", 63, 0 },
	{ "periods_across_less_two", 126, 0 },
	{ "period_down", 0, 192 },
	{ "period_down_back_and_tile", 0, -193 },
	{ "both", 128, 384 },
	{ "both_and_tile", -65, 193 },
	{ "map_down", 0, 48 },
	{ "half_period_down", 0, 96 },
	{ "map_across_half_down", 64, 96 }
};

static uint32_t _tiles[TILES * 8];
static plane_cell_t _map[MAP_WIDTH * MAP_HEIGHT];
static uint16_t _palette[16];
static plane_layer_t _layer;
static uint16_t _walked[PAGE_ENTRIES * 2];

static const plane_t _plane = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_16,
	.tiles = _tiles,
	.tile_count = TILES,
	.map = _map,
	.map_width = MAP_WIDTH,
	.map_height = MAP_HEIGHT,
	.palettes = _palette,
	.palette_count = 1,
	.priority = 1,
	.pn_bank = PLANE_BANKS_ANY,
	.cg_bank = PLANE_BANKS_ANY
};

static volatile uint16_t *
_page(void)
{
	return (volatile uint16_t *)VDP2_VRAM_ADDR(0, _layer.nbg[0].pn_vram);
}

static uint32_t
_page_halves(void)
{
	return PAGE_ENTRIES * (_layer.nbg[0].two_words ? 2 : 1);
}

static void
_scroll(int32_t x, int32_t y)
{
	plane_scroll_set(&_layer, VDP2_SCRN_NBG0, fix16_int32_from(x * CELL_DOTS), fix16_int32_from(y * CELL_DOTS));
}

static int32_t
_toward(int32_t at, int32_t to)
{
	if (at < to) {
		return ((to - at) < WALK_CELLS) ? to : (at + WALK_CELLS);
	}

	return ((at - to) < WALK_CELLS) ? to : (at - WALK_CELLS);
}

static void
_start(void)
{
	plane_layer_set(&_layer, &_plane, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	_scroll(START_X, START_Y);
}

int
main(void)
{
	// Every cell another tile and flip than its neighbours, and the two halves of the map across and down other
	// than each other, so a page off by a tile, or by half a period, differs.
	for (uint32_t y = 0; y < MAP_HEIGHT; y++) {
		for (uint32_t x = 0; x < MAP_WIDTH; x++) {
			const uint32_t mix = (x * 7) + (y * 13) + ((x * y) >> 3) + (x >> 4) + (y >> 3);

			_map[(y * MAP_WIDTH) + x] = PLANE_CELL(mix % TILES, 0,
			    (((mix >> 3) & 1) ? PLANE_FLIP_H : 0) | (((mix >> 4) & 1) ? PLANE_FLIP_V : 0));
		}
	}

	// The CPU writes the page with the display off, so no access waits for its timing (ST-058-R2 p. 35).
	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < (sizeof(_jumps) / sizeof(_jumps[0])); i++) {
		const int32_t to_x = START_X + _jumps[i].x;
		const int32_t to_y = START_Y + _jumps[i].y;

		_start();
		const uint32_t halves = _page_halves();
		const uint32_t entry = halves / PAGE_ENTRIES;
		volatile uint16_t * const page = _page();

		for (uint32_t k = 0; k < halves; k++) {
			page[k] = MARK;
		}
		_scroll(to_x, to_y);
		uint32_t wrote = 0;

		for (uint32_t k = 0; k < halves; k += entry) {
			wrote += (page[k] != MARK) ? 1 : 0;
		}

		_start();
		for (int32_t x = START_X, y = START_Y; (x != to_x) || (y != to_y);) {
			x = _toward(x, to_x);
			y = _toward(y, to_y);
			_scroll(x, y);
		}
		for (uint32_t k = 0; k < halves; k++) {
			_walked[k] = page[k];
		}
		_start();
		_scroll(to_x, to_y);
		uint32_t differ = 0;

		for (uint32_t k = 0; k < halves; k++) {
			differ += (page[k] != _walked[k]) ? 1 : 0;
		}

		printf("jump %s %ld %ld wrote %lu differ %lu\n", _jumps[i].name, (long)_jumps[i].x, (long)_jumps[i].y,
		    (unsigned long)wrote, (unsigned long)differ);
	}
	printf("jump end\n");

	while (true) {
	}
}
