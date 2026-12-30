/**
 *    Name:         main.c
 *    Description:  The VDP1 late disc (#1211): Janus's variable mode with lists that end from before the V-blank-in to
 *                  past the V blank, with vdp1_sync_late_set() off and on, and the change held for the commit both
 *                  ways; then runs of heavy lists back to back, off and on. Every list draws a mark of its own, and
 *                  its fillers write 0, so a buffer that wasn't cleared shows the marks of older lists. The times are
 *                  on the screen for a console and in VDP2 VRAM for sdk/tests/vdp1_late.py, which also compares the
 *                  pictures of the discs' frames. LT_COVER chooses the lists' cover: the polygon
 *                  vdp1_sync_late_set() grows, or none with the program saying they clear themselves (the control of
 *                  the pictures' check). LT_OPTION 0 never sets the option: the reference of the pictures, and the
 *                  control of the fields. LT_LINES is the screen's height.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_late_test.h"

#define LT_COVER_POLYGON 0
#define LT_COVER_NONE    1

#ifndef LT_COVER
#define LT_COVER LT_COVER_POLYGON
#endif

/* 0 on the reference disc, whose pictures are every list's as today's: the option is never set */
#ifndef LT_OPTION
#define LT_OPTION 1
#endif

#ifndef LT_LINES
#define LT_LINES 224
#endif

#define VERSION "vdp1_late 0.1.0 (#1211)"

#define SCREEN_WIDTH   (320)
/* The preamble's commands: system clip, user clip, local coords */
#define PREAMBLE_COUNT (3)
#define COVER_INDEX    (PREAMBLE_COUNT)
#define MARK_INDEX     (PREAMBLE_COUNT + 1)
#define FILLER_INDEX   (PREAMBLE_COUNT + 2)
/* The fillers write 0 over rows no mark reaches: they cost time and show nothing */
#define FILLER_TOP     (176)
#define FILLER_ROWS    (8)
#define FILLER_MAX     (400)
#define MARK_SIZE      (6)
#define MARK_PITCH     (10)
#define MARK_COLUMNS   (32)
#define MARK_ROWS      (16)
#define MARK_COLOR     RGB1555(1, 31, 31, 31)
#define COLOR_BACK     RGB1555(1,  0,  0,  0)
/* The back screen's words for VDP1_SYNC_CHANGE_TOGETHER: each frame's commit points at its own */
#define BACK_COUNT     (8)
#define BACK_ADDR(n)   VDP2_VRAM_ADDR(3, 0x01FFE0 + (2 * (n)))
/* Past the last trial, before the page: the script cuts the pictures where this one starts */
#define MARKER_COLOR   RGB1555(1, 31,  0, 31)
#define MARKER_FIELDS  (80)
#define SETTLE_FIELDS  (4)

#define STRINGIFY(x) #x
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR        "\x1b[2J"

static volatile uint32_t _fields;
/* The field the last commit was applied in */
static volatile uint32_t _commit_field;
/* The last draw end */
static volatile uint16_t _end_frc;

static vdp1_cmdt_t _cmdts[FILLER_INDEX + FILLER_MAX + 1] __aligned(32);
static uint32_t _record[LT_RECORD_WORDS];

/* A field and the FRC ticks a line of it takes, measured */
static uint32_t _field_ticks;
static uint32_t _field_lines;

static void
_vblank_in(void *work)
{
	(void)work;

	_fields++;
}

static void
_vblank_in_after(void *work)
{
	(void)work;

	if (vdp2_sync_committed()) {
		_commit_field = _fields;
	}
}

/* vdp1_sync_late_t's committed */
static void
_committed(void *work)
{
	(void)work;

	_commit_field = _fields;
}

/* The program's sprite draw end handler, set before the option: Janus's calls it */
static void
_sprite_end(void)
{
	_end_frc = cpu_frt_count_get();
}

static void
_field_next_wait(void)
{
	const uint32_t f = _fields;

	while (_fields == f) {
	}
}

