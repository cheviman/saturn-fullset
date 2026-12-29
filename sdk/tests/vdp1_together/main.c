/**
 *    Name:         main.c
 *    Description:  The VDP1 together disc (#1147): frames synced in Janus's variable mode, each with its VDP2 commit,
 *                  with lists shorter and longer than a field, the program going on to the next frame or waiting in
 *                  each of the ways. CM_CHANGE chooses Janus's change: VDP1_SYNC_CHANGE_TOGETHER, or
 *                  VDP1_SYNC_CHANGE_COMMIT on the control disc, whose longer lists show their commit before them. Last
 *                  of all, a frame with a split whose registers the program writes over in the shadow before the V
 *                  blank that applies them: the picture left on the screen is the frame's, or on the control the
 *                  program's later values. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_together.py.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "vdp1_together_test.h"

#ifndef TG_CHANGE
#define TG_CHANGE VDP1_SYNC_CHANGE_TOGETHER
#endif

#define VERSION "vdp1_together 0.1.0 (#1147)"

/* The screen's visible area */
#define SCREEN_WIDTH  (320)
#define SCREEN_HEIGHT (240)
/* The preamble's commands: system clip, user clip, local coords, which vdp1_env_preamble_populate() writes
 * (vdp1_env.c) */
#define PREAMBLE_COUNT (3)
/* The short list's polygon */
#define SHORT_SIZE    (16)
/* The V-blank-ins after vdp1_sync_interval_set and vdp1_sync_change_set before the first frame */
#define SETTLE_FIELDS (4)
#define POLYGON_COLOR RGB1555(1, 31, 31, 31)

#define COLOR_BACK   RGB1555(1,  0,  0,  0)
#define COLOR_ABOVE  RGB1555(1,  0, 31,  0)
#define COLOR_BELOW  RGB1555(1,  0,  0, 31)
#define COLOR_LATER  RGB1555(1, 31,  0,  0)
#define COLOR_LATER2 RGB1555(1, 31, 31,  0)

/* The back screen's words, a colour apiece: the last check points BKTA at them */
#define BACK_ADDR(n) VDP2_VRAM_ADDR(3, 0x01FFF0 + (2 * (n)))

#define STRINGIFY(x) #x
#define AT(row, col) "\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR        "\x1b[2J"

/* ---------- The frame table ---------- */

typedef struct tg_frame {
	const char *name;
	uint8_t list;
	uint8_t go;
	uint16_t line;
} tg_frame_t;

#define FRAME(name, list, go, line) { #name, list, go, line },

static const tg_frame_t _frames[TG_FRAME_COUNT] = {
	TG_FRAMES(FRAME)
};

static_assert((sizeof(_frames) / sizeof(_frames[0])) == TG_FRAME_COUNT);

/* ---------- State ---------- */

/* The V-blank-ins counted by the V-blank-in callback */
static volatile uint32_t _fields;
/* False until the first frame: nothing is recorded */
static volatile bool _counting;
static volatile uint32_t _mark;
/* What has come, in order */
static volatile uint32_t _commits;
static volatile uint32_t _changes;
static volatile uint32_t _ends;
static volatile uint32_t _record[TG_FRAME_COUNT][TG_FRAME_WORDS];

static vdp1_cmdt_list_t *_lists[4];

/* ---------- The mark ---------- */

static void
_mark_write(void)
{
	_mark = TG_MARK_BASE + ((_mark + 1) & 0xFFFF);

	*(volatile uint32_t *)VDP1_FB(TG_MARK_OFFSET) = _mark;
}

/* ---------- The handlers ---------- */

