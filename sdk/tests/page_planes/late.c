/**
 *    Name:         late.c
 *    Description:  The screens of page_plane.h with registers that go with a list (#1189): draw_list.h's frames' region
 *                  in the automatic interval (#1182), so the registers of a step are sent one V blank after the one
 *                  vdp2_sync_wait() returns at. Each field, after that return and once the display has begun, the
 *                  program writes the next step into the spare copy (NBG0's colour), a line table (where NBG1's
 *                  vertical bar is) and a column table (where its horizontal bar is), and submits a list with a
 *                  rectangle of the step's colour. PAGE_LATE_COPIES, _LINES and _COLUMNS are the places of each, 3; a
 *                  control gives one of them 2, and then writes what is still on the screen.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <janus.h>
#include <draw_list.h>
#include <page_plane.h>

#include "late.h"

#ifndef PAGE_LATE_COPIES
#define PAGE_LATE_COPIES	3
#endif
#ifndef PAGE_LATE_LINES
#define PAGE_LATE_LINES		3
#endif
#ifndef PAGE_LATE_COLUMNS
#define PAGE_LATE_COLUMNS	3
#endif

#define SPRITE_PRIORITY		6
#define LIST_TABLES		(DRAW_LIST_PREAMBLE_COUNT + 1 + DRAW_LIST_END_COUNT)

// The characters of each copy: 0 blank, 1 to SCENE_COLOURS solid of their code, and one for each bar.
#define CHAR_VERTICAL		(SCENE_COLOURS + 1)
#define CHAR_HORIZONTAL		(SCENE_COLOURS + 2)
#define CHARS			(SCENE_COLOURS + 3)
// A plane of one 64 x 64 page wraps at 512 dots.
#define PLANE_DOTS		512
// NBG1's palette, and where a name has it (Figure 4.9, ST-058-R2 p. 69).
#define NAME_PALETTE_1		(1UL << 16)

#define RESULT_MAGIC		0
#define RESULT_STEPS		1
#define RESULT_FIELDS		2

static page_plane_t _planes;

static const page_plane_layout_t _layout = {
	.copies = PAGE_LATE_COPIES,
	.char_bytes = CHARS * 0x20,
	.pages = 2,
	.cg_bank = VDP2_VRAM_BANK_A0,
	.pn_bank = VDP2_VRAM_BANK_B0,
	.tables_bank = VDP2_VRAM_BANK_B1,
	// The back screen's word, B1's last.
	.reserved = { 0, 0, 0, 4 },
	.cpu_banks = 0x0F,
	.column_tables = PAGE_LATE_COLUMNS,
	.nbg = {
		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 2, .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		    .map = { 0, 0, 0, 0 } },
		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 3, .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		    .map = { 1, 1, 1, 1 }, .lines = VDP2_SCRN_LS_TYPE_HORZ, .line_interval = 1,
		    .line_tables = PAGE_LATE_LINES, .columns = true }
	}
};

// The sprite's colours; page_plane_late.py has them and the palettes' too.
static const rgb1555_t _sprite_colours[SCENE_COLOURS] = {
	RGB1555_INITIALIZER(1, 31, 31, 31), RGB1555_INITIALIZER(1, 31, 31, 0), RGB1555_INITIALIZER(1, 0, 31, 31),
	RGB1555_INITIALIZER(1, 31, 0, 31), RGB1555_INITIALIZER(1, 31, 16, 0), RGB1555_INITIALIZER(1, 16, 31, 16)
};

static volatile uint16_t _fields;

static void
_vblank_out(void *work __unused)
{
	_fields++;
}

// NBG0's names of the whole screen in the step's colour.
static void
_colour_write(const page_plane_copy_t *copy, uint32_t step)
{
	const uint32_t name = copy->first_char + 1 + (step % SCENE_COLOURS);

	for (uint32_t cy = 0; cy < (SCENE_HEIGHT / SCENE_CELL); cy++) {
		for (uint32_t cx = 0; cx < (SCENE_WIDTH / SCENE_CELL); cx++) {
			copy->page[0][(cy * PAGE_PLANE_PAGE_NAMES) + cx] = name;
		}
	}
}

// A copy's characters, and NBG1's page: the bar of column 0 and the bar of row 0.
static void
_copy_init(const page_plane_copy_t *copy)
{
	volatile uint32_t * const chars = (volatile uint32_t *)copy->chars;

	for (uint32_t n = 1; n < CHARS; n++) {
		for (uint32_t y = 0; y < SCENE_CELL; y++) {
			chars[(n * SCENE_CELL) + y] = n * 0x11111111UL;
		}
	}
	for (uint32_t cy = 0; cy < PAGE_PLANE_PAGE_NAMES; cy++) {
		for (uint32_t cx = 0; cx < PAGE_PLANE_PAGE_NAMES; cx++) {
			const uint32_t n = (cx == 0) ? CHAR_VERTICAL : ((cy == 0) ? CHAR_HORIZONTAL : 0);

			copy->page[1][(cy * PAGE_PLANE_PAGE_NAMES) + cx] = NAME_PALETTE_1 | (copy->first_char + n);
		}
	}
	_colour_write(copy, 0);
}

static void
_step_write(uint32_t step)
{
	_colour_write(page_plane_copy_get(&_planes, PAGE_PLANE_SPARE), step);
	page_plane_copy_flip(&_planes);

	// The scroll that puts a bar of dot 0 at dot d of the screen is PLANE_DOTS - d.
	const uint32_t x = (PLANE_DOTS - ((step % SCENE_BAR_COLUMNS) * SCENE_CELL)) % PLANE_DOTS;
	const uint32_t y = (PLANE_DOTS - ((step % SCENE_BAR_ROWS) * SCENE_CELL)) % PLANE_DOTS;

	uint32_t * const lines = page_plane_lines_get(&_planes, VDP2_SCRN_NBG1);

	for (uint32_t v = 0; v < SCENE_HEIGHT; v++) {
		lines[v] = x << 16;
	}

	uint32_t * const columns = page_plane_columns_get(&_planes);

	for (uint32_t c = 0; c < _planes.column_count; c++) {
		columns[c] = y << 16;
	}
}

static void
_list_show(uint32_t step)
{
	const int16_t right = SCENE_SPRITE_X + SCENE_SPRITE_WIDTH - 1;
	const int16_t bottom = SCENE_SPRITE_Y + SCENE_SPRITE_HEIGHT - 1;
	const draw_list_shape_t shape = {
		.kind = DRAW_LIST_SHAPE_POLYGON,
		.points = {
			INT16_VEC2_INITIALIZER(SCENE_SPRITE_X, SCENE_SPRITE_Y),
			INT16_VEC2_INITIALIZER(right, SCENE_SPRITE_Y),
			INT16_VEC2_INITIALIZER(right, bottom),
			INT16_VEC2_INITIALIZER(SCENE_SPRITE_X, bottom)
		},
		.color = _sprite_colours[step % SCENE_COLOURS].raw
	};

	draw_list_begin(NULL);
	(void)draw_list_shape_add(&shape, 1);
	draw_list_submit();

	// The show and the sync are taken by one V blank: its registers go with the list's sprites (draw_list.h).
	const uint32_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	draw_list_show();
	vdp2_sync();
	cpu_intc_mask_set(sr_mask);
}

static void
_count(uint32_t step)
{
	static uint16_t from;
	volatile uint16_t * const results = (volatile uint16_t *)VDP1_VRAM(SCENE_RESULT_VRAM);

	if (step == SCENE_COUNT_FROM) {
		from = _fields;
	} else if (step == SCENE_COUNT_TO) {
		results[RESULT_FIELDS] = (uint16_t)(_fields - from);
		results[RESULT_STEPS] = SCENE_COUNT_TO - SCENE_COUNT_FROM;
		results[RESULT_MAGIC] = SCENE_RESULT_MAGIC;
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFC), RGB1555(1, 0, 0, 0));
}

void
main(void)
{
	static const rgb1555_t colours[SCENE_COLOURS] = {
		RGB1555_INITIALIZER(1, 8, 0, 0), RGB1555_INITIALIZER(1, 0, 8, 0), RGB1555_INITIALIZER(1, 0, 0, 8),
		RGB1555_INITIALIZER(1, 8, 8, 0), RGB1555_INITIALIZER(1, 0, 8, 8), RGB1555_INITIALIZER(1, 8, 0, 8)
	};

	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	for (uint32_t i = 0; i < SCENE_COLOURS; i++) {
		cram[1 + i] = colours[i].raw;
	}
	cram[16 + CHAR_VERTICAL] = RGB1555(1, 24, 24, 24).raw;
	cram[16 + CHAR_HORIZONTAL] = RGB1555(1, 16, 16, 16).raw;

	page_plane_set(&_planes, &_layout);
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	vdp2_cram_offset_set(VDP2_SCRN_NBG1, (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	for (uint32_t c = 0; c < _planes.layout.copies; c++) {
		_copy_init(&_planes.copy[c]);
	}
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	// TVMD is sent by the sync: with the display off TVSTAT's VBLANK stays 1 and the loop's wait for the display
	// would never return.
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_out_set(_vblank_out, NULL);

	draw_list_init();
	// Three lists: the one being drawn, the one pending and the one being made.
	draw_list_frames_set(VDP1_VRAM(sizeof(vdp1_cmdt_t)), 3 * LIST_TABLES);

	for (uint32_t step = 0; ; step++) {
		// Back in the V blank that took the last step's commit; its registers are sent at the next one. The writes
		// wait for the display, so that one on a place that is still on the screen shows in the picture.
		vdp2_sync_wait();
		vdp2_tvmd_vblank_out_wait();
		_step_write(step);
		_list_show(step);
		_count(step);
	}
}
