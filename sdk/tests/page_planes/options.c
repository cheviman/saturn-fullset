/**
 *    Name:         options.c
 *    Description:  The test of page_plane's options (#1163): the layout of the header's example, three planes of 1024 x
 *                  1024 dots of 16 x 16 characters in 256 colours (NBG0 and NBG1 with line tables, NBG2 whole) over one
 *                  set of 1024 characters in two banks, and a text of 8 x 8 cells on NBG3 with a set of its own. NBG0
 *                  has the special priority by character, so some of its names go over NBG1. The disc shows NBG2 and
 *                  NBG3 and hides them, exchanges the planes of NBG0 and NBG1, and turns NBG0's line table off and on
 *                  again. COPIES runs it with two copies of 256 characters and flips once. page_plane_options.py works
 *                  out every picture from the same rules.
 *                  The controls: CHAR_SIZE says NBG0's characters are 8 x 8; BGON shows NBG2 with BGON alone, without
 *                  its reads; MAPS exchanges the maps alone, which leaves the line tables behind; PRIORITY leaves the
 *                  special priority off.
 *                  LINES3 writes a frame's line tables while the frame before waits for its commit, with three tables
 *                  (VDP1_SYNC_CHANGE_TOGETHER, #1147); LINES3_SCREEN writes them into the table on the screen.
 *                  The disc times the calls with the FRT and prints the cycles.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>
#include <cpu/perf.h>
#include <page_plane.h>

/* The disc's variants, PAGE_OPTIONS_VARIANT. */
#define SCENE		0
#define COPIES		1
#define CHAR_SIZE	2
#define BGON_ALONE	3
#define MAPS		4
#define PRIORITY	5
#define LINES3		6
#define LINES3_SCREEN	7
#ifndef PAGE_OPTIONS_VARIANT
#define PAGE_OPTIONS_VARIANT SCENE
#endif
#define HELD		((PAGE_OPTIONS_VARIANT == LINES3) || (PAGE_OPTIONS_VARIANT == LINES3_SCREEN))

/* The scene's numbers, page_plane_options.py's too. */
#define COPIES_COUNT	((PAGE_OPTIONS_VARIANT == COPIES) ? 2 : 1)
/* 16 x 16 characters of 256 colours: 100H bytes, 8 character numbers each. */
#define CHAR_UNITS	8
#define CHARS		((PAGE_OPTIONS_VARIANT == COPIES) ? 256 : 1024)
#define CHAR_BYTES	(CHARS * 0x100UL)
#define TEXT_CHARS	256
#define TEXT_BYTES	(TEXT_CHARS * 0x20UL)
/* The pages of the pool, 1000H each: four a plane of 16 x 16, and the text's page of 8 x 8, four more. */
#define PAGES		16
#define TEXT_PAGE	12
/* NBG3's palette number: 16 colours from colour 256 on. */
#define TEXT_PALETTE	16
#define LINES		224
/* Frames a picture is held. */
#define HOLD		6
/* The frames of the line tables written while a commit waits. */
#define HELD_FRAMES	6
/* The VDP1's list, over a field: polygons of half the screen (tests/vdp1_together). */
#define POLYGONS	18
#define PREAMBLE_COUNT	3
/* The calls timed. An even number: shows, exchanges and flips leave the state as it was. */
#define TIMED		64

static page_plane_t _planes;