/* Before the commit (vdp_sync_vblank_in_set): the fields, and the change of the last blank's VBLANK-OUT */
static void
_vblank_in(void *work)
{
	(void)work;

	_fields++;

	if (*(volatile uint32_t *)VDP1_FB(TG_MARK_OFFSET) != _mark) {
		if (_counting && (_changes < TG_FRAME_COUNT)) {
			/* The k-th change is the k-th frame with a list */
			uint32_t frame = 0;
			uint32_t lists = 0;

			for (frame = 0; frame < TG_FRAME_COUNT; frame++) {
				if ((_frames[frame].list != TG_LIST_NONE) && (lists++ == _changes)) {
					break;
				}
			}

			if (frame < TG_FRAME_COUNT) {
				_record[frame][TG_F_CHANGE] = _fields - 1;
			}

			_changes++;
		}

		_mark_write();
	}
}

/* After the commit (vdp_sync_vblank_in_after_set): vdp2_sync_committed() says whether this blank applied one */
static void
_vblank_in_after(void *work)
{
	(void)work;

	if (_counting && vdp2_sync_committed() && (_commits < TG_FRAME_COUNT)) {
		_record[_commits][TG_F_COMMIT] = _fields;
		_commits++;
	}
}

/* The program's sprite draw end handler, set before vdp1_sync_change_set(): Janus's calls it */
static void
_sprite_end(void)
{
	if (_counting && (_ends < TG_FRAME_COUNT)) {
		uint32_t frame;
		uint32_t lists = 0;

		for (frame = 0; frame < TG_FRAME_COUNT; frame++) {
			if ((_frames[frame].list != TG_LIST_NONE) && (lists++ == _ends)) {
				break;
			}
		}

		if (frame < TG_FRAME_COUNT) {
			_record[frame][TG_F_END] = _fields + 1;
		}

		_ends++;
	}
}

/* ---------- The lists ---------- */

static vdp1_cmdt_list_t *
_list_make(uint32_t polygons, int16_t width, int16_t height)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(0, 0),
		INT16_VEC2_INITIALIZER(width - 1, 0),
		INT16_VEC2_INITIALIZER(width - 1, height - 1),
		INT16_VEC2_INITIALIZER(0, height - 1)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(PREAMBLE_COUNT + polygons + 1);
	uint32_t k;

	vdp1_env_preamble_populate(list->cmdts, &env_coords);

	for (k = PREAMBLE_COUNT; k < (PREAMBLE_COUNT + polygons); k++) {
		vdp1_cmdt_polygon_set(&list->cmdts[k]);
		vdp1_cmdt_draw_mode_set(&list->cmdts[k], draw_mode);
		vdp1_cmdt_color_set(&list->cmdts[k], POLYGON_COLOR);
		vdp1_cmdt_vtx_set(&list->cmdts[k], points);
	}

	vdp1_cmdt_end_set(&list->cmdts[PREAMBLE_COUNT + polygons]);

	list->count = PREAMBLE_COUNT + polygons + 1;

	return list;
}

/* ---------- The frames ---------- */

static void
_field_next_wait(void)
{
	const uint32_t f = _fields;

	while (_fields == f) {
	}
}

static void
_registers_set(uint32_t value)
{
	/* NBG0's horizontal scroll, which shows nothing with NBG0 off: the frame's registers */
	vdp2_regs_word_set(SCXIN0, value);
}

