/**
 *    Name:         main.c
 *    Description:  The test of the cell cache (#1223, liblayer2d's cell_cache.h): a map with many more different cells
 *                  than places, on one plane or two, cells of CACHE_SIDE characters with a palette each, at 320 or 640
 *                  dots. The view scrolls both ways and jumps, a part of the map's cells comes late, and cells change.
 *                  cell_cache.py draws every picture whole from the same rules, and each frame the emulator shows must
 *                  be one of them, in order. A jump, an arrival and a change go with the display off. Its controls
 *                  build cell_cache.c with a fault: CELL_CACHE_CONTROL_TAKE_SHOWN gives away places that are on the
 *                  screen, CELL_CACHE_CONTROL_NO_PARTIAL leaves out the cells the view cuts.
 *                  The disc first times a cell loaded and a picture that scrolls 16 dots, with a load() that writes
 *                  nothing, and at the end prints the cache's counts.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>
#include <cpu/perf.h>
#include <cell_cache.h>

#ifndef CACHE_SIDE
#define CACHE_SIDE	3
#endif
#ifndef CACHE_PLANES
#define CACHE_PLANES	2
#endif
#ifndef CACHE_WIDTH
#define CACHE_WIDTH	320
#endif
#define CACHE_HEIGHT	224
/* 16 or 256: with 256 the dots' codes are the same numbers and the palettes banks of 256, so the pictures are too. */
#ifndef CACHE_COLOURS
#define CACHE_COLOURS	16
#endif

/* Room for what two pictures in a row show, and little more: cell_cache.py's scrolls need no stand-in with it. */
#if CACHE_SIDE == 3
#define CACHE_PLACES	((CACHE_WIDTH == 320) ? ((CACHE_PLANES == 1) ? 200 : 380) : ((CACHE_PLANES == 1) ? 360 : 700))
#else
#define CACHE_PLACES	((CACHE_WIDTH == 320) ? ((CACHE_PLANES == 1) ? 72 : 144) : ((CACHE_PLANES == 1) ? 120 : 216))
#endif

/* The map's numbers, cell_cache.py's too. */
#define CELL_STAND_IN	0
#define CELL_BORDER	1
#define CELLS_PLAIN	1200	/* 0 to 1199, of the whole map */
#define CELLS_LATE	300	/* 1200 to 1499, of the map past LATE_COLUMN */
#define CELLS		(CELLS_PLAIN + CELLS_LATE)
#define LATE_COLUMN	200
#define OUTSIDE		(-2)	/* the map starts at this column and row */

/* The program's characters, before the places: a clear one and a solid one. */
#define OWN_CHARS	2
#define SOLID_CODE	9
#define SOLID_PALETTE	4
#define PALETTES	5
#define CHAR_BYTES	(CACHE_COLOURS == 16 ? 32 : 64)
/* The palette of a name, bits 22 to 16: of 256 colours only 22 to 20 count (ST-058-R2 Figure 4.9, p. 69). */
#define PALETTE_STEP	(CACHE_COLOURS == 16 ? 1 : 16)
#define PLACES_OFFSET	(OWN_CHARS * CHAR_BYTES)
#define CHARACTERS	(CACHE_SIDE * CACHE_SIDE)

#define TIMED_CELLS	32
#define TIMED_STEPS	16
#define CHANGES_MAX	4

static page_plane_t _planes;
static cell_cache_t _cache;
static uint32_t _work[(CELL_CACHE_WORK_BYTES(CACHE_PLACES, CELLS, CACHE_SIDE, CHAR_BYTES, CACHE_PLANES, CACHE_WIDTH,
    CACHE_HEIGHT) + 3) / 4];
static bool _arrived = true;
static bool _cheap;

static struct {
	uint32_t plane;
	int32_t x, y;
	uint32_t cell;
} _change[CHANGES_MAX];
static uint32_t _changes;

static uint32_t
_cell_at(void *user __unused, uint32_t plane, int32_t x, int32_t y)
{
	for (uint32_t i = 0; i < _changes; i++) {
		if ((_change[i].plane == plane) && (_change[i].x == x) && (_change[i].y == y)) {
			return _change[i].cell;
		}
	}
	if ((x < OUTSIDE) || (y < OUTSIDE)) {
		return (plane == 0) ? CELL_CACHE_NONE : CELL_BORDER;
	}
	if ((plane == 1) && ((((uint32_t)(x * 5 + y * 3)) % 7) == 0)) {
		return CELL_CACHE_NONE;
	}

	uint32_t hash = ((uint32_t)x * 7919U) + ((uint32_t)y * 104729U) + (plane * 31337U);

	hash ^= hash >> 7;
	if ((x >= LATE_COLUMN) && ((((uint32_t)(x + y)) % 3) == 0)) {
		return CELLS_PLAIN + (hash % CELLS_LATE);
	}
	return 2 + (hash % (CELLS_PLAIN - 2));
}

