/**
 *    Name:         list_clear.c
 *    Description:  What the polygon that clears the frame buffer at a VDP1 list's head costs (#844). The same list,
 *                  32 squares of 16 x 16, is drawn with nothing before it, with libgame2d's polygon of today (the
 *                  rows the V blank's erase doesn't reach, libgame2d/frame.c's _list_begin), with one over the whole
 *                  320 x 224 and with two of those, the control: the second one costs what the first did. Each is
 *                  timed from the PTMR write that starts it to CEF, eight times, interleaved, and held against the V
 *                  blank's own length.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

#define SCREEN_LAST_X		319
#define SCREEN_HEIGHT		224
#define SCREEN_LAST_Y		(SCREEN_HEIGHT - 1)
#define SQUARES			32
#define SQUARE_SIDE		16
#define SQUARES_A_ROW		16
#define SQUARE_STEP		20
#define SQUARE_TOP		80
#define CLEARS_MAX		2
// The clip and the local coordinates, the clearing polygons, the squares and the draw end.
#define TABLES			(2 + CLEARS_MAX + SQUARES + 1)
#define REPEATS			8
#define ALL_MASKED		15
// ECD and SPD, every dot written: what libgame2d's polygon has (liblayer2d/draw_list.c's _PMOD_ECD_SPD).
#define CLEAR_PMOD		0x00C0
#define SQUARE_COLOR		RGB1555(1, 31, 24, 0)
#define ERASED_COLOR		RGB1555(1, 0, 0, 0)

// VDP1 User's Manual ST-013-R3: TVMR 0, 16 bits a dot (4.1, p. 36); FBCR's FCM 1, the buffers changed by hand and
// here never (4.2, p. 38); PTMR 1 starts the list on the write (4.3, p. 45); EDSR's CEF (4.6, p. 52).
#define TVMR_16BPP		0x0000
#define FBCR_MANUAL		0x0002
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
#define EDSR_CEF		0x0002
#define SETTLE_FIELDS		2
// A drawing that isn't over in 18 ms isn't timed.
#define TIMEOUT_TICKS		48000

// The two polygons' sum may be this far from twice one: a pass of the loop that waits for CEF, each time.
#define PASS_TICKS		16

typedef struct clear_case {
	const char *name;
	uint16_t top;		// the polygon's first row
	uint8_t polygons;
	uint16_t least;
	uint16_t most;
} clear_case_t;

enum { CASE_NONE, CASE_COVER, CASE_FULL, CASE_TWICE, CASE_COUNT };

static clear_case_t _cases[CASE_COUNT] = {
	[CASE_NONE]  = { .name = "none" },
	[CASE_COVER] = { .name = "cover", .polygons = 1 },
	[CASE_FULL]  = { .name = "full",  .polygons = 1 },
	[CASE_TWICE] = { .name = "twice", .polygons = 2 }
};

static vdp1_cmdt_t _tables[TABLES];

static void
_polygon_make(vdp1_cmdt_t *cmdt, int16_t x, int16_t y, int16_t right, int16_t bottom, rgb1555_t color)
{
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = CLEAR_PMOD };
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(right, y),
		INT16_VEC2_INITIALIZER(right, bottom),
		INT16_VEC2_INITIALIZER(x, bottom)
	};

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, color);
	vdp1_cmdt_vtx_set(cmdt, points);
}

// The case's list into VDP1 VRAM, from its first table.
static void
_list_write(const clear_case_t *c)
{
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);
	uint32_t n = 0;

	memset(_tables, 0, sizeof(_tables));
	vdp1_cmdt_system_clip_coord_set(&_tables[n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_tables[n++], clip);
	vdp1_cmdt_local_coord_set(&_tables[n]);
	vdp1_cmdt_vtx_local_coord_set(&_tables[n++], local);
#if !CONTROL
	for (uint32_t i = 0; i < c->polygons; i++) {
		_polygon_make(&_tables[n++], 0, c->top, SCREEN_LAST_X, SCREEN_LAST_Y, ERASED_COLOR);
	}
#else
	// The control: no polygon in any case, so none costs anything
	(void)c;
#endif
	for (uint32_t i = 0; i < SQUARES; i++) {
		const int16_t x = (i % SQUARES_A_ROW) * SQUARE_STEP;
		const int16_t y = SQUARE_TOP + ((i / SQUARES_A_ROW) * SQUARE_STEP);

		_polygon_make(&_tables[n++], x, y, x + SQUARE_SIDE - 1, y + SQUARE_SIDE - 1, SQUARE_COLOR);
	}
	vdp1_cmdt_end_set(&_tables[n++]);

	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const words = (const uint16_t *)_tables;

	for (uint32_t i = 0; i < (n * sizeof(vdp1_cmdt_t)) / sizeof(uint16_t); i++) {
		vram[i] = words[i];
	}
}

static void
_run(clear_case_t *c)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	uint16_t now = 0;

	_list_write(c);
	cpu_frt_count_set(0);
	vdp1->ptmr = PTMR_PLOT;
	do {
		now = cpu_frt_count_get();
	} while (((vdp1->edsr & EDSR_CEF) == 0) && (now < TIMEOUT_TICKS));
	vdp1->ptmr = PTMR_IDLE;

	c->least = (now < c->least) ? now : c->least;
	c->most = (now > c->most) ? now : c->most;
}

// The V blank's length, in ticks.
static uint16_t
_blank_measure(void)
{
	while (vdp2_tvmd_vblank_in()) {
	}
	while (!vdp2_tvmd_vblank_in()) {
	}
	cpu_frt_count_set(0);
	while (vdp2_tvmd_vblank_in()) {
	}

	return cpu_frt_count_get();
}

int
main(void)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	probe_begin("list_clear 0.1.0 (#844)");
	cpu_frt_init(PROBE_FRT_DIV);

	const uint16_t rows = vdp1_sync_erase_rows_get();

	_cases[CASE_COVER].top = (rows < SCREEN_HEIGHT) ? rows : SCREEN_LAST_Y;

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(ALL_MASKED);
	const uint16_t blank = _blank_measure();

	vdp1->ptmr = PTMR_IDLE;
	vdp1->tvmr = TVMR_16BPP;
	vdp1->fbcr = FBCR_MANUAL;
	for (uint32_t i = 0; i < SETTLE_FIELDS; i++) {
		(void)_blank_measure();
	}
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		_cases[k].least = UINT16_MAX;
	}
	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CASE_COUNT; k++) {
			_run(&_cases[k]);
		}
	}
	cpu_intc_mask_set(mask);

	const uint32_t none = _cases[CASE_NONE].least;

	probe_line("cycles, least and most of %u", REPEATS);
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		probe_line("%-5s %7lu %7lu over none %lu", _cases[k].name, (uint32_t)_cases[k].least * PROBE_TICK_CYCLES,
		    (uint32_t)_cases[k].most * PROBE_TICK_CYCLES, (_cases[k].least - none) * PROBE_TICK_CYCLES);
	}
	probe_line("cover is rows %u to %u", _cases[CASE_COVER].top, SCREEN_LAST_Y);
	probe_line("the V blank %lu", (uint32_t)blank * PROBE_TICK_CYCLES);

	const uint32_t full = _cases[CASE_FULL].least - none;
	const uint32_t second = _cases[CASE_TWICE].least - _cases[CASE_FULL].least;
	const bool drawn = (_cases[CASE_TWICE].most < TIMEOUT_TICKS) && (full > PASS_TICKS);

	probe_line("the second full one %lu", second * PROBE_TICK_CYCLES);
	probe_end(drawn && (second <= (full + PASS_TICKS)) && (full <= (second + PASS_TICKS)));
}

void
user_init(void)
{
	probe_video_init();
}
