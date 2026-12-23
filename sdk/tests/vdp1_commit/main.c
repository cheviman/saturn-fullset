/**
 *    Name:         main.c
 *    Description:  The VDP1 commit disc (#906): lists synced in Janus's variable mode, and a VDP2 commit asked for 0,
 *                  1 or 2 fields after the list ends, while a late list still draws, or in the render callback; the
 *                  V blank each frame buffer change comes in, seen by a mark in the frame buffer being drawn, against
 *                  its commit's. CM_CHANGE chooses Janus's change: VDP1_SYNC_CHANGE_COMMIT, or VDP1_SYNC_CHANGE_DRAWN
 *                  on the control disc. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_commit.py.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     22-12-2026 (#977: the late changes a pass, and the callback's commit a blank later when it's late)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_commit_test.h"

#ifndef CM_CHANGE
#define CM_CHANGE VDP1_SYNC_CHANGE_COMMIT
#endif

#define VERSION "vdp1_commit 0.2.0 (#906)"

/* The screen's visible area */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* The preamble's commands: system clip, user clip, local coords, which vdp1_env_preamble_populate() writes
 * (vdp1_env.c) */
#define PREAMBLE_COUNT (3)
/* The short list's polygon: SHORT_SIZE by SHORT_SIZE at (8, 8), small enough to end in the same field */
#define SHORT_SIZE    (16)
/* The V-blank-ins after vdp1_sync_interval_set and vdp1_sync_change_set before the first pass */
#define SETTLE_FIELDS (4)
/* A polygon's colour, RGB1555's white */
#define POLYGON_COLOR RGB1555(1, 31, 31, 31)

/* The page's escapes, as vdp1_change/main.c's */
#define STRINGIFY(x) #x
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR        "\x1b[2J"
#define ROW_AT       "\x1b[%lu;1H"
#define FIRST_ROW    (5)

/* ---------- The pass table ---------- */

typedef struct cm_type {
	const char *name;
	uint8_t delay;
	uint8_t list;
	uint8_t ask;
} cm_type_t;

#define TYPE(name, delay, list, ask) { #name, delay, list, ask },

static const cm_type_t _types[CM_TYPE_COUNT] = {
	CM_TYPES(TYPE)
};

/* ---------- State ---------- */

/* The V-blank-ins counted by the V-blank-in callback since vdp_sync_vblank_in_set */
static volatile uint32_t _fields;
/* The pass running */
static volatile uint32_t _pass;
/* False until the first pass starts: the mark is still read and rewritten, but no change is recorded and _changes not
 * counted */
static volatile bool _counting;
/* The value last written to the mark */
static volatile uint32_t _mark;
/* The render callbacks and the changes the mark saw while counting */
static volatile uint32_t _callbacks;
static volatile uint32_t _changes;
/* The render callback asks for the commit */
static volatile bool _callback_ask;
/* The value written to SCXIN0 at each ask */
static volatile uint16_t _asked;
/* Each pass's words (CM_P_*) */
static volatile uint32_t _record[CM_PASS_COUNT][CM_PASS_WORDS];

static vdp1_cmdt_list_t *_short_list;
static vdp1_cmdt_list_t *_late_list;

/* ---------- The mark ---------- */

/* Writes a new value at the mark (CM_MARK_OFFSET, outside the display and the lists' clip, so only the CPU writes it),
 * the method of sdk/tests/vdp1_change (#604): a change of the frame buffers comes at a VBLANK-OUT, and the next
 * V-blank-in's read of the mark sees it */
static void
_mark_write(void)
{
	_mark = CM_MARK_BASE + ((_mark + 1) & 0xFFFF);

	*(volatile uint32_t *)VDP1_FB(CM_MARK_OFFSET) = _mark;
}

/* ---------- The handlers ---------- */

/* The V-blank-in callback (vdp_sync_vblank_in_set), called by Janus after its VDP1 step and the render callback,
 * before the VDP2 commit */
static void
_vblank_in(void *work)
{
	(void)work;

	_fields++;

	if (*(volatile uint32_t *)VDP1_FB(CM_MARK_OFFSET) != _mark) {
		/* A change came at the VBLANK-OUT of blank _fields - 1 */
		if (_counting) {
			_changes++;

			if (_record[_pass][CM_P_CHANGE] == CM_NONE) {
				_record[_pass][CM_P_CHANGE] = _fields - 1;
			}

			_record[_pass][CM_P_CHANGES]++;
		}

		_mark_write();
	}
}

/* SCXIN0 is NBG0's horizontal screen scroll's integer part (VDP2 User's Manual ST-058-R2, the register map), NBG0 is
 * off so it shows nothing; the commit is what matters, and the commit's V-blank-in is the one after the ask's
 * (vdp2_sync's) */
static void
_ask(uint32_t commit)
{
	_record[_pass][CM_P_COMMIT] = commit;

	_asked++;

	vdp2_regs_word_set(SCXIN0, _asked);

	vdp2_sync();
}