/* The FRC at the next V-blank-in's start: interrupts masked over it, so no handler comes first */
static uint16_t
_blank_in_frc(void)
{
	/* Back in the display, and near its end, with interrupts on */
	while (vdp2_tvmd_vblank_in()) {
	}

	while (vdp2_tvmd_vcount_get() < (LT_LINES - 16)) {
		vdp2_tvmd_extern_latch();
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	while (!vdp2_tvmd_vblank_in()) {
	}

	const uint16_t frc = cpu_frt_count_get();

	cpu_intc_mask_set(mask);

	return frc;
}

static void
_frc_wait(uint16_t from, uint32_t ticks)
{
	while ((uint16_t)(cpu_frt_count_get() - from) < ticks) {
	}
}

static uint32_t
_lines_ticks(int32_t lines)
{
	return (uint32_t)((lines * (int32_t)_field_ticks) / (int32_t)_field_lines);
}

/* The mark number n: one of its own for each list, and no two on the screen at the same dots */
static void
_mark_set(uint32_t n)
{
	const uint32_t mark = n % (MARK_COLUMNS * MARK_ROWS);
	const int16_t x = (int16_t)((mark % MARK_COLUMNS) * MARK_PITCH);
	const int16_t y = (int16_t)((mark / MARK_COLUMNS) * MARK_PITCH);
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(x + MARK_SIZE - 1, y),
		INT16_VEC2_INITIALIZER(x + MARK_SIZE - 1, y + MARK_SIZE - 1),
		INT16_VEC2_INITIALIZER(x, y + MARK_SIZE - 1)
	};

	vdp1_cmdt_vtx_set(&_cmdts[MARK_INDEX], points);
}

/* The list: the preamble, the cover, the mark number n and the fillers. Returns its count */
static uint16_t
_list_make(uint32_t n, uint32_t fillers)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, LT_LINES - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, LT_LINES - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t filler_points[] = {
		INT16_VEC2_INITIALIZER(0, FILLER_TOP),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, FILLER_TOP),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, FILLER_TOP + FILLER_ROWS - 1),
		INT16_VEC2_INITIALIZER(0, FILLER_TOP + FILLER_ROWS - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

	vdp1_env_preamble_populate(_cmdts, &env_coords);

	if (LT_COVER == LT_COVER_POLYGON) {
		vdp1_sync_erase_cover_set(&_cmdts[COVER_INDEX], INT16_VEC2(0, 0));
	} else {
		/* In the cover's place, a command that draws nothing */
		vdp1_cmdt_local_coord_set(&_cmdts[COVER_INDEX]);
		vdp1_cmdt_vtx_local_coord_set(&_cmdts[COVER_INDEX], INT16_VEC2(0, 0));
	}

	vdp1_cmdt_polygon_set(&_cmdts[MARK_INDEX]);
	vdp1_cmdt_draw_mode_set(&_cmdts[MARK_INDEX], draw_mode);
	vdp1_cmdt_color_set(&_cmdts[MARK_INDEX], MARK_COLOR);
	_mark_set(n);

	for (uint32_t k = 0; k < fillers; k++) {
		vdp1_cmdt_t * const cmdt = &_cmdts[FILLER_INDEX + k];

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
		vdp1_cmdt_color_set(cmdt, RGB1555(0, 0, 0, 0));
		vdp1_cmdt_vtx_set(cmdt, filler_points);
	}

	vdp1_cmdt_end_set(&_cmdts[FILLER_INDEX + fillers]);

	return (uint16_t)(FILLER_INDEX + fillers + 1);
}

/* Draws a list of `fillers` in the display from line 16 and returns its draw's FRC ticks */
static uint32_t
_draw_time(uint32_t fillers)
{
	const uint16_t count = _list_make(0, fillers);

	vdp1_sync_cmdt_put(_cmdts, count, 0);
	_field_next_wait();
	vdp2_tvmd_vcount_wait(16);

	const uint16_t start = cpu_frt_count_get();

	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	return (uint16_t)(_end_frc - start);
}

/* The fillers for a draw of `lines` lines' time */
static uint32_t
_fillers_for(uint32_t lines)
{
	static uint32_t few;
	static uint32_t many;

	if (many == 0) {
		few = _draw_time(8);
		many = _draw_time(72);
	}

	const uint32_t ticks = _lines_ticks((int32_t)lines);
	const uint32_t per = (many - few) / 64;
	const uint32_t n = (ticks > few) ? (8 + ((ticks - few) / per)) : 0;

	return (n < FILLER_MAX) ? n : FILLER_MAX;
}

static void
_commit(void)
{
	vdp2_sync();
}

