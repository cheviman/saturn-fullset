/**
 *    Name:         update.c
 *    Description:  What plane_map_update costs (#1143) on a port's plane: 640 x 448 dots, a map of 88 x 60 cells of
 *                  256 colours, a tile set of 5280 cells the program writes, two-word names in VRAM-B1 with the bank
 *                  given to the CPU, scrolled to where part of the map is in the window twice. It times with the FRT
 *                  (the CPU's clock / 32) boxes of 4 x 2 cells whose palette it changed, written with plane_map_update
 *                  during the display, one call a box: a box the window holds once, one it holds twice, four times,
 *                  and a walk over the whole map. The control is the loop a port writes by hand for the same names,
 *                  which writes one copy and reads no map. After each batch the names of the window are checked against
 *                  the map. The lines go out over the SCI; update.py reads them.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <scroll_plane.h>

#define MAP_WIDTH	88
#define MAP_HEIGHT	60
#define TILES		(MAP_WIDTH * MAP_HEIGHT)
#define PALETTES	8
// The box a port changes, and how many calls a batch times.
#define BOX_WIDTH	4
#define BOX_HEIGHT	2
#define CALLS		200
// The scroll: the window's first tile is (114, -13), so map columns 26 to 65 are in it twice and rows 47 to 50 too.
#define SCROLL_X	1100
#define SCROLL_Y	(-77)
// The FRT counts the CPU's clock / 32.
#define FRT_CYCLES	32
// The cells are 64 bytes of 8 bits a dot: a character number in 20H bytes, two a cell.
#define CHARS_A_CELL	2
// Two-word names: the palette number in bits 22-16, a 256-colour palette i being i << 4 (scroll_plane.h).
#define NAME_PALETTE	20
#define PAGE_CELLS	64
#define WINDOW_WIDE	(PAGE_CELLS * 2)

static plane_cell_t _map[TILES];
static uint16_t _palettes[PALETTES * 256];
static plane_layer_t _layer;

static const plane_t _plane = {
	.screen = VDP2_SCRN_NBG0,
	.colours = PLANE_BANKS_COLOURS_256,
	.tiles = NULL,
	.tile_count = TILES,
	.map = _map,
	.map_width = MAP_WIDTH,
	.map_height = MAP_HEIGHT,
	.palettes = _palettes,
	.palette_count = PALETTES,
	.priority = 6,
	.pn_bank = 3,
	.cg_bank = 0
};

// The names the window must hold, from the map alone: the words that differ.
static uint32_t
_wrong(void)
{
	const plane_state_t * const state = &_layer.nbg[0];
	const volatile uint32_t * const names = (const volatile uint32_t *)VDP2_VRAM_ADDR(0, state->pn_vram);
	uint32_t wrong = 0;

	for (uint32_t row = 0; row < PAGE_CELLS; row++) {
		const int32_t y = state->window_y + (int32_t)row;
		const uint32_t map_y = (uint32_t)(((y % MAP_HEIGHT) + MAP_HEIGHT) % MAP_HEIGHT);
		const uint32_t page_y = (uint32_t)y % PAGE_CELLS;

		for (uint32_t column = 0; column < WINDOW_WIDE; column++) {
			const int32_t x = state->window_x + (int32_t)column;
			const uint32_t map_x = (uint32_t)(((x % MAP_WIDTH) + MAP_WIDTH) % MAP_WIDTH);
			const uint32_t page_x = (uint32_t)x % WINDOW_WIDE;
			const plane_cell_t cell = _map[(map_y * MAP_WIDTH) + map_x];
			const uint32_t name = ((uint32_t)PLANE_CELL_PALETTE(cell) << NAME_PALETTE) |
			    (((uint32_t)state->first_char + (PLANE_CELL_TILE(cell) * CHARS_A_CELL)) & 0x7FFF);
			const uint32_t at = ((page_x / PAGE_CELLS) * PAGE_CELLS * PAGE_CELLS) + (page_y * PAGE_CELLS) +
			    (page_x % PAGE_CELLS);

			wrong += (names[at] != name) ? 1 : 0;
		}
	}
	return wrong;
}

static void
_box_change(uint32_t column, uint32_t row)
{
	for (uint32_t y = row; y < (row + BOX_HEIGHT); y++) {
		for (uint32_t x = column; x < (column + BOX_WIDTH); x++) {
			plane_cell_t * const cell = &_map[(y * MAP_WIDTH) + x];

			*cell = PLANE_CELL(PLANE_CELL_TILE(*cell), (PLANE_CELL_PALETTE(*cell) + 1) % PALETTES, 0);
		}
	}
}

// The control: what a port does by hand for a box, the names of its cells worked out from their place in the map, one
// copy, at the plane's tile of the box.
static void __noinline
_hand_write(uint32_t column, uint32_t row, uint32_t palette)
{
	const plane_state_t * const state = &_layer.nbg[0];
	volatile uint32_t *name = (volatile uint32_t *)VDP2_VRAM_ADDR(0, state->pn_vram) +
	    (((column >> 6) & 1) * PAGE_CELLS * PAGE_CELLS) + ((row & 63) * PAGE_CELLS) + (column & 63);
	uint32_t number = state->first_char + (((row * MAP_WIDTH) + column) * CHARS_A_CELL);
	const uint32_t light = palette << NAME_PALETTE;

	for (uint32_t line = BOX_HEIGHT; line != 0; line--) {
		name[0] = (number + 0) | light;
		name[1] = (number + 2) | light;
		name[2] = (number + 4) | light;
		name[3] = (number + 6) | light;
		number += MAP_WIDTH * CHARS_A_CELL;
		name += PAGE_CELLS;
	}
}

// The box of call i: a fixed one, or the walk's over the map.
static void
_box_of(int32_t fixed_column, int32_t fixed_row, uint32_t i, uint32_t *column, uint32_t *row)
{
	if (fixed_column >= 0) {
		*column = (uint32_t)fixed_column;
		*row = (uint32_t)fixed_row;
		return;
	}
	*column = (i * 36) % (MAP_WIDTH - BOX_WIDTH + 1);
	*row = (i * 14) % (MAP_HEIGHT - BOX_HEIGHT + 1);
}

static void
_time(const char *what, int32_t fixed_column, int32_t fixed_row)
{
	static uint32_t column[CALLS];
	static uint32_t row[CALLS];

	for (uint32_t i = 0; i < CALLS; i++) {
		_box_of(fixed_column, fixed_row, i, &column[i], &row[i]);
		_box_change(column[i], row[i]);
	}
	vdp2_sync();
	vdp2_sync_wait();

	uint16_t start = cpu_frt_count_get();

	for (uint32_t i = 0; i < CALLS; i++) {
		plane_map_update(&_layer, VDP2_SCRN_NBG0, (uint16_t)column[i], (uint16_t)row[i], BOX_WIDTH, BOX_HEIGHT);
	}
	const uint16_t layer = (uint16_t)(cpu_frt_count_get() - start);
	const uint32_t wrong = _wrong();

	vdp2_sync();
	vdp2_sync_wait();
	start = cpu_frt_count_get();
	for (uint32_t i = 0; i < CALLS; i++) {
		_hand_write(column[i], row[i], 1);
	}
	const uint16_t hand = (uint16_t)(cpu_frt_count_get() - start);

	// The hand's writes go to plane tiles the map puts other cells at: the whole window is written again.
	plane_map_update(&_layer, VDP2_SCRN_NBG0, 0, 0, MAP_WIDTH, MAP_HEIGHT);
	printf("update %s cycles %lu hand %lu wrong %lu\n", what, (unsigned long)(((uint32_t)layer * FRT_CYCLES) / CALLS),
	    (unsigned long)(((uint32_t)hand * FRT_CYCLES) / CALLS), (unsigned long)wrong);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_DOUBLE, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

int
main(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	for (uint32_t i = 0; i < TILES; i++) {
		_map[i] = PLANE_CELL(i, i % PALETTES, 0);
	}
	const plane_layer_config_t config = {
		.cram_first = 0,
		.cram_count = 2048,
		.reserved = { 0, 0, 0, 0x4000 },
		.cpu_banks = 1U << 3,
		.lines_bank = 3
	};

	plane_layer_set(&_layer, &_plane, 1, &config);
	plane_scroll_set(&_layer, VDP2_SCRN_NBG0, fix16_int32_from(SCROLL_X), fix16_int32_from(SCROLL_Y));
	printf("update pages %u margin %u names %lu\n", (unsigned)_layer.nbg[0].pages, (unsigned)_layer.nbg[0].margin_x,
	    (unsigned long)_layer.nbg[0].pn_vram);

	_time("once", 70, 10);
	_time("twice", 40, 10);
	_time("four", 40, 48);
	_time("walk", -1, -1);
	printf("update end\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
