/**
 *    Name:         main.c
 *    Description:  The test of the screens a program writes (#1146, liblayer2d's page_plane.h): NBG0 and NBG1 over the
 *                  same 64 KB of characters, two copies, a map each, line tables with x and y and a column table.
 *                  The frames rewrite all of one copy during the display and flip to it, change a few cells of the
 *                  shown one in the V blank, turn the columns off and on and change a map. page_planes.py works out
 *                  every picture from the same rules, and each frame the emulator shows must be one of them, whole.
 *                  Its control, PAGE_PLANES_CONTROL_SHOWN, writes a whole scene into the copy on the screen: some
 *                  frame shows the mix. PAGE_PLANES_CONTROL_MAP gives a plane of two pages an odd page, which the
 *                  layer must refuse. ONE_COPY and NBG1_ALONE run the same frames with one copy and with one screen, both
 *                  leaving the banks to the layer, the second with characters that span two banks.
 *                  THREE_PAGES has 3 pages a copy under a plane of 2 and its control, OLD_STRIDE, the placement
 *                  without the gap, which the VDP2 shows from the page before. LINE_FIELDS (#1157) changes each frame
 *                  the fields of the line tables, x alone and x and y, and its control, FIELDS_KEPT, writes a table of x
 *                  alone while the registers keep both.
 *                  The disc also times every call with the FRT and prints the cycles.
 *    Version:      0.2.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026 (0.2.1: the loops over the screens with line tables, #1163);
 *                  29-12-2026 (0.2.0: the line tables' fields by frame, #1157)
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>
#include <cpu/perf.h>
#include <page_plane.h>

#define CONTROL_NONE	0
#define CONTROL_SHOWN	1
#define CONTROL_MAP	2
/* Not controls: the same frames with one copy, and with NBG1 alone. */
#define ONE_COPY	3
#define NBG1_ALONE	4
/* Not a control: 3 pages a copy under a plane of 2, so the second copy starts past a gap; NBG0 shows page 2 and NBG1
 * pages 0 and 1. And its control: the other copy's pages right after the first's, 3 pages on, as the layer placed them
 * before it left the gap; the program writes them there and names them itself. */
#define THREE_PAGES	5
#define OLD_STRIDE	6
/* Not a control: the fields of the line tables change frame after frame. And its control: the frames of x alone written
 * to a table of page_plane_lines_get(), whose registers keep x and y. */
#define LINE_FIELDS	7
#define FIELDS_KEPT	8
#define FIELD_FRAMES	8
#define ODD_PAGES	((PAGE_PLANES_CONTROL == THREE_PAGES) || (PAGE_PLANES_CONTROL == OLD_STRIDE))
#ifndef PAGE_PLANES_CONTROL
#define PAGE_PLANES_CONTROL CONTROL_NONE
#endif

/* The scene's numbers, page_planes.py's too. */
#define CHAR_BYTES	0x10000UL
#define CELLS		2048
#define PAGES		(ODD_PAGES ? 3 : 4)
#define LINES		224
#define COLUMNS		41
/* Frames a still picture is held. */
#define HOLD		6
/* The cells changed in a few-cells frame. */
#define FEW		4
/* Where the few-cells names go: a page and column that NBG0 shows, or NBG1 when it is alone. */
#if PAGE_PLANES_CONTROL == NBG1_ALONE
#define FEW_PAGE	2
#define FEW_COLUMN	40
#elif ODD_PAGES
#define FEW_PAGE	2
#define FEW_COLUMN	3
#else
#define FEW_PAGE	0
#define FEW_COLUMN	3
#endif
/* The calls timed. An even number: flip, lines and map leave the state as it was. */
#define TIMED		64

static page_plane_t _planes;

static const page_plane_layout_t _layout = {
#if PAGE_PLANES_CONTROL == ONE_COPY
	.copies = 1,
#else
	.copies = 2,
#endif
	/* NBG1 alone: 96 KB of characters a copy, which span two banks between the copies. */
	.char_bytes = (PAGE_PLANES_CONTROL == NBG1_ALONE) ? 0x18000UL : CHAR_BYTES,
	.pages = PAGES,
#if (PAGE_PLANES_CONTROL == ONE_COPY) || (PAGE_PLANES_CONTROL == NBG1_ALONE)
	/* The layer chooses the banks. */
	.cg_bank = PLANE_BANKS_ANY,
	.pn_bank = PLANE_BANKS_ANY,
	.tables_bank = PLANE_BANKS_ANY,
#else
	.cg_bank = VDP2_VRAM_BANK_A0,
	.pn_bank = VDP2_VRAM_BANK_B0,
	.tables_bank = VDP2_VRAM_BANK_B1,
#endif
	/* The back screen's word, B1's last. */
	.reserved = { 0, 0, 0, 4 },
	.cpu_banks = 0x0F,
	.nbg = {
		{ .on = (PAGE_PLANES_CONTROL != NBG1_ALONE), .colours = PLANE_BANKS_COLOURS_16, .priority = 2,
		    .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
#if ODD_PAGES
		    .map = { 2, 2, 2, 2 },
#else
		    .map = { 0, 0, 1, 1 },
#endif
		    .lines = VDP2_SCRN_LS_TYPE_HORZ | VDP2_SCRN_LS_TYPE_VERT, .line_interval = 1, .columns = true },
		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 3,
		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X1,
#if ODD_PAGES
		    .map = { 0, 0, 0, 0 },
#else
		    .map = { 2, 2, 2, 2 },
#endif
		    .lines = VDP2_SCRN_LS_TYPE_HORZ | VDP2_SCRN_LS_TYPE_VERT, .line_interval = 1, .columns = true }
	}
};