static void
_phase_set(uint32_t phase)
{
	const vdp1_sync_late_t late = {
		.cover_index  = (LT_COVER == LT_COVER_POLYGON) ? COVER_INDEX : VDP1_SYNC_LATE_SELF_CLEARING,
		.cover_origin = INT16_VEC2_INITIALIZER(0, 0),
		.commit_lines = 1,
		.committed    = _committed
	};

	vdp1_sync_wait();
	vdp2_sync_wait();

	vdp1_sync_late_set(((phase == LT_PHASE_OFF) || !LT_OPTION) ? NULL : &late);
	vdp1_sync_change_set((phase == LT_PHASE_COMMIT) ? VDP1_SYNC_CHANGE_COMMIT :
	    ((phase == LT_PHASE_TOGETHER) ? VDP1_SYNC_CHANGE_TOGETHER : VDP1_SYNC_CHANGE_DRAWN));
}

/* A list drawn at once, with no fillers: the measured one after it has the cover and the buffer of any other */
static void
_throwaway(uint32_t phase, uint32_t n)
{
	const uint16_t count = _list_make(n, 0);

	vdp1_sync_cmdt_put(_cmdts, count, 0);
	_field_next_wait();
	/* In the display: ended in the V blank, its own change would be a late one */
	vdp2_tvmd_vcount_wait(16);
	vdp1_sync_render();
	vdp1_sync();

	if (phase >= LT_PHASE_COMMIT) {
		_commit();
	}

	vdp1_sync_wait();
	vdp2_sync_wait();
}

/* One trial: the list's draw ends about `offset` lines from a V-blank-in */
static void
_trial(uint32_t phase, uint32_t index, int32_t offset, uint32_t n, uint32_t fillers, uint32_t draw)
{
	uint32_t * const r = &_record[LT_W_TRIAL + (((phase * LT_TRIALS_MAX) + index) * LT_T_WORDS)];

	_throwaway(phase, n);

	const uint16_t count = _list_make(n + 1, fillers);

	vdp1_sync_cmdt_put(_cmdts, count, 0);

	const uint16_t t0 = _blank_in_frc();
	const uint32_t f0 = _fields;
	const uint32_t blanks = vdp1_sync_change_blank_get();
	const uint16_t target = (uint16_t)(t0 + _field_ticks + _lines_ticks(offset));

	_frc_wait(t0, (uint16_t)(target - draw - t0));

	_commit_field = LT_NONE;

	vdp1_sync_render();
	vdp1_sync();

	if (phase >= LT_PHASE_COMMIT) {
		if (phase == LT_PHASE_TOGETHER) {
			vdp2_scrn_back_color_set(BACK_ADDR(n % BACK_COUNT), RGB1555(1, 0, 0, 1 + (n % BACK_COUNT)));
		}

		_commit();
	}

	vdp1_sync_wait();

	const uint32_t change = _fields;

	vdp2_sync_wait();

	r[LT_T_END] = (uint32_t)(int32_t)(int16_t)(_end_frc - (uint16_t)(t0 + _field_ticks));
	r[LT_T_FIELDS] = change - f0;
	r[LT_T_BLANK] = vdp1_sync_change_blank_get() - blanks;
	r[LT_T_COMMIT] = (_commit_field == LT_NONE) ? LT_NONE : (_commit_field - f0);
}

/* LT_RUN_LISTS heavy lists, each put, drawn and synced as soon as the one before has changed. Returns the fields */
static uint32_t
_run(uint32_t fillers)
{
	/* Made once: the time between a change and the next draw is the put's */
	const uint16_t count = _list_make(0, fillers);

	vdp1_sync_wait();
	_field_next_wait();
	vdp2_tvmd_vcount_wait(0);

	const uint32_t f0 = _fields;

	for (uint32_t i = 0; i < LT_RUN_LISTS; i++) {
		_mark_set(i);

		vdp1_sync_cmdt_put(_cmdts, count, 0);
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}

	return _fields - f0;
}

static void
_record_write(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(2, LT_RECORD_OFFSET - 0x40000);

	_record[LT_W_MAGIC] = LT_MAGIC;
	_record[LT_W_LINES] = LT_LINES;
	_record[LT_W_END] = LT_DONE;

	for (uint32_t i = 0; i < LT_RECORD_WORDS; i++) {
		record[i] = _record[i];
	}
}