/* Runs a frame. Returns false if a wait doesn't end */
static bool
_frame_run(uint32_t n)
{
	const tg_frame_t * const t = &_frames[n];
	/* Before the put: a short list can end before this function goes on */
	const uint32_t ends = _ends;
	uint32_t ask_field = 0;
	uint32_t start;

	if (t->line != TG_NO_LINE) {
		/* The last frame's change over, and its commit, before the line is waited for */
		vdp1_sync_wait();
		vdp2_sync_wait();
		_field_next_wait();
		vdp2_tvmd_vcount_wait(t->line);
	}

	if (t->list != TG_LIST_NONE) {
		/* Waits for the last frame's change */
		vdp1_sync_cmdt_list_put(_lists[t->list], 0);
		vdp1_sync_render();

		if (t->go != TG_ASK_FIRST) {
			vdp1_sync();
		}
	}

	if (t->go == TG_LATE_ASK) {
		while (_ends == ends) {
		}

		_field_next_wait();
		/* Past the blank's start, so the commit is the next one's */
		vdp2_tvmd_vcount_wait(16);
	}

	_registers_set(n + 1);

	{
		const uint8_t cpu_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);

		ask_field = _fields;
		_record[n][TG_F_ASK] = ask_field;
		vdp2_sync();
		_record[n][TG_F_BUSY] = vdp2_sync_busy() ? 1 : 0;

		/* vdp2_sync_busy() unmasks */
		cpu_intc_mask_set(cpu_mask);
	}

	if (t->go == TG_ASK_FIRST) {
		vdp1_sync();
	}

	/* The next frame's registers, written into the shadow while this one's may still wait */
	_registers_set(n + 2);

	start = _fields;

	switch (t->go) {
	case TG_WAIT_V2:
		vdp2_sync_wait();
		_record[n][TG_F_RETURN] = _fields;
		break;
	case TG_WAIT_V1:
		vdp1_sync_wait();
		_record[n][TG_F_RETURN] = _fields;
		break;
	case TG_BUSY:
		while (vdp2_sync_busy() && ((_fields - start) < TG_STUCK_FIELDS)) {
		}

		_record[n][TG_F_RETURN] = _fields;

		if (vdp2_sync_busy()) {
			return false;
		}
		break;
	case TG_LATE_ASK:
		/* As today: the commit, then its change */
		vdp1_sync_wait();
		break;
	default:
		break;
	}

	return true;
}

/* ---------- The last check ---------- */

/* A long list, a frame with a split, and before the V blank that applies it the program's later values in the shadow,
 * with no vdp2_sync() for them. The picture stays: the frame's on the disc, the later ones on the control */
static void
_last_frame(void)
{
	vdp1_sync_wait();
	vdp2_sync_wait();
	_field_next_wait();
	vdp2_tvmd_vcount_wait(16);

	vdp1_sync_cmdt_list_put(_lists[TG_LIST_LONG], 0);
	vdp1_sync_render();
	vdp1_sync();

	vdp2_scrn_back_color_set(BACK_ADDR(0), COLOR_ABOVE);
	vdp2_split_begin(TG_SPLIT_LINE);
	vdp2_scrn_back_color_set(BACK_ADDR(1), COLOR_BELOW);
	vdp2_split_end();
	vdp2_sync();
	/* The same frame's commit again, with no splits of its own: they stay */
	vdp2_sync();

	vdp2_scrn_back_color_set(BACK_ADDR(2), COLOR_LATER);

	/* Without the held copy the split list is still being made, and takes no second split */
	if (TG_CHANGE == VDP1_SYNC_CHANGE_TOGETHER) {
		vdp2_split_begin(TG_SPLIT_LINE);
		vdp2_scrn_back_color_set(BACK_ADDR(3), COLOR_LATER2);
		vdp2_split_end();
	}

	vdp1_sync_wait();
}

/* ---------- The record and the page ---------- */

static void
_record_write(uint32_t frames)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, TG_RECORD_OFFSET);
	uint32_t f;
	uint32_t w;

	record[TG_W_MAGIC] = TG_MAGIC;
	record[TG_W_CHANGE] = TG_CHANGE;
	record[TG_W_FRAMES] = frames;
	record[TG_W_COMMITS] = _commits;
	record[TG_W_CHANGES] = _changes;
	record[TG_W_ENDS] = _ends;
	record[TG_W_LATE] = vdp1_sync_change_late_get();

	for (f = 0; f < TG_FRAME_COUNT; f++) {
		for (w = 0; w < TG_FRAME_WORDS; w++) {
			record[TG_W_FRAME + (TG_FRAME_WORDS * f) + w] = _record[f][w];
		}
	}

	record[TG_W_DONE] = TG_DONE;
}

