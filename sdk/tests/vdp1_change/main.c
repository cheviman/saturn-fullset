/**
 *    Name:         main.c
 *    Description:  The VDP1 change disc (#554, #604, #593): at each write point of vdp1_change_test.h, a list that
 *                  ends at once, FBCR = FCM|FCT written there, and the time the frame buffer change comes, seen two
 *                  ways: EDSR's CEF going to 0, and a mark written in the frame buffer being drawn that the CPU no
 *                  longer reads back. Shown on the screen for a console and left in VDP2 VRAM for
 *                  sdk/tests/vdp1_change.py. Built with VC_CONTROL_NO_WRITE, the trials write nothing and no change may
 *                  come.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the console runs every frame of Janus's variable sync in two fields (#604; #554's O-554 and B-46 discs).
 *    Janus wrote FCM|FCT at VBLANK-IN, and at the VBLANK-OUT after it CEF still read 1. That reading has two
 *    explanations the fields probe can't tell apart: the write came too late for this blank's change, or the change
 *    comes later in the blank than that VBLANK-OUT read. This disc times the change itself, line by line, for writes
 *    in the display and all through the V blank.
 */

#include <janus.h>

#include "vdp1_change_test.h"

#ifndef VC_CONTROL_NO_WRITE
#define VC_CONTROL_NO_WRITE	0
#endif

#define VERSION			"vdp1_change 0.1.0 (#554 #604)"

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
#define FIRST_ROW		5

// ---------- The VDP2 (ST-058-R2) ----------
// TVSTAT (p. 21): VBLANK, bit 3, 1 in the V blank; HBLANK, bit 2, 1 in the H blank.
#define TVSTAT_VBLANK		0x0008
#define TVSTAT_HBLANK		0x0004

// ---------- The VDP1 (ST-013-R3) ----------
// TVMR 0: 16 bits a dot, 512 x 256 frame buffers, VBE 0 (4.1, p. 36).
#define TVMR_16BPP		0x0000
// FBCR (4.2, p. 38): FCM alone, the manual mode with no change; FCM and FCT, a change at the next field change.
#define FBCR_FCM		0x0002
#define FBCR_FCM_FCT		0x0003
// PTMR (4.3, p. 45): 00B idle, 01B drawing starts at the write.
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
// EDSR (4.6, p. 52): CEF, bit 1, the draw end command fetched; BEF, bit 0, CEF as the last change found it.
#define EDSR_CEF		0x0002
// The erase area's corners, EWLR and EWRR (4.4, p. 47), both 0: the smallest area the VDP1 erases, dots 0 to 7 of
// line 0, far from the mark. Taken at a change (4.1, p. 35); VBE is 0, so no V-blank erase runs.
#define EW_CORNER		0x0000
// FCM written alone is taken at the next field change (4.2, p. 38): two fields after it, it is in force whichever
// field the write fell in.
#define SETTLE_FIELDS		2

// The mark: the 32-bit word of dots 510 and 511 of line 255, in the 512 x 256 frame buffer of 16 bits a dot
// (Table 4.2, p. 36). The display of 320 x 224 never shows it, and the list draws nothing.
#define MARK_OFFSET		(((255 * 512) + 510) * 2)
// A different value every trial: the other frame buffer holds the trial before's or what the power-on left.
#define MARK_BASE		0x4D4B0000UL

// The list starts at this display line, after the first line ST-013-R3 4.2 (p. 38) keeps the CPU off the VDP1, and
// before L8, the first write point.
#define PLOT_LINE		4
// Reads of EDSR waiting for the list's draw end: one table, the draw end, which the console fetches in 32 to 136
// cycles from the PTMR write (vdp1_timing's END case, #428); this is many times that.
#define LIST_POLLS		10000

// The CPU's interrupt mask: nothing comes in during the trials, so no handler's time lands between a read and the
// next.
#define MASK_ALL		15

typedef struct vc_point {
	const char *name;
	uint8_t kind;
	uint16_t value;
} vc_point_t;

static const vc_point_t _points[] = {
#define POINT_ENTRY(name, kind, value) { #name, kind, value },
	VC_POINTS(POINT_ENTRY)
#undef POINT_ENTRY
};

static_assert(sizeof(_points) / sizeof(_points[0]) == VC_POINT_COUNT);

