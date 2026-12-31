/**
 *    Name:         main.c
 *    Description:  The disc that shows where Janus writes the V blank's erase (TVMR's VBE, #977): a small polygon that
 *                  moves every frame, in each phase of vdp1_vbe_test.h, with the pads read each field. After each
 *                  frame buffer change it looks at the polygon of the frame before in the buffer that comes back to be
 *                  drawn on: still there, the change came without its erase, and a game's sprites leave a trail.
 *                  sdk/tests/vdp1_vbe.py reads the native emulator's events, where each write of TVMR and FBCR has its
 *                  cycle, and what the disc writes to its debug port. On a console the screen says it.
 *    Version:      0.3.0
 *    Created:      22-12-2026
 *    Modified:     31-12-2026 (0.3.0: the TOP phase, #1263);
 *                  25-12-2026 (0.2.0: the EDGE phase, #1035)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "vdp1_vbe_test.h"

#define VERSION			"vdp1_vbe 0.3.0 (#977)"

// The screen, and the preamble's commands: system clip, user clip, local coordinates (vdp1_env_preamble_populate).
#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224
#define PREAMBLE_COUNT		3
// The polygon of a short list: MARK_SIZE dots a side at row MARK_Y, a slot further right each frame. Row 16 is among
// the 179 the V blank's erase reaches (vdp1_sync_erase_rows_get).
#define MARK_SIZE		16
#define MARK_Y			16
#define MARK_SLOTS		16
#define MARK_COLOR		RGB1555(1, 31, 31, 31)
// The frame buffer's dots a line, 16 bits each (ST-013-R3 Table 4.2, p. 36), and the erase's colour, vdp1_env's 0.
#define FB_WIDTH		512
#define ERASED			0x0000

// The V blanks a mode is given to settle before its phase, and the line a phase starts at, where a sync ends
// (vdp_sync.c's VDP1_CHANGE_DONE_LINE).
#define SETTLE_FIELDS		3
#define START_LINE		2
// A sync that hasn't ended in this many V-blank-ins is stuck: the slowest phase's takes 2.
#define STUCK_FIELDS		8
// The V-blank-in callback's own work before it asks for the commit, in lines: past the console's look at VBE (0.75 of
// a line in) whatever the pads' read before it took.
#define CALLBACK_LINES		2

// A field's lines on NTSC and its V blank's at 224 (ST-058-R2, TVMD's screen modes), and FRC's counts in two lines: a
// line is 1708 SH-2 cycles at 320 dots, and cpu_init leaves the FRT at a count every 8.
//? For NTSC: on PAL a field has 313 lines, and the phases would start and hold elsewhere.
#define FIELD_LINES		263
#define BLANK_LINES		(FIELD_LINES - SCREEN_HEIGHT)
#define FRC_TWO_LINES		427
// The same in dots: a line's, and an FRC count's, 4 cycles each.
#define LINE_DOTS		427
#define FRC_DOTS		2
// HCNT's count a bit up, and the dots from the V counter's step to its 0 (vdp_sync.c's VDP2_HCNT_STEP_DOTS).
#define HCNT_STEP_DOTS		0x50
#define HCNT_MASK		0x1FF

// The byte port the native's --mednafen-debug writes to a file.
#define MEDNAFEN_DEBUG_PORT	0x22100001UL
// A mark in the native's events: a read of the SCU's VER (vdp_sync's TEST_MARK). Two a phase, its start and its end.
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
#define FIRST_ROW		5

typedef struct vb_phase {
	const char *name;
	int8_t interval;
	vdp1_sync_change_t change;
	uint8_t list;
	uint8_t ask;
	uint8_t held;
	uint8_t fields;
	uint8_t late;
} vb_phase_t;

static const vb_phase_t _phases[] = {
#define PHASE_ENTRY(name, interval, change, list, ask, held, fields, late)	\
	{ #name, interval, change, list, ask, held, fields, late },
	VB_PHASES(PHASE_ENTRY)
#undef PHASE_ENTRY
};

static_assert((sizeof(_phases) / sizeof(_phases[0])) == VB_PHASE_COUNT);

// What a phase gave: its fields, Janus's late count, and the frames whose change left the frame before in the buffer.
typedef struct vb_result {
	uint32_t fields;
	uint32_t late;
	uint32_t kept;
} vb_result_t;

static vb_result_t _results[VB_PHASE_COUNT];

// The V-blank-ins since the start, and the callback's order to ask for the commit.
static volatile uint32_t _fields;
static volatile bool _callback_ask;

static vdp1_cmdt_list_t *_short_list;
static vdp1_cmdt_list_t *_late_list;

// ---------- Time ----------

// By FRC and not by the V counter: each read of the VDP2 would be a line of the native's events, thousands a frame.
static void
_lines_delay(uint32_t lines)
{
	const uint16_t start = cpu_frt_count_get();
	const uint16_t counts = (uint16_t)((lines * FRC_TWO_LINES) / 2);

	while ((uint16_t)(cpu_frt_count_get() - start) < counts) {
	}
}

static void
_fields_wait(uint32_t fields)
{
	const uint32_t start = _fields;

	while ((_fields - start) < fields) {
	}
}

// From the display.
static void
_line_wait(uint16_t line)
{
	vdp2_tvmd_extern_latch();

	const uint16_t now = vdp2_tvmd_vcount_get();

	if (now < line) {
		_lines_delay(line - now);
	}
}

// Every interrupt masked over the next count V-blank-ins, as a program's own critical section would hold them.
static void
_vblank_ins_hold(uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		if (k == 0) {
			_line_wait(VB_HOLD_LINE);
		} else {
			_lines_delay(FIELD_LINES - VB_HOLD_LINES);
		}

		const uint32_t sr_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		_lines_delay(VB_HOLD_LINES);
		cpu_intc_mask_set(sr_mask);
	}
}

// The next V-blank-in, held until `dots` dots into its blank and let go with nothing in the cache: its handler starts
// there and fetches its code, the slowest it can be.
static void
_vblank_in_edge(uint32_t dots)
{
	_line_wait(VB_HOLD_LINE);

	const uint32_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	vdp2_tvmd_extern_latch();

	const uint16_t start = cpu_frt_count_get();
	const uint32_t dot = ((vdp2_tvmd_hcount_get() >> 1) + HCNT_STEP_DOTS) & HCNT_MASK;
	const uint32_t left = ((SCREEN_HEIGHT - vdp2_tvmd_vcount_get()) * LINE_DOTS) - dot;
	const uint16_t counts = (uint16_t)((left + dots) / FRC_DOTS);

	cpu_cache_purge();
	while ((uint16_t)(cpu_frt_count_get() - start) < counts) {
	}
	cpu_intc_mask_set(sr_mask);
}

// Up to `dots` dots before the next display's line 0. From the display, with the interrupts as they are: its V blank's handlers run.
static void
_display_top_wait(uint32_t dots)
{
	vdp2_tvmd_extern_latch();

	const uint16_t start = cpu_frt_count_get();
	const uint32_t dot = ((vdp2_tvmd_hcount_get() >> 1) + HCNT_STEP_DOTS) & HCNT_MASK;
	const uint32_t left = ((FIELD_LINES - vdp2_tvmd_vcount_get()) * LINE_DOTS) - dot;
	const uint16_t counts = (uint16_t)((left - dots) / FRC_DOTS);

	while ((uint16_t)(cpu_frt_count_get() - start) < counts) {
	}
}

// ---------- The lists ----------

static void
_polygon_set(vdp1_cmdt_t *cmdt, int16_t x, int16_t y, int16_t width, int16_t height)
{
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(x + width - 1, y),
		INT16_VEC2_INITIALIZER(x + width - 1, y + height - 1),
		INT16_VEC2_INITIALIZER(x, y + height - 1)
	};

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, MARK_COLOR);
	vdp1_cmdt_vtx_set(cmdt, points);
}

static vdp1_cmdt_list_t *
_list_alloc(uint32_t polygons)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(PREAMBLE_COUNT + polygons + 1);

	vdp1_env_preamble_populate(list->cmdts, &env_coords);

	for (uint32_t k = 0; k < polygons; k++) {
		_polygon_set(&list->cmdts[PREAMBLE_COUNT + k], 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
	}

	vdp1_cmdt_end_set(&list->cmdts[PREAMBLE_COUNT + polygons]);

	list->count = PREAMBLE_COUNT + polygons + 1;

	return list;
}

static int16_t
_mark_x(uint32_t frame)
{
	return (int16_t)((frame % MARK_SLOTS) * MARK_SIZE);
}

// Whether the frame's polygon is in the frame buffer being drawn, at its middle dot.
static bool
_mark_kept(uint32_t frame)
{
	const uint32_t dot = ((MARK_Y + (MARK_SIZE / 2)) * FB_WIDTH) + _mark_x(frame) + (MARK_SIZE / 2);

	return (*(volatile uint16_t *)VDP1_FB(dot * 2) != ERASED);
}

// ---------- The phases ----------

static void
_vblank_in(void *work)
{
	(void)work;

	_fields++;

	if (_callback_ask) {
		_callback_ask = false;

		_lines_delay(CALLBACK_LINES);
		vdp2_sync();
	}
}

// One frame, as a program's loop has it. False if its sync stays unfinished.
static bool
_frame(const vb_phase_t *phase, uint32_t frame)
{
	const uint32_t start = _fields;
	vdp1_cmdt_list_t * const list = (phase->list == VB_LIST_LATE) ? _late_list : _short_list;

	if (phase->list == VB_LIST_SHORT) {
		_polygon_set(&list->cmdts[PREAMBLE_COUNT], _mark_x(frame), MARK_Y, MARK_SIZE, MARK_SIZE);
	}

	_callback_ask = (phase->ask == VB_ASK_CALLBACK);

	vdp1_sync_cmdt_list_put(list, 0);
	vdp1_sync_render();
	vdp1_sync();

	if (phase->ask == VB_ASK_ENDED) {
		_lines_delay(VB_ENDED_LINES);
	}
	if (phase->ask == VB_ASK_TOP) {
		_display_top_wait(VB_TOP_LEAD_DOTS - (frame * VB_TOP_DOTS));
	}
	if ((phase->ask == VB_ASK_SYNC) || (phase->ask == VB_ASK_ENDED) || (phase->ask == VB_ASK_TOP)) {
		vdp2_sync();
	}

	if (phase->held == VB_HELD_EDGE) {
		_vblank_in_edge(frame * VB_EDGE_DOTS);
	} else {
		_vblank_ins_hold(phase->held);
	}

	while (vdp1_sync_busy()) {
		if ((_fields - start) >= STUCK_FIELDS) {
			return false;
		}
	}

	(void)smpc_peripheral_process();

	return true;
}

static uint32_t
_phase_frames(const vb_phase_t *phase)
{
	if (phase->held == VB_HELD_EDGE) {
		return VB_EDGE_FRAMES;
	}

	return (phase->ask == VB_ASK_TOP) ? VB_TOP_FRAMES : VB_FRAMES;
}

static bool
_phase_run(uint32_t p)
{
	const vb_phase_t * const phase = &_phases[p];
	vb_result_t * const result = &_results[p];

	vdp1_sync_interval_set(phase->interval);
	vdp1_sync_change_set(phase->change);

	_fields_wait(SETTLE_FIELDS);
	_lines_delay(BLANK_LINES + START_LINE);

	TEST_MARK();

	const uint32_t start = _fields;

	for (uint32_t frame = 0; frame < _phase_frames(phase); frame++) {
		if (!_frame(phase, frame)) {
			return false;
		}

		// The change has just brought back the buffer that was on the screen, with the frame before in it unless
		// the change erased it
		if ((frame > 0) && _mark_kept(frame - 1)) {
			result->kept++;
		}
	}

	TEST_MARK();

	result->fields = _fields - start;
	result->late = vdp1_sync_change_late_get();

	return true;
}

// ---------- What it says ----------

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

static void
_log(uint32_t phases)
{
	char line[96];

	for (uint32_t p = 0; p < phases; p++) {
		snprintf(line, sizeof(line), "phase %s fields %lu late %lu kept %lu\n", _phases[p].name,
		    (unsigned long)_results[p].fields, (unsigned long)_results[p].late, (unsigned long)_results[p].kept);
		_print(line);
	}

	_print((phases == VB_PHASE_COUNT) ? "done\n" : "stuck\n");
}

static void
_page(uint32_t phases)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION AT(3, 1) "phase      fields  late  kept");

	bool right = (phases == VB_PHASE_COUNT);

	for (uint32_t p = 0; p < phases; p++) {
		const vb_phase_t * const phase = &_phases[p];
		const vb_result_t * const result = &_results[p];
		const uint32_t frames = _phase_frames(phase);
		const bool counted = (phase->held == VB_HELD_EDGE) ?
		    ((result->fields == (frames + result->late)) && (result->late != 0) && (result->late < frames)) :
		    ((result->fields == (phase->fields * frames)) && (result->late == (phase->late * frames)));
		const bool ok = counted && (result->kept == 0);

		right = right && ok;

		dbgio_printf(ROW_AT "%-10s %6lu %5lu %5lu  %s", (unsigned long)(FIRST_ROW + p), phase->name,
		    (unsigned long)result->fields, (unsigned long)result->late, (unsigned long)result->kept,
		    ok ? "ok" : "NO");
	}

	if (phases != VB_PHASE_COUNT) {
		dbgio_printf(ROW_AT "%s: its sync never ended", (unsigned long)(FIRST_ROW + phases), _phases[phases].name);
	}

	dbgio_printf(ROW_AT "%s", (unsigned long)(FIRST_ROW + VB_PHASE_COUNT + 1), right ? "ALL OK" : "NOT OK");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

int
main(void)
{
	uint32_t phases = 0;

	vdp2_sync();
	vdp2_sync_wait();

	_short_list = _list_alloc(1);
	_late_list = _list_alloc(VB_LATE_POLYGONS);

	smpc_peripheral_init();
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	while ((phases < VB_PHASE_COUNT) && _phase_run(phases)) {
		phases++;
	}

	_log(phases);
	_page(phases);

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