static const page_plane_layout_t _layout = {
	.copies = COPIES_COUNT,
	.char_bytes = CHAR_BYTES,
	.pages = PAGES,
	.cg_bank = VDP2_VRAM_BANK_A0,
	.pn_bank = VDP2_VRAM_BANK_B0,
	.tables_bank = VDP2_VRAM_BANK_B1,
	/* The back screen's word, B1's last. */
	.reserved = { 0, 0, 0, 4 },
	.cpu_banks = 0x0F,
	.nbg = {
		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 2,
		    .char_size = (PAGE_OPTIONS_VARIANT == CHAR_SIZE) ? VDP2_SCRN_CHAR_SIZE_1X1 : VDP2_SCRN_CHAR_SIZE_2X2,
		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 0, 0, 0, 0 }, .lines = VDP2_SCRN_LS_TYPE_HORZ,
		    .line_interval = 1, .line_tables = 3,
		    .special_priority = (PAGE_OPTIONS_VARIANT == PRIORITY) ? 0 : VDP2_SCRN_SF_MODE_1 },
		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 3, .char_size = VDP2_SCRN_CHAR_SIZE_2X2,
		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 4, 4, 4, 4 }, .lines = VDP2_SCRN_LS_TYPE_HORZ,
		    .line_interval = 1, .line_tables = 3 },
		{ .on = true, .colours = PLANE_BANKS_COLOURS_256, .priority = 1, .char_size = VDP2_SCRN_CHAR_SIZE_2X2,
		    .plane_size = VDP2_SCRN_PLANE_SIZE_2X2, .map = { 8, 8, 8, 8 } },
		{ .on = true, .colours = PLANE_BANKS_COLOURS_16, .priority = 7, .plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		    .map = { TEXT_PAGE, TEXT_PAGE, TEXT_PAGE, TEXT_PAGE }, .own_char_bytes = TEXT_BYTES,
		    .own_cg_bank = VDP2_VRAM_BANK_B1 }
	}
};

/* The code of dot (x, y) of 16 x 16 character n in copy g: code 0, transparent, in one cell of three. */
static uint32_t
_code(uint32_t n, uint32_t x, uint32_t y, uint32_t g)
{
	if (((x / 8 + y / 8 + n) % 3) == 0) {
		return 0;
	}
	return 1 + ((x + y * 3 + n * 7 + g * 50) % 255);
}

/* The character's four cells, upper left, upper right, lower left, lower right (Figure 4.7). */
static void
_char_write(const page_plane_copy_t *copy, uint32_t n, uint32_t g)
{
	volatile uint32_t *to = (volatile uint32_t *)copy->chars + n * (0x100 / 4);

	for (uint32_t cell = 0; cell < 4; cell++) {
		for (uint32_t y = 0; y < 8; y++) {
			for (uint32_t x = 0; x < 8; x += 4) {
				uint32_t word = 0;

				for (uint32_t i = 0; i < 4; i++) {
					word = (word << 8) | _code(n, (cell & 1) * 8 + x + i, (cell / 2) * 8 + y, g);
				}
				*to++ = word;
			}
		}
	}
}

/* The name (cx, cy) of plane p (0 to 2) is of this character, with the special priority in one of four on plane 0. */
static uint32_t
_name(const page_plane_copy_t *copy, uint32_t p, uint32_t cx, uint32_t cy, uint32_t g)
{
	const uint32_t n = (cx + cy * 37 + p * 501 + g * 131) % CHARS;
	const uint32_t priority = ((p == 0) && (((cx + cy) % 4) == 0)) ? PAGE_PLANE_NAME_PRIORITY : 0;

	return priority | (copy->first_char + n * CHAR_UNITS);
}

/* Each plane's four pages of 32 x 32 names, A B over C D. */
static void
_scene_write(const page_plane_copy_t *copy, uint32_t g)
{
	for (uint32_t n = 0; n < CHARS; n++) {
		_char_write(copy, n, g);
	}
	for (uint32_t p = 0; p < 3; p++) {
		for (uint32_t cy = 0; cy < 64; cy++) {
			for (uint32_t cx = 0; cx < 64; cx++) {
				copy->page[p * 4 + (cy / 32) * 2 + cx / 32][(cy % 32) * 32 + cx % 32] = _name(copy, p, cx, cy, g);
			}
		}
	}
	/* The text: rows 1 to 3, columns 2 to 30, in NBG3's page. */
	for (uint32_t cy = 1; cy <= 3; cy++) {
		for (uint32_t cx = 2; cx <= 30; cx++) {
			copy->page[TEXT_PAGE][cy * PAGE_PLANE_PAGE_NAMES + cx] =
			    ((uint32_t)TEXT_PALETTE << 16) | (_planes.own_first_char[3] + 1 + (cx + cy) % (TEXT_CHARS - 1));
		}
	}
}

/* The text's set: cell m > 0 has a stripe of code (m + x + y) % 15 + 1 in its top six rows. */
static void
_text_write(void)
{
	volatile uint32_t * const to = (volatile uint32_t *)_planes.own_chars[3];

	for (uint32_t m = 1; m < TEXT_CHARS; m++) {
		for (uint32_t y = 0; y < 8; y++) {
			uint32_t row = 0;

			for (uint32_t x = 0; x < 8; x++) {
				row = (row << 4) | (((y < 6) && (x < 6)) ? ((m + x + y) % 15 + 1) : 0);
			}
			to[m * 8 + y] = row;
		}
	}
}