// The time since a trial's write: V-blank edges and H-blank-ins, from TVSTAT read in a loop.
typedef struct vc_clock {
	uint32_t edges;
	uint32_t kind;
	uint32_t lines;
	bool vblank;
	bool hblank;
} vc_clock_t;

static uint32_t _trials[VC_POINT_COUNT][VC_REPEATS][VC_TRIAL_WORDS];
static uint32_t _blank_lines;
static uint32_t _vcnt_at_in;
static uint32_t _vcnt_at_out;

// ---------- Time ----------

static uint32_t
_vcnt(void)
{
	vdp2_tvmd_extern_latch();

	return vdp2_tvmd_vcount_get();
}

static uint16_t
_tvstat(void)
{
	return vdp2_tvmd_tvstat_get();
}

static void
_clock_start(vc_clock_t *clock)
{
	const uint16_t tvstat = _tvstat();

	clock->edges = 0;
	clock->kind = VC_EDGE_NONE;
	clock->lines = 0;
	clock->vblank = ((tvstat & TVSTAT_VBLANK) != 0);
	clock->hblank = ((tvstat & TVSTAT_HBLANK) != 0);
}

static void
_clock_step(vc_clock_t *clock)
{
	const uint16_t tvstat = _tvstat();
	const bool vblank = ((tvstat & TVSTAT_VBLANK) != 0);
	const bool hblank = ((tvstat & TVSTAT_HBLANK) != 0);

	if (vblank != clock->vblank) {
		clock->edges++;
		clock->kind = vblank ? VC_EDGE_IN : VC_EDGE_OUT;
		clock->lines = 0;
	}
	if (hblank && !clock->hblank) {
		clock->lines++;
	}
	clock->vblank = vblank;
	clock->hblank = hblank;
}

static uint32_t
_clock_ins(const vc_clock_t *clock, bool started_in_blank)
{
	// The edges alternate: from the display the first is an IN, from the blank an OUT.
	return started_in_blank ? (clock->edges / 2) : ((clock->edges + 1) / 2);
}

static uint32_t
_clock_pos(const vc_clock_t *clock)
{
	return (clock->edges << VC_POS_EDGES_SHIFT) | (clock->kind << VC_POS_KIND_SHIFT) |
	    (clock->lines & VC_POS_LINES_MASK);
}

static void
_vblank_rise_wait(void)
{
	while ((_tvstat() & TVSTAT_VBLANK) != 0) {
	}
	while ((_tvstat() & TVSTAT_VBLANK) == 0) {
	}
}

static void
_vblank_fall_wait(void)
{
	while ((_tvstat() & TVSTAT_VBLANK) == 0) {
	}
	while ((_tvstat() & TVSTAT_VBLANK) != 0) {
	}
}

// From the display: waits for VBLANK-IN and lines H-blank-ins after it. False if the blank ended first.
static bool
_blank_line_wait(uint32_t lines)
{
	while ((_tvstat() & TVSTAT_VBLANK) == 0) {
	}

	bool hblank = ((_tvstat() & TVSTAT_HBLANK) != 0);
	uint32_t count = 0;

	while (count < lines) {
		const uint16_t tvstat = _tvstat();

		if ((tvstat & TVSTAT_VBLANK) == 0) {
			return false;
		}

		const bool now = ((tvstat & TVSTAT_HBLANK) != 0);

		if (now && !hblank) {
			count++;
		}
		hblank = now;
	}

	return true;
}

// The V blank once: its H-blank-ins, and VCNT right after each edge.
static void
_blank_measure(void)
{
	_vblank_fall_wait();
	_vblank_rise_wait();
	_vcnt_at_in = _vcnt();

	bool hblank = ((_tvstat() & TVSTAT_HBLANK) != 0);

	_blank_lines = 0;
	while (true) {
		const uint16_t tvstat = _tvstat();

		if ((tvstat & TVSTAT_VBLANK) == 0) {
			break;
		}

		const bool now = ((tvstat & TVSTAT_HBLANK) != 0);

		if (now && !hblank) {
			_blank_lines++;
		}
		hblank = now;
	}
	_vcnt_at_out = _vcnt();
}

// ---------- A trial ----------