/* The render callback (vdp1_sync_render_set), called by Janus's V-blank-in handler before _vblank_in runs, so the
 * V-blank-in calling it is _fields + 1 */
static void
_render(void *work)
{
	(void)work;

	_callbacks++;

	if (_callback_ask) {
		_callback_ask = false;

		/* A vdp2_sync() asked for here is committed by this V-blank-in (#617) */
		_ask(_fields + 1);
	}
}

/* The SCU's sprite draw end interrupt, raised when a list's drawing ends (#387) */
static void
_sprite_end(void)
{
	if (_counting && (_record[_pass][CM_P_END] == CM_NONE)) {
		_record[_pass][CM_P_END] = _fields + 1;
	}
}

/* ---------- The lists ---------- */

static void
_lists_init(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t short_points[] = {
		INT16_VEC2_INITIALIZER(8, 8),
		INT16_VEC2_INITIALIZER(8 + SHORT_SIZE - 1, 8),
		INT16_VEC2_INITIALIZER(8 + SHORT_SIZE - 1, 8 + SHORT_SIZE - 1),
		INT16_VEC2_INITIALIZER(8, 8 + SHORT_SIZE - 1)
	};
	static const int16_vec2_t late_points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, 0),
		INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		INT16_VEC2_INITIALIZER(0, SCREEN_HEIGHT - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	uint32_t k;

	_short_list = vdp1_cmdt_list_alloc(PREAMBLE_COUNT + 2);

	vdp1_env_preamble_populate(_short_list->cmdts, &env_coords);

	vdp1_cmdt_polygon_set(&_short_list->cmdts[PREAMBLE_COUNT]);
	vdp1_cmdt_draw_mode_set(&_short_list->cmdts[PREAMBLE_COUNT], draw_mode);
	vdp1_cmdt_color_set(&_short_list->cmdts[PREAMBLE_COUNT], POLYGON_COLOR);
	vdp1_cmdt_vtx_set(&_short_list->cmdts[PREAMBLE_COUNT], short_points);

	vdp1_cmdt_end_set(&_short_list->cmdts[PREAMBLE_COUNT + 1]);

	_short_list->count = PREAMBLE_COUNT + 2;

	_late_list = vdp1_cmdt_list_alloc(PREAMBLE_COUNT + CM_LATE_POLYGONS + 1);

	vdp1_env_preamble_populate(_late_list->cmdts, &env_coords);

	for (k = PREAMBLE_COUNT; k < (PREAMBLE_COUNT + CM_LATE_POLYGONS); k++) {
		vdp1_cmdt_polygon_set(&_late_list->cmdts[k]);
		vdp1_cmdt_draw_mode_set(&_late_list->cmdts[k], draw_mode);
		vdp1_cmdt_color_set(&_late_list->cmdts[k], POLYGON_COLOR);
		vdp1_cmdt_vtx_set(&_late_list->cmdts[k], late_points);
	}

	vdp1_cmdt_end_set(&_late_list->cmdts[PREAMBLE_COUNT + CM_LATE_POLYGONS]);

	_late_list->count = PREAMBLE_COUNT + CM_LATE_POLYGONS + 1;
}

/* ---------- The passes ---------- */

/* Waits for the next V-blank-in */
static void
_field_next_wait(void)
{
	const uint32_t f = _fields;

	while (_fields == f) {
	}
}

/* Runs pass `pass`: syncs its list, asks for its commit by the type's delay or in the render callback, and waits for
 * its sync to end. Returns false if the sync stays unfinished */
static bool
_pass_run(uint32_t pass)
{
	const cm_type_t * const t = &_types[pass % CM_TYPE_COUNT];
	const uint32_t late = vdp1_sync_change_late_get();
	uint32_t sync_field;

	/* The field after the last sync's end, whose V-blank-in read the last change's mark */
	_field_next_wait();

	vdp2_tvmd_vcount_wait(t->list == CM_LIST_LATE ? CM_LATE_LINE : CM_SHORT_LINE);

	/* Not masked: vdp1_sync_render() waits for the list's transfer, which the SCU DMA's end interrupt marks. The
	 * line waited for keeps the V-blank-in away: the put, render and sync take a few lines, and CM_LATE_LINE is
	 * 40 lines before the V blank */
	_pass = pass;
	_counting = true;
	_record[pass][CM_P_SYNC] = _fields;
	_callback_ask = (t->ask == CM_ASK_CALLBACK);

	sync_field = _fields;

	vdp1_sync_cmdt_list_put(t->list == CM_LIST_LATE ? _late_list : _short_list, 0);
	vdp1_sync_render();
	vdp1_sync();

	if (t->ask == CM_ASK_PROGRAM) {
		while (_fields < (sync_field + t->delay)) {
		}

		{
			const uint8_t cpu_mask = cpu_intc_mask_get();

			cpu_intc_mask_set(15);

			_ask(_fields + 1);

			cpu_intc_mask_set(cpu_mask);
		}
	}

	while (vdp1_sync_busy() && ((_fields - sync_field) < CM_STUCK_FIELDS)) {
	}

	_record[pass][CM_P_LATE] = vdp1_sync_change_late_get() - late;

	return !vdp1_sync_busy();
}