/* Plane p's line x of frame f. */
static uint32_t
_line_x(uint32_t p, uint32_t v, uint32_t f)
{
	return (p == 0) ? ((v + f * 40) % 64) : (128 - v / 4 + f * 24);
}

/* Frame f's line tables of the screens showing planes 0 and 1. */
static void
_lines_write(uint32_t f)
{
	for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
		uint32_t * const to = page_plane_lines_get(&_planes, (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1);

		for (uint32_t v = 0; v < LINES; v++) {
			to[v] = _line_x(k, v, f) << 16;
		}
	}
}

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

#if !HELD
static void
_time(void)
{
	uint32_t ticks[5];
	uint32_t clock;

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	_TIME(ticks[0], __asm__ volatile ("" ::: "memory"));
	_TIME(ticks[1], (void)page_plane_lines_get(&_planes, VDP2_SCRN_NBG0));
	_TIME(ticks[2], page_plane_screen_show(&_planes, VDP2_SCRN_NBG2, (i & 1) != 0));
#if PAGE_OPTIONS_VARIANT == CHAR_SIZE
	/* The layer refuses the exchange of two character sizes. */
	ticks[3] = ticks[0];
#else
	_TIME(ticks[3], page_plane_planes_exchange(&_planes));
#endif
	_TIME(ticks[4], page_plane_copy_flip(&_planes));
	printf("cost cks %lu calls %u nothing %lu lines %lu show %lu exchange %lu flip %lu\n", (unsigned long)clock,
	    TIMED, (unsigned long)ticks[0], (unsigned long)ticks[1], (unsigned long)ticks[2], (unsigned long)ticks[3],
	    (unsigned long)ticks[4]);
}
#else
static vdp1_cmdt_list_t *
_list_make(void)
{
	static const vdp1_env_coords_t coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(319, 223),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(319, 223),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(159, 0),
		INT16_VEC2_INITIALIZER(159, 223),
		INT16_VEC2_INITIALIZER(0, 223)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(PREAMBLE_COUNT + POLYGONS + 1);

	vdp1_env_preamble_populate(list->cmdts, &coords);
	for (uint32_t k = PREAMBLE_COUNT; k < (PREAMBLE_COUNT + POLYGONS); k++) {
		vdp1_cmdt_polygon_set(&list->cmdts[k]);
		vdp1_cmdt_draw_mode_set(&list->cmdts[k], draw_mode);
		vdp1_cmdt_color_set(&list->cmdts[k], RGB1555(1, 31, 31, 31));
		vdp1_cmdt_vtx_set(&list->cmdts[k], points);
	}
	vdp1_cmdt_end_set(&list->cmdts[PREAMBLE_COUNT + POLYGONS]);
	list->count = PREAMBLE_COUNT + POLYGONS + 1;

	return list;
}

/* Frame f's tables written while frame f - 1's commit waits for its list. */
static void
_held_frames(void)
{
	vdp1_cmdt_list_t * const list = _list_make();
	uint32_t pending = 0;

	/* The polygons take time and aren't seen. */
	for (uint32_t i = 0; i < 8; i++) {
		vdp2_sprite_priority_set(i, 0);
	}
	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER);
	_hold(HOLD);
	for (uint32_t f = 1; f <= HELD_FRAMES; f++) {
		vdp1_sync_cmdt_list_put(list, 0);
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync_wait();
		vdp2_sync();
		/* The frame's commit waits for its list: the next frame's tables are written now. */
		pending += vdp2_sync_busy() ? 1 : 0;
#if PAGE_OPTIONS_VARIANT == LINES3
		_lines_write(f);
#else
		for (uint32_t k = 0; k < PAGE_PLANE_LINE_SCREENS; k++) {
			/* The table on the screen: the one before the one the waiting commit names. */
			const uint32_t on_screen = (_planes.lines_shown[k] + 2U) % 3;
			volatile uint32_t * const to = (volatile uint32_t *)VDP2_VRAM_ADDR(0, _planes.lines_vram[k][on_screen]);

			for (uint32_t v = 0; v < LINES; v++) {
				to[v] = _line_x(k, v, f) << 16;
			}
			(void)page_plane_lines_get(&_planes, (k == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1);
		}
#endif
	}
	vdp1_sync_wait();
	vdp2_sync_wait();
	_commit();
	printf("pending %lu of %u\n", (unsigned long)pending, HELD_FRAMES);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFC), RGB1555(1, 4, 4, 4));