static void
_trial(uint32_t p, uint32_t r)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile uint32_t * const mark_word = (volatile uint32_t *)VDP1_FB(MARK_OFFSET);
	uint32_t * const t = _trials[p][r];
	const vc_point_t * const point = &_points[p];
	const uint32_t mark = MARK_BASE | ((p * VC_REPEATS) + r);

	t[VC_T_FLAGS] = 0;
	t[VC_T_CEF_POS] = VC_NONE;
	t[VC_T_MARK_POS] = VC_NONE;
	t[VC_T_CEF_VCNT] = 0;
	t[VC_T_MARK_VCNT] = 0;
	t[VC_T_CEF_EDSR] = 0;

	// A field's display, past its first lines: the list, ended at once, and the mark in the buffer it was drawn in.
	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(PLOT_LINE);
	vdp1_ioregs->ptmr = PTMR_PLOT;
	for (uint32_t i = 0; i < LIST_POLLS; i++) {
		if ((vdp1_ioregs->edsr & EDSR_CEF) == EDSR_CEF) {
			t[VC_T_FLAGS] |= VC_FLAG_LIST_ENDED;
			break;
		}
	}
	vdp1_ioregs->ptmr = PTMR_IDLE;

	*mark_word = mark;
	if (*mark_word == mark) {
		t[VC_T_FLAGS] |= VC_FLAG_MARK_OK;
	}

	// The write point; a line before PLOT_LINE in the next field.
	bool reached = true;

	if (point->kind == VC_KIND_LINE) {
		if (point->value <= PLOT_LINE) {
			_vblank_fall_wait();
		}
		vdp2_tvmd_vcount_wait(point->value);
	} else {
		reached = _blank_line_wait(point->value);
	}

	t[VC_T_EDSR_BEFORE] = vdp1_ioregs->edsr;
	if (reached && !VC_CONTROL_NO_WRITE) {
		vdp1_ioregs->fbcr = FBCR_FCM_FCT;
	}
	t[VC_T_WRITE_VCNT] = _vcnt();

	if (!reached) {
		return;
	}
	t[VC_T_FLAGS] |= VC_FLAG_REACHED;

	// Until both have seen the change, or VC_TIMEOUT_INS VBLANK-INs.
	vc_clock_t clock;

	_clock_start(&clock);

	const bool in_blank = clock.vblank;

	while (_clock_ins(&clock, in_blank) < VC_TIMEOUT_INS) {
		_clock_step(&clock);

		const uint16_t edsr = vdp1_ioregs->edsr;

		if ((t[VC_T_CEF_POS] == VC_NONE) && ((edsr & EDSR_CEF) == 0)) {
			t[VC_T_CEF_POS] = _clock_pos(&clock);
			t[VC_T_CEF_VCNT] = _vcnt();
			t[VC_T_CEF_EDSR] = edsr;
		}
		if ((t[VC_T_MARK_POS] == VC_NONE) && (*mark_word != mark)) {
			t[VC_T_MARK_POS] = _clock_pos(&clock);
			t[VC_T_MARK_VCNT] = _vcnt();
		}
		if ((t[VC_T_CEF_POS] != VC_NONE) && (t[VC_T_MARK_POS] != VC_NONE)) {
			break;
		}
	}
}

static void
_measure(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);

	// The manual mode with no change, written after a VBLANK-OUT as the manual asks (4.2, p. 38), then its fields.
	_vblank_fall_wait();
	vdp2_tvmd_vcount_wait(PLOT_LINE);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->ewlr = EW_CORNER;
	vdp1_ioregs->ewrr = EW_CORNER;
	vdp1_ioregs->fbcr = FBCR_FCM;
	for (uint32_t i = 0; i < SETTLE_FIELDS; i++) {
		_vblank_fall_wait();
	}

	// The list: a draw end alone.
	vdp1_cmdt_t end;

	vdp1_cmdt_end_set(&end);

	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)&end;

	for (uint32_t i = 0; i < (sizeof(end) / 2); i++) {
		vram[i] = src[i];
	}

	_blank_measure();

	for (uint32_t p = 0; p < VC_POINT_COUNT; p++) {
		for (uint32_t r = 0; r < VC_REPEATS; r++) {
			_trial(p, r);
		}
	}

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, VC_RECORD_OFFSET);

	record[VC_W_MAGIC] = VC_MAGIC;
	record[VC_W_CONTROL] = VC_CONTROL_NO_WRITE;
	record[VC_W_BLANK_LINES] = _blank_lines;
	record[VC_W_VCNT_AT_IN] = _vcnt_at_in;
	record[VC_W_VCNT_AT_OUT] = _vcnt_at_out;

	for (uint32_t p = 0; p < VC_POINT_COUNT; p++) {
		for (uint32_t r = 0; r < VC_REPEATS; r++) {
			for (uint32_t w = 0; w < VC_TRIAL_WORDS; w++) {
				record[VC_W_TRIALS + (VC_TRIAL_WORDS * ((p * VC_REPEATS) + r)) + w] = _trials[p][r][w];
			}
		}
	}

	record[VC_W_DONE] = VC_DONE;
}