/* ---------- The record ---------- */

static void
_record_write(uint32_t passes)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, CM_RECORD_OFFSET);
	uint32_t p;
	uint32_t w;

	record[CM_W_MAGIC] = CM_MAGIC;
	record[CM_W_CHANGE] = CM_CHANGE;
	record[CM_W_PASSES] = passes;
	record[CM_W_CALLBACKS] = _callbacks;
	record[CM_W_LATE] = vdp1_sync_change_late_get();
	record[CM_W_CHANGES] = _changes;

	for (p = 0; p < CM_PASS_COUNT; p++) {
		for (w = 0; w < CM_PASS_WORDS; w++) {
			record[CM_W_PASS + (CM_PASS_WORDS * p) + w] = _record[p][w];
		}
	}

	record[CM_W_DONE] = CM_DONE;
}

/* ---------- The page ---------- */

/* A field relative to the pass's sync field, in a column of five, or "--" when none came */
static void
_rel_print(uint32_t sync, uint32_t field)
{
	if (field == CM_NONE) {
		dbgio_printf("   --");
	} else if (field < sync) {
		dbgio_printf("   -%lu", (unsigned long)(sync - field));
	} else if ((field - sync) < 10) {
		dbgio_printf("   +%lu", (unsigned long)(field - sync));
	} else {
		dbgio_printf("  +%lu", (unsigned long)(field - sync));
	}
}

static void
_page_show(uint32_t passes)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	/* Two lines: the screen has 40 columns */
	dbgio_printf(AT(2, 1) "%s passes %lu late %lu",
	    (CM_CHANGE == VDP1_SYNC_CHANGE_COMMIT) ? "COMMIT" : "DRAWN (control)", (unsigned long)passes,
	    (unsigned long)vdp1_sync_change_late_get());
	dbgio_printf(AT(3, 1) "changes %lu callbacks %lu", (unsigned long)_changes, (unsigned long)_callbacks);
	dbgio_printf(AT(4, 1) "p    type   sync  com  end  chg late");

	for (uint32_t p = 0; p < passes; p++) {
		const volatile uint32_t * const r = _record[p];
		const uint32_t sync = r[CM_P_SYNC];
		/* What the program needs on both discs: the change with the commit's layers, or after the draw's end when
		 * the draw is late, so the later of the two, and one change. A commit asked for in the render callback
		 * may be too late for the erase of its own blank: a blank more, counted as late (#977). The drawn disc is
		 * the control: its D1 and D2 passes change at the end, before the commit, and read NO */
		const uint32_t waited = (_types[p % CM_TYPE_COUNT].ask == CM_ASK_CALLBACK) ? r[CM_P_LATE] : 0;
		const uint32_t expect = ((r[CM_P_COMMIT] > r[CM_P_END]) ? r[CM_P_COMMIT] : r[CM_P_END]) + waited;
		const char * const verdict = ((r[CM_P_CHANGE] == expect) && (r[CM_P_CHANGES] == 1)) ? "ok" : "NO";

		dbgio_printf(ROW_AT "%-4lu %-5s %5lu", (unsigned long)(FIRST_ROW + p), (unsigned long)p,
		    _types[p % CM_TYPE_COUNT].name, (unsigned long)sync);
		_rel_print(sync, r[CM_P_COMMIT]);
		_rel_print(sync, r[CM_P_END]);
		_rel_print(sync, r[CM_P_CHANGE]);
		dbgio_printf(" %4lu %s", (unsigned long)r[CM_P_LATE], verdict);
	}

	dbgio_printf(ROW_AT "complete!", (unsigned long)(FIRST_ROW + passes + 1));

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

/* ---------- Entry ---------- */

int
main(void)
{
	uint32_t passes = 0;
	uint32_t p;
	uint32_t w;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION AT(3, 1) "measuring...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	_lists_init();

	vdp1_sync_render_set(_render, NULL);
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	{
		const uint8_t cpu_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
		scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
		cpu_intc_mask_set(cpu_mask);
	}

	for (p = 0; p < CM_PASS_COUNT; p++) {
		for (w = 0; w < CM_PASS_WORDS; w++) {
			_record[p][w] = CM_NONE;
		}

		_record[p][CM_P_TYPE] = p % CM_TYPE_COUNT;
		_record[p][CM_P_CHANGES] = 0;
	}

	_mark_write();

	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(CM_CHANGE);

	for (p = 0; p < SETTLE_FIELDS; p++) {
		_field_next_wait();
	}

	for (p = 0; (p < CM_PASS_COUNT) && _pass_run(p); p++) {
		passes++;
	}

	/* The last change's mark read */
	_field_next_wait();
	_field_next_wait();

	_counting = false;

	_record_write(passes);
	_page_show(passes);

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