#if HELD
	vdp1_env_default_set();
#endif
}

int
main(void)
{
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	for (uint32_t i = 0; i < 256; i++) {
		cram[i] = RGB1555(1, i & 31, (i >> 3) & 31, (31 - i) & 31).raw;
	}
	for (uint32_t i = 0; i < 16; i++) {
		cram[256 + i] = RGB1555(1, i * 2, 31, 31 - i * 2).raw;
	}

	page_plane_set(&_planes, &_layout);
	for (uint32_t k = 0; k < PAGE_PLANE_SCREENS; k++) {
		static const vdp2_scrn_t screens[PAGE_PLANE_SCREENS] = { VDP2_SCRN_NBG0, VDP2_SCRN_NBG1, VDP2_SCRN_NBG2,
		    VDP2_SCRN_NBG3 };

		vdp2_cram_offset_set(screens[k], (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	}
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, FIX16(8));
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG1, FIX16(24));
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG2, FIX16(40));

#if !HELD
	_time();
#endif

	_text_write();
	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN), 0);
#if PAGE_OPTIONS_VARIANT == COPIES
	_scene_write(page_plane_copy_get(&_planes, PAGE_PLANE_SPARE), 1);
#endif
	_lines_write(0);
	_commit();
	vdp2_tvmd_display_set();

#if HELD
	_held_frames();
#else
	_hold(HOLD);

	page_plane_screen_show(&_planes, VDP2_SCRN_NBG2, false);
	_commit();
	_hold(HOLD);

#if PAGE_OPTIONS_VARIANT == BGON_ALONE
	/* NBG2 back with BGON alone: its reads are still out of the cycle patterns. */
	vdp2_scrn_display_set((vdp2_scrn_disp_t)(vdp2_scrn_display_get() | VDP2_SCRN_DISP_NBG2));
#else
	page_plane_screen_show(&_planes, VDP2_SCRN_NBG2, true);
#endif
	page_plane_screen_show(&_planes, VDP2_SCRN_NBG3, false);
	_commit();
	_hold(HOLD);

	page_plane_screen_show(&_planes, VDP2_SCRN_NBG2, false);
	_commit();
	_hold(HOLD);

	page_plane_screen_show(&_planes, VDP2_SCRN_NBG2, true);
	page_plane_screen_show(&_planes, VDP2_SCRN_NBG3, true);
	_commit();
	_hold(HOLD);

#if PAGE_OPTIONS_VARIANT == COPIES
	page_plane_copy_flip(&_planes);
	_commit();
	_hold(HOLD);
#endif

#if PAGE_OPTIONS_VARIANT == MAPS
	{
		static const uint8_t first[PAGE_PLANE_MAP_PLANES] = { 0, 0, 0, 0 };
		static const uint8_t second[PAGE_PLANE_MAP_PLANES] = { 4, 4, 4, 4 };

		page_plane_map_set(&_planes, VDP2_SCRN_NBG0, second);
		page_plane_map_set(&_planes, VDP2_SCRN_NBG1, first);
	}
#elif PAGE_OPTIONS_VARIANT != CHAR_SIZE
	page_plane_planes_exchange(&_planes);
#endif
	_commit();
	_hold(HOLD);

	/* NBG0 whole, by its scroll registers, and by lines again: its plane is now 1. */
	page_plane_lines_off(&_planes, VDP2_SCRN_NBG0);
	_commit();
	_hold(HOLD);
	{
		uint32_t * const to = page_plane_lines_get(&_planes, VDP2_SCRN_NBG0);

		for (uint32_t v = 0; v < LINES; v++) {
			to[v] = _line_x(1, v, 0) << 16;
		}
	}
	_commit();
	_hold(HOLD);
#endif

	/* The picture holds from here on. */
	while (true) {
		_commit();
	}

	return 0;
}