/* The latest end, in lines after the V-blank-in, that took one field fewer than one without the option */
static void
_page_show(uint32_t trials)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "%s %u lines", (_record[LT_W_PAL] != 0) ? "PAL" : "NTSC", (unsigned int)LT_LINES);
	dbgio_printf(AT(3, 1) "line  off on com tog (fields)");

	for (uint32_t i = 0, row = 4; (i < trials) && (row < 22); i += 2, row++) {
		const int32_t offset = LT_OFFSET_FIRST + (int32_t)(i * LT_OFFSET_STEP);

		dbgio_printf("\x1b[%lu;1H%4li", (unsigned long)row, (long)offset);

		for (uint32_t p = 0; p < LT_PHASE_COUNT; p++) {
			dbgio_printf(" %3lu",
			    (unsigned long)_record[LT_W_TRIAL + (((p * LT_TRIALS_MAX) + i) * LT_T_WORDS) + LT_T_FIELDS]);
		}
	}

	for (uint32_t i = 0; i < LT_RUNS; i++) {
		const uint32_t * const r = &_record[LT_W_RUNS + (i * LT_RUN_WORDS)];

		dbgio_printf("\x1b[%lu;1Hrun %lu: off %lu on %lu taken %lu", (unsigned long)(23 + i), (unsigned long)i,
		    (unsigned long)r[0], (unsigned long)r[1], (unsigned long)r[2]);
	}

	dbgio_printf(AT(27, 1) "complete!");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

int
main(void)
{
	static const uint32_t extra[LT_RUNS] = { LT_RUN_EXTRA_0, LT_RUN_EXTRA_1, LT_RUN_EXTRA_2 };
	uint32_t n = 0;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	/* The display on: with TVMD's DISP 0, TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p. 21) */
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	{
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
		scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
		cpu_intc_mask_set(mask);
	}

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp_sync_vblank_in_after_set(_vblank_in_after, NULL);

	vdp1_sync_interval_set(-1);

	for (uint32_t f = 0; f < SETTLE_FIELDS; f++) {
		_field_next_wait();
	}

	_record[LT_W_PAL] = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? 1 : 0;
	_field_lines = (_record[LT_W_PAL] != 0) ? 313 : 263;

	const uint16_t first = _blank_in_frc();

	_field_ticks = (uint16_t)(_blank_in_frc() - first);

	_record[LT_W_FIELD_TICKS] = _field_ticks;
	_record[LT_W_FIELD_LINES] = _field_lines;

	/* The sweep */
	const int32_t blank = (int32_t)(_field_lines - LT_LINES);
	uint32_t trials = (uint32_t)((blank + LT_OFFSET_PAST - LT_OFFSET_FIRST) / LT_OFFSET_STEP) + 1;

	if (trials > LT_TRIALS_MAX) {
		trials = LT_TRIALS_MAX;
	}

	_record[LT_W_TRIALS] = trials;

	/* Half a screen's time of drawing, so every start is in the display */
	const uint32_t sweep_fillers = _fillers_for(LT_LINES / 2);
	const uint32_t sweep_draw = _draw_time(sweep_fillers);

	for (uint32_t phase = 0; phase < LT_PHASE_COUNT; phase++) {
		_phase_set(phase);

		for (uint32_t i = 0; i < trials; i++) {
			_trial(phase, i, LT_OFFSET_FIRST + (int32_t)(i * LT_OFFSET_STEP), n, sweep_fillers, sweep_draw);
			n += 2;
		}
	}

	/* The runs of heavy lists */
	for (uint32_t i = 0; i < LT_RUNS; i++) {
		uint32_t * const r = &_record[LT_W_RUNS + (i * LT_RUN_WORDS)];
		/* The draws are timed with no commit to wait for */
		_phase_set(LT_PHASE_OFF);

		const uint32_t fillers = _fillers_for(LT_LINES + extra[i]);

		r[3] = _draw_time(fillers);

		_phase_set(LT_PHASE_OFF);
		r[0] = _run(fillers);
		_phase_set(LT_PHASE_ON);
		r[1] = _run(fillers);
		r[2] = vdp1_sync_change_blank_get();
	}

	_phase_set(LT_PHASE_OFF);
	vdp1_sync_wait();

	vdp2_scrn_back_color_set(BACK_ADDR(0), MARKER_COLOR);
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t f = 0; f < MARKER_FIELDS; f++) {
		_field_next_wait();
	}

	vdp2_scrn_back_color_set(BACK_ADDR(1), COLOR_BACK);
	_record_write();
	/* The last list's mark off the page */
	vdp2_sprite_priority_set(0, 0);
	_page_show(trials);

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    (LT_LINES == 240) ? VDP2_TVMD_VERT_240 : VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_ADDR(1), COLOR_BACK);
	vdp1_env_default_set();
	/* The sprites on the screen: the marks are what the pictures' check looks at */
	vdp2_sprite_priority_set(0, 6);
	vdp2_tvmd_display_set();
}