/* A cell's dot: the code of scene g's cell n. */
static uint32_t
_code(uint32_t n, uint32_t x, uint32_t y, uint32_t g)
{
	return (x + y * 3 + n * 7 + g * 5) & 15;
}

static void
_cell_write(const page_plane_copy_t *copy, uint32_t n, uint32_t g, uint32_t solid)
{
	volatile uint32_t * const to = (volatile uint32_t *)copy->chars + n * 8;

	for (uint32_t y = 0; y < 8; y++) {
		uint32_t row = 0;

		for (uint32_t x = 0; x < 8; x++) {
			row = (row << 4) | ((solid != 0) ? solid : _code(n, x, y, g));
		}
		to[y] = row;
	}
}

/* Page p's name at (cx, cy) in scene g: NBG0's pages (0 and 1) take palette 0, NBG1's palette 1. */
static uint32_t
_name(const page_plane_copy_t *copy, uint32_t p, uint32_t cx, uint32_t cy, uint32_t g)
{
	const uint32_t cell = (cx + cy * 37 + p * 501 + g * 131) % CELLS;

	return ((uint32_t)(p / 2) << 16) | (copy->first_char + cell);
}

static void
_scene_write(const page_plane_copy_t *copy, uint32_t g)
{
	for (uint32_t n = 0; n < CELLS; n++) {
		_cell_write(copy, n, g, 0);
	}
	for (uint32_t p = 0; p < PAGES; p++) {
		for (uint32_t cy = 0; cy < PAGE_PLANE_PAGE_NAMES; cy++) {
			for (uint32_t cx = 0; cx < PAGE_PLANE_PAGE_NAMES; cx++) {
				copy->page[p][cy * PAGE_PLANE_PAGE_NAMES + cx] = _name(copy, p, cx, cy, g);
			}
		}
	}
}

/* Step k of the few cells: a name of FEW_PAGE names cell k, and that cell turns solid. */
static void
_few_write(const page_plane_copy_t *copy, uint32_t k)
{
	const uint32_t cell = k;

	_cell_write(copy, cell, 0, 8 + k);
	for (uint32_t i = 0; i < FEW; i++) {
		copy->page[FEW_PAGE][(2 + k) * PAGE_PLANE_PAGE_NAMES + FEW_COLUMN + i * 2] = copy->first_char + cell;
	}
}

/* Frame f's line tables, x and y in whole dots. */
static void
_lines_write(uint32_t f)
{
	for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		if (!_planes.layout.nbg[k].on) {
			continue;
		}
		uint32_t * const to = page_plane_lines_get(&_planes, (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1);

		for (uint32_t v = 0; v < LINES; v++) {
			const uint32_t x = (k == 0) ? ((f * 3 + v) % 64) : (256 - v / 4 + f);
			const uint32_t y = (k == 0) ? (v + f * 2 + ((v & 16) ? 8 : 0)) : (v + f);

			to[v * 2] = x << 16;
			to[v * 2 + 1] = y << 16;
		}
	}
}

/* Frame f's column table: NBG0's value, then NBG1's, in whole dots. */
static void
_columns_write(uint32_t f)
{
	uint32_t * const to = page_plane_columns_get(&_planes);

	for (uint32_t c = 0; c < COLUMNS; c++) {
		/* NBG0's value first; NBG1's alone when NBG0 is off. */
		if (_planes.layout.nbg[0].on) {
			to[c * _planes.column_stride] = (((c + f) & 1) ? 4UL : 0UL) << 16;
		}
		to[c * _planes.column_stride + _planes.column_stride - 1] = ((c + f) % 3) << 16;
	}
}