// ---------- The page ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// A position as "I1+003": the last V-blank edge since the write (I in, O out, W none yet), the edges since the
// write, and the H-blank-ins since that edge; "------" never seen.
static void
_pos_print(uint32_t pos)
{
	if (pos == VC_NONE) {
		dbgio_printf(" ------");
		return;
	}

	const uint32_t kind = (pos >> VC_POS_KIND_SHIFT) & 0xF;
	const char letter = (kind == VC_EDGE_IN) ? 'I' : ((kind == VC_EDGE_OUT) ? 'O' : 'W');

	dbgio_printf(" %c%lu+%03lu", letter, (unsigned long)(pos >> VC_POS_EDGES_SHIFT),
	    (unsigned long)(pos & VC_POS_LINES_MASK));
}

// A point's row: its name, VCNT after its writes (the first trial's), the earliest and latest change by CEF, by the
// mark, and a mark: - not reached, T a change not seen, ! a list not ended or a mark not read back.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "%s blank %lu in %lu out %lu", VC_CONTROL_NO_WRITE ? "CONTROL" : "probe",
	    (unsigned long)_blank_lines, (unsigned long)_vcnt_at_in, (unsigned long)_vcnt_at_out);
	dbgio_printf(AT(4, 1) "pt   vcn cef 1st  last mark1st  last");

	for (uint32_t p = 0; p < VC_POINT_COUNT; p++) {
		uint32_t cef_first = VC_NONE;
		uint32_t cef_last = 0;
		uint32_t mark_first = VC_NONE;
		uint32_t mark_last = 0;
		char flag = ' ';

		for (uint32_t r = 0; r < VC_REPEATS; r++) {
			const uint32_t * const t = _trials[p][r];

			if ((t[VC_T_FLAGS] & VC_FLAG_REACHED) == 0) {
				flag = '-';
				continue;
			}
			if ((t[VC_T_FLAGS] & (VC_FLAG_LIST_ENDED | VC_FLAG_MARK_OK)) !=
			    (VC_FLAG_LIST_ENDED | VC_FLAG_MARK_OK)) {
				flag = '!';
			}
			if (((t[VC_T_CEF_POS] == VC_NONE) || (t[VC_T_MARK_POS] == VC_NONE)) && (flag == ' ')) {
				flag = 'T';
			}

			cef_first = (t[VC_T_CEF_POS] < cef_first) ? t[VC_T_CEF_POS] : cef_first;
			mark_first = (t[VC_T_MARK_POS] < mark_first) ? t[VC_T_MARK_POS] : mark_first;
			if (t[VC_T_CEF_POS] != VC_NONE) {
				cef_last = (t[VC_T_CEF_POS] > cef_last) ? t[VC_T_CEF_POS] : cef_last;
			}
			if (t[VC_T_MARK_POS] != VC_NONE) {
				mark_last = (t[VC_T_MARK_POS] > mark_last) ? t[VC_T_MARK_POS] : mark_last;
			}
		}

		dbgio_printf(ROW_AT "%-4s %3lu", (unsigned long)(FIRST_ROW + p), _points[p].name,
		    (unsigned long)_trials[p][0][VC_T_WRITE_VCNT]);
		_pos_print(cef_first);
		_pos_print((cef_first == VC_NONE) ? VC_NONE : cef_last);
		_pos_print(mark_first);
		_pos_print((mark_first == VC_NONE) ? VC_NONE : mark_last);
		dbgio_printf("%c", flag);
	}

	dbgio_printf(ROW_AT "complete!", (unsigned long)(FIRST_ROW + VC_POINT_COUNT + 1));
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_measure();
	_record();

	_page();
	_screen_show();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