/* A cell's dot: its number in the first row, the character's in the second, a pattern of both below. */
static uint32_t
_code(uint32_t cell, uint32_t character, uint32_t x, uint32_t y)
{
	if (y == 0) {
		return (cell >> (4 * (3 - x / 2))) & 15;
	}
	if (y == 1) {
		return (character >> (4 * (1 - x / 4))) & 15;
	}
	return (cell * 7 + character * 3 + x + y * 2) & 15;
}

static bool
_cell_load(void *user __unused, uint32_t cell, uint32_t *chars, uint8_t *palettes)
{
	if (_cheap) {
		return true;
	}
	if (!_arrived && (cell >= CELLS_PLAIN)) {
		return false;
	}
	for (uint32_t i = 0; i < CHARACTERS; i++) {
		for (uint32_t y = 0; y < 8; y++) {
#if CACHE_COLOURS == 16
			uint32_t row = 0;

			for (uint32_t x = 0; x < 8; x++) {
				row = (row << 4) | _code(cell, i, x, y);
			}
			chars[i * 8 + y] = row;
#else
			uint32_t row[2] = { 0, 0 };

			for (uint32_t x = 0; x < 8; x++) {
				row[x / 4] = (row[x / 4] << 8) | _code(cell, i, x, y);
			}
			chars[i * 16 + y * 2] = row[0];
			chars[i * 16 + y * 2 + 1] = row[1];
#endif
		}
		palettes[i] = (uint8_t)(((cell + i) % 4) * PALETTE_STEP);
	}
	return true;
}

static void
_cache_set(void)
{
	const uint32_t clear = page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN)->first_char;
	const cell_cache_config_t config = {
		.planes = &_planes,
		.plane_count = CACHE_PLANES,
		.plane = {
			{ .screen = VDP2_SCRN_NBG0, .stand_in = CELL_STAND_IN,
			    .none_name = ((uint32_t)(SOLID_PALETTE * PALETTE_STEP) << 16) | (clear + CHAR_BYTES / 32) },
			{ .screen = VDP2_SCRN_NBG1, .stand_in = CELL_CACHE_NONE, .none_name = clear }
		},
		.side = CACHE_SIDE,
		.width = CACHE_WIDTH,
		.height = CACHE_HEIGHT,
		.chars_offset = PLACES_OFFSET,
		.places = CACHE_PLACES,
		.cells = CELLS,
		.at = _cell_at,
		.load = _cell_load,
		.work = _work,
		.work_bytes = sizeof(_work)
	};

	cell_cache_set(&_cache, &config);
}

static void
_commit(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

static int32_t _x, _y;

/* A picture of the view, shown for two fields. */
static void
_picture(uint32_t budget)
{
	cell_cache_view_set(&_cache, _x, _y);
	cell_cache_update(&_cache, budget);
	_commit();
	_commit();
}

static void
_scroll(int32_t dx, int32_t dy, uint32_t steps)
{
	for (uint32_t i = 0; i < steps; i++) {
		_x += dx;
		_y += dy;
		_picture(2);
	}
}

static void
_display(bool on)
{
	if (on) {
		vdp2_tvmd_display_set();
	} else {
		vdp2_tvmd_display_clear();
	}
	_commit();
}

/* With the display off: two pictures, the second with the places the first one's view held. */
static void
_unseen(void)
{
	_display(false);
	cell_cache_view_set(&_cache, _x, _y);
	cell_cache_update(&_cache, 0);
	_commit();
	cell_cache_update(&_cache, 0);
	_display(true);
	_commit();
}

static void
_jump(int32_t x, int32_t y)
{
	_x = x;
	_y = y;
	_unseen();
}

static void
_change_add(uint32_t plane, int32_t x, int32_t y, uint32_t cell)
{
	_change[_changes].plane = plane;
	_change[_changes].x = x;
	_change[_changes].y = y;
	_change[_changes].cell = cell;
	_changes++;
	cell_cache_cell_changed(&_cache, plane, x, y);
}

static uint32_t
_ticks(cpu_perf_t *perf)
{
	cpu_perf_stop(perf);

	return cpu_perf_ticks_get(perf);
}

/* A cell loaded (cell_cache_keep of one not there) and a picture 16 dots further, the VDP2 showing the planes. */
static void
_time(void)
{
	cpu_perf_t perf;
	uint32_t load = 0, scroll = 0, still, clock;

	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	_cheap = true;
	_display(true);

	const uint8_t mask = cpu_intc_mask_get();

	for (uint32_t i = 0; i < TIMED_CELLS; i++) {
		_commit();
		cpu_intc_mask_set(15);
		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);
		(void)cell_cache_keep(&_cache, CELLS_PLAIN + i);
		load += _ticks(&perf);
		cpu_intc_mask_set(mask);
	}
	clock = ((const volatile cpu_perf_t *)((uintptr_t)&perf | CPU_CACHE_THROUGH))->clock_div;
	cell_cache_reset(&_cache);
	cell_cache_view_set(&_cache, 0, 0);
	cell_cache_update(&_cache, 0);
	_commit();
	for (uint32_t i = 1; i <= TIMED_STEPS; i++) {
		cell_cache_view_set(&_cache, (int32_t)i * 16, 0);
		cpu_intc_mask_set(15);
		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);
		cell_cache_update(&_cache, 0);
		scroll += _ticks(&perf);
		cpu_intc_mask_set(mask);
		_commit();
	}
	cpu_intc_mask_set(15);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	cell_cache_update(&_cache, 0);
	still = _ticks(&perf);
	cpu_intc_mask_set(mask);
	printf("cost cks %lu cells %u load %lu steps %u scroll %lu still %lu\n", (unsigned long)clock, TIMED_CELLS,
	    (unsigned long)load, TIMED_STEPS, (unsigned long)scroll, (unsigned long)still);
	_display(false);
	_cheap = false;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,
	    (CACHE_WIDTH == 320) ? VDP2_TVMD_HORZ_NORMAL_A : VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFC), RGB1555(1, 4, 4, 4));
}