#if (PAGE_PLANES_CONTROL == LINE_FIELDS) || (PAGE_PLANES_CONTROL == FIELDS_KEPT)
/* Frame f's line tables with its fields: NBG0 has x alone on odd frames, NBG1 on frames 2 and 3 of every 4, so all four
 * pairs are shown; the others have x and y. The values are _lines_write's. */
static void
_fields_write(uint32_t f)
{
	for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		const vdp2_scrn_t screen = (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1;
		const bool alone = (k == 0) ? ((f & 1) != 0) : ((f & 2) != 0);
		uint32_t *to;

		if (alone && (PAGE_PLANES_CONTROL == LINE_FIELDS)) {
			to = page_plane_lines_fields_get(&_planes, screen, VDP2_SCRN_LS_TYPE_HORZ);
		} else {
			to = page_plane_lines_get(&_planes, screen);
		}
		for (uint32_t v = 0; v < LINES; v++) {
			const uint32_t x = (k == 0) ? ((f * 3 + v) % 64) : (256 - v / 4 + f);
			const uint32_t y = (k == 0) ? (v + f * 2 + ((v & 16) ? 8 : 0)) : (v + f);

			if (alone) {
				to[v] = x << 16;
			} else {
				to[v * 2] = x << 16;
				to[v * 2 + 1] = y << 16;
			}
		}
	}
}
#endif

/* The FRT's ticks of writing a frame's two line tables, each with these fields, once, every interrupt masked: a pass
 * before it warms the cache. A second pass of the same frame gives the registers the same table's parity back. */
static uint32_t
_tables_time(vdp2_scrn_ls_type_t fields)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(15);
	for (uint32_t pass = 0; pass < 2; pass++) {
		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);
		for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
			if (!_planes.layout.nbg[k].on) {
				continue;
			}
			uint32_t * const to = page_plane_lines_fields_get(&_planes,
			    (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1, fields);

			if (fields == VDP2_SCRN_LS_TYPE_HORZ) {
				for (uint32_t v = 0; v < LINES; v++) {
					to[v] = v << 16;
				}
			} else {
				for (uint32_t v = 0; v < LINES; v++) {
					to[v * 2] = v << 16;
					to[v * 2 + 1] = v << 16;
				}
			}
		}
		cpu_perf_stop(&perf);
	}
	cpu_intc_mask_set(mask);

	return cpu_perf_ticks_get(&perf);
}

#if PAGE_PLANES_CONTROL == OLD_STRIDE
/* The two screens' map registers naming the pages of `old`, as the layout's maps have them. */
static void
_maps_old(const page_plane_copy_t *old)
{
	for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2
		};

		for (uint32_t i = 0; i < PAGE_PLANE_MAP_PLANES; i++) {
			vdp2_scrn_map_plane_set(&format, (vdp2_scrn_plane_t)i,
			    (vdp2_vram_t)(uintptr_t)old->page[_layout.nbg[k].map[i]]);
		}
	}
}
#endif

static void
_commit(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_hold(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		_commit();
	}
}

/* The FRT's ticks of TIMED calls of one kind, the cache warm, with every interrupt masked. */
#define _TIME(ticks, call) do {						\
	cpu_perf_t perf;						\
	const uint8_t mask = cpu_intc_mask_get();			\
									\
	cpu_intc_mask_set(15);						\
	for (uint32_t i = 0; i < TIMED; i++) { call; }			\
	cpu_perf_clear(&perf);						\
	cpu_perf_start(&perf);						\
	for (uint32_t i = 0; i < TIMED; i++) { call; }			\
	cpu_perf_stop(&perf);						\
	cpu_intc_mask_set(mask);					\
	(ticks) = cpu_perf_ticks_get(&perf);				\
	/* The counter writes its divisor past the cache (cpu/perf.h). */\
	clock = ((const volatile cpu_perf_t *)((uintptr_t)&perf | CPU_CACHE_THROUGH))->clock_div;\
} while (0)

#define TIMED_SCREEN	((PAGE_PLANES_CONTROL == NBG1_ALONE) ? VDP2_SCRN_NBG1 : VDP2_SCRN_NBG0)