/* A frame is ok when its commit and its change come in one blank, no later than the ask's and the end's */
static const char *
_verdict(uint32_t n)
{
	const volatile uint32_t * const r = _record[n];
	const uint32_t ask = r[TG_F_ASK] + 1;

	if (_frames[n].list == TG_LIST_NONE) {
		return (r[TG_F_COMMIT] == ask) ? "ok" : "NO";
	}

	return ((r[TG_F_COMMIT] == r[TG_F_CHANGE]) &&
	    (r[TG_F_COMMIT] <= ((ask > r[TG_F_END]) ? ask : r[TG_F_END]))) ? "ok" : "NO";
}

static void
_page_show(uint32_t frames)
{
	uint32_t bad = 0;

	dbgio_printf(CLEAR AT(1, 1) VERSION);

	for (uint32_t n = 0; n < frames; n++) {
		if (_verdict(n)[0] != 'o') {
			bad++;
		}
	}

	dbgio_printf(AT(2, 1) "%s", (TG_CHANGE == VDP1_SYNC_CHANGE_TOGETHER) ? "TOGETHER" : "COMMIT (control)");
	dbgio_printf(AT(3, 1) "frames %lu bad %lu late %lu", (unsigned long)frames, (unsigned long)bad,
	    (unsigned long)vdp1_sync_change_late_get());
	dbgio_printf(AT(4, 1) "p  name  com chg end ask");

	/* The bad ones, as far as the rows go */
	for (uint32_t n = 0, row = 5; (n < frames) && (row < 26); n++) {
		const volatile uint32_t * const r = _record[n];

		if (_verdict(n)[0] == 'o') {
			continue;
		}

		dbgio_printf("\x1b[%lu;1H%-2lu %-5s %3lu %3lu %3lu %3lu", (unsigned long)row++, (unsigned long)n,
		    _frames[n].name, (unsigned long)r[TG_F_COMMIT], (unsigned long)r[TG_F_CHANGE],
		    (unsigned long)r[TG_F_END], (unsigned long)r[TG_F_ASK]);
	}

	dbgio_printf(AT(27, 1) "complete!");

	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

/* ---------- Entry ---------- */

int
main(void)
{
	uint32_t frames = 0;
	uint32_t f;
	uint32_t w;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION AT(3, 1) "measuring...");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	_lists[TG_LIST_SHORT] = _list_make(1, SHORT_SIZE, SHORT_SIZE);
	_lists[TG_LIST_MID] = _list_make(TG_MID_POLYGONS, SCREEN_WIDTH / 2, SCREEN_HEIGHT);
	_lists[TG_LIST_LONG] = _list_make(TG_LONG_POLYGONS, SCREEN_WIDTH / 2, SCREEN_HEIGHT);

	for (f = 0; f < TG_FRAME_COUNT; f++) {
		for (w = 0; w < TG_FRAME_WORDS; w++) {
			_record[f][w] = TG_NONE;
		}
	}

	{
		const uint8_t cpu_mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, _sprite_end);
		scu_ic_mask_chg(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SPRITE_END, SCU_IC_MASK_NONE);
		cpu_intc_mask_set(cpu_mask);
	}

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp_sync_vblank_in_after_set(_vblank_in_after, NULL);

	_mark_write();

	vdp1_sync_interval_set(-1);
	vdp1_sync_change_set(TG_CHANGE);

	for (f = 0; f < SETTLE_FIELDS; f++) {
		_field_next_wait();
	}

	_counting = true;

	for (f = 0; (f < TG_FRAME_COUNT) && _frame_run(f); f++) {
		frames++;
	}

	vdp1_sync_wait();
	vdp2_sync_wait();

	/* The last change's mark read */
	_field_next_wait();
	_field_next_wait();

	_counting = false;

	_record_write(frames);
	_page_show(frames);

	_last_frame();

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), COLOR_BACK);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