void
main(void)
{
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);

	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	for (uint32_t p = 0; p < PALETTES; p++) {
		for (uint32_t i = 0; i < 16; i++) {
			cram[p * CACHE_COLOURS + i] = RGB1555(1, (i * 2) & 31, (p * 7 + i) & 31, (p * 5 + 31 - i) & 31).raw;
		}
	}

	const page_plane_layout_t layout = {
		.copies = 1,
		.char_bytes = PLACES_OFFSET + ((uint32_t)CACHE_PLACES * CHARACTERS * CHAR_BYTES),
		.pages = 2 * CACHE_PLANES,
		.cg_bank = PLANE_BANKS_ANY,
		.pn_bank = PLANE_BANKS_ANY,
		.tables_bank = PLANE_BANKS_ANY,
		/* The back screen's word, B1's last. */
		.reserved = { 0, 0, 0, 4 },
		.cpu_banks = 0x0F,
		.nbg = {
			{ .on = true, .colours = (CACHE_COLOURS == 16 ? PLANE_BANKS_COLOURS_16 : PLANE_BANKS_COLOURS_256), .priority = 2, .opaque = true,
			    .plane_size = VDP2_SCRN_PLANE_SIZE_2X1, .map = { 0, 0, 0, 0 } },
			{ .on = (CACHE_PLANES == 2), .colours = (CACHE_COLOURS == 16 ? PLANE_BANKS_COLOURS_16 : PLANE_BANKS_COLOURS_256), .priority = 3,
			    .plane_size = VDP2_SCRN_PLANE_SIZE_2X1, .map = { 2, 2, 2, 2 } }
		}
	};

	page_plane_set(&_planes, &layout);
	vdp2_cram_offset_set(VDP2_SCRN_NBG0, (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	vdp2_cram_offset_set(VDP2_SCRN_NBG1, (vdp2_cram_t)VDP2_CRAM_ADDR(0));

	volatile uint32_t * const chars = (volatile uint32_t *)page_plane_copy_get(&_planes, PAGE_PLANE_SHOWN)->chars;

	for (uint32_t i = 0; i < CHAR_BYTES / 4; i++) {
		chars[i] = 0;
		chars[CHAR_BYTES / 4 + i] = SOLID_CODE * (CACHE_COLOURS == 16 ? 0x11111111UL : 0x01010101UL);
	}

	_cache_set();
	_time();

	/* The scene: cell_cache.py's SCENE, step by step. */
	cell_cache_reset(&_cache);
	/* The border's cell is of the third kind: it is never loaded while the view is on it. */
	(void)cell_cache_keep(&_cache, CELL_BORDER);
	_jump(3, 5);
	_scroll(5, 0, 6);
	_scroll(0, 3, 6);
	_scroll(16, 16, 20);
	_scroll(-16, 0, 12);
	_scroll(0, -16, 14);
	_scroll(-13, -11, 16);		/* past the map's corner */
	_scroll(16, 8, 8);
	_arrived = false;
	_jump(LATE_COLUMN * CACHE_SIDE * 8 + 11, 301);
	_scroll(8, 0, 4);
	_arrived = true;
	_unseen();
	_scroll(7, 9, 4);

	/* Two cells in sight and one that isn't yet. */
	const int32_t cx = _x / (CACHE_SIDE * 8), cy = _y / (CACHE_SIDE * 8);

	_change_add(0, cx + 2, cy + 1, 7);
	_change_add(CACHE_PLANES - 1, cx + 3, cy + 3, CELL_CACHE_NONE);
	_change_add(0, cx + (CACHE_WIDTH / (CACHE_SIDE * 8)) + 4, cy + 2, 9);
	_unseen();
	_scroll(16, 0, 14);
	_jump(3, 5);
	_jump(-700, -400);
	_jump(100, -60);
	_scroll(16, 16, 10);
	_scroll(-1, -1, 10);

	const cell_cache_stats_t * const stats = cell_cache_stats_get(&_cache);

	printf("stats places %lu used %lu loads %lu prefetches %lu evictions %lu refusals %lu full %lu missing %lu\n",
	    (unsigned long)stats->places, (unsigned long)stats->used, (unsigned long)stats->loads,
	    (unsigned long)stats->prefetches, (unsigned long)stats->evictions, (unsigned long)stats->refusals,
	    (unsigned long)stats->full, (unsigned long)stats->missing);
	printf("done\n");
	while (true) {
		_commit();
	}
}