static void
_time(void)
{
	const uint8_t * const map = _planes.layout.nbg[(PAGE_PLANES_CONTROL == NBG1_ALONE) ? 1 : 0].map;
	uint32_t ticks[10];
	uint32_t clock;

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	_TIME(ticks[0], __asm__ volatile ("" ::: "memory"));
	_TIME(ticks[1], (void)*(volatile const uint32_t *)&page_plane_copy_get(&_planes, PAGE_PLANE_SPARE)->first_char);
	_TIME(ticks[2], (void)page_plane_lines_get(&_planes, TIMED_SCREEN));
	_TIME(ticks[3], (void)page_plane_columns_get(&_planes));
	_TIME(ticks[4], page_plane_columns_off(&_planes));
	_TIME(ticks[5], page_plane_map_set(&_planes, TIMED_SCREEN, map));
	_TIME(ticks[6], page_plane_copy_flip(&_planes));
	_TIME(ticks[7], (void)page_plane_lines_fields_get(&_planes, TIMED_SCREEN, VDP2_SCRN_LS_TYPE_HORZ));
	ticks[8] = _tables_time(VDP2_SCRN_LS_TYPE_HORZ);
	ticks[9] = _tables_time(VDP2_SCRN_LS_TYPE_HORZ | VDP2_SCRN_LS_TYPE_VERT);
	printf("cost cks %lu calls %u nothing %lu copy %lu lines %lu columns %lu off %lu map %lu flip %lu"
	    " fields %lu one %lu two %lu\n",
	    (unsigned long)clock, TIMED, (unsigned long)ticks[0], (unsigned long)ticks[1], (unsigned long)ticks[2],
	    (unsigned long)ticks[3], (unsigned long)ticks[4], (unsigned long)ticks[5], (unsigned long)ticks[6],
	    (unsigned long)ticks[7], (unsigned long)ticks[8], (unsigned long)ticks[9]);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFC), RGB1555(1, 4, 4, 4));
}

void
main(void)
{
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	for (uint32_t i = 0; i < 16; i++) {
		cram[i] = RGB1555(1, i * 2, 31 - i, 8).raw;
		cram[16 + i] = RGB1555(1, 31 - i, 8, i * 2).raw;
	}

#if PAGE_PLANES_CONTROL == CONTROL_MAP
	page_plane_layout_t odd = _layout;

	odd.nbg[1].map[0] = 1;
	page_plane_set(&_planes, &odd);
#else
	page_plane_set(&_planes, &_layout);
#endif
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	vdp2_cram_offset_set(VDP2_SCRN_NBG1, (vdp2_cram_t)VDP2_CRAM_ADDR(0));

	_time();

	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN), 0);
	_lines_write(0);
#if (PAGE_PLANES_CONTROL == LINE_FIELDS) || (PAGE_PLANES_CONTROL == FIELDS_KEPT)
	/* No columns: the lines' vertical value is what is changed. A frame's tables after another, a picture a field. */
	_commit();
	vdp2_tvmd_display_set();
	_hold(HOLD);
	for (uint32_t f = 1; f <= FIELD_FRAMES; f++) {
		_fields_write(f);
		_commit();
	}
	while (true) {
		_commit();
	}
#endif
	_columns_write(0);
	_commit();
	vdp2_tvmd_display_set();
	_hold(HOLD);

	/* A few cells of the copy on the screen, in the V blank: vdp2_sync_wait() returns in it. */
	for (uint32_t k = 1; k <= FEW; k++) {
		_commit();
		_few_write(page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN), k);
		_hold(2);
	}

	/* The whole of the other copy, during the display, and the change. */
#if PAGE_PLANES_CONTROL == OLD_STRIDE
	page_plane_copy_t old = *page_plane_copy_get(&_planes, PAGE_PLANE_SPARE);
	uint32_t * const block = page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN)->page[0];

	for (uint32_t p = 0; p < PAGES; p++) {
		old.page[p] = block + (PAGES + p) * PAGE_PLANE_PAGE_NAMES * PAGE_PLANE_PAGE_NAMES;
	}
	_scene_write(&old, 1);
	page_plane_copy_flip(&_planes);
	_maps_old(&old);
#elif PAGE_PLANES_CONTROL == CONTROL_SHOWN
	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN), 1);
#else
	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SPARE), 1);
	page_plane_copy_flip(&_planes);
#endif
	_lines_write(1);
	_columns_write(1);
	_commit();
	_hold(HOLD);

	page_plane_columns_off(&_planes);
	_commit();
	_hold(HOLD);

	for (uint32_t k = 1; k <= FEW; k++) {
		_commit();
		_few_write(page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN), k);
		_hold(2);
	}

	/* NBG0's two pages change places; NBG1 alone takes NBG0's pages. */
	static const uint8_t swapped[PAGE_PLANE_MAP_PLANES] = { 1, 1, 0, 0 };
	static const uint8_t first_pair[PAGE_PLANE_MAP_PLANES] = { 0, 0, 0, 0 };

	page_plane_map_set(&_planes, TIMED_SCREEN, (PAGE_PLANES_CONTROL == NBG1_ALONE) ? first_pair : swapped);
	_commit();
	_hold(HOLD);

	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SPARE), 2);
	page_plane_copy_flip(&_planes);
	_lines_write(2);
	_columns_write(2);
	_commit();
	_hold(HOLD);

	/* The picture holds from here on. */
	while (true) {
		_commit();
	}
}
