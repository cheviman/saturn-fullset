/**
 *    Name:         main.c
 *    Description:  The VDP1 timing disc (#428): the cases of vdp1_timing_test.h, each a list of known commands the
 *                  VDP1 is started on by a PTMR write and timed on the master's FRT until EDSR's CEF says its
 *                  draw end command was fetched, with COPR read on the way for three of them. Shown on the screen
 *                  for a console and left in VDP2 VRAM for sdk/tests/vdp1_timing.py. Built with
 *                  VT_CONTROL_NO_END, the lists have no draw end command and every run must time out. Built with
 *                  VT_PARTS it is the second disc (#524): parts.c's cases, the same timed run, and the dots each
 *                  case left in the frame buffer.
 *    Version:      0.2.1
 *    Created:      03-12-2026
 *    Modified:     30-12-2026 (0.2.1: each repeat's poll loop starts at another point of a pass, #1258),
 *                  18-12-2026 (0.2.0: the second disc, #524; the first one's program is the same),
 *                  17-12-2026 (0.1.1: FRC set and read by the disc's own two byte accesses, the loop the console ran,
 *                  not cpu_frt_count_get's masked ones since #837)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <string.h>

#include "vdp1_timing_test.h"
#if VT_PARTS
#include "parts.h"
#endif

// The delay's turns between one repeat's start and the next's: with 1 the three stay too near one another (SCL_ENTER1
// 176 of 173), with 2 every row passes in five placements of the loop (the least margin 21 cycles).
#define VT_REPEAT_DELAY_TURNS	2U

#ifndef VT_CONTROL_NO_END
#define VT_CONTROL_NO_END	0
#endif

#if VT_PARTS == 2
#define VERSION			"vdp1_timing_shrink 0.1.0"
#elif VT_PARTS
#define VERSION			"vdp1_timing_parts 0.1.0 (#524)"
#else
#define VERSION			"vdp1_timing 0.1.1 (#428)"
#endif

// ---------- The screen (bus_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
// 480 fields is 8 s at 60 Hz, long enough to photograph a page.
#define PAGE_FIELDS		480
#define FIRST_ROW		3
#define ROWS			24
#define CASE_PAGES		((VT_CASE_COUNT + ROWS - 1) / ROWS)
#define PAGES			(CASE_PAGES + 1)
#define STATUS_ROW		(FIRST_ROW + ROWS + 1)

// ---------- The VDP1 (ST-013-R3) ----------
// TVMR 0: 16 bits a dot, no rotation, no HDTV, VBE 0 (4.1, p. 36).
#define TVMR_16BPP		0x0000
// FBCR FCM 1, FCT 0 (4.2, p. 38): manual mode (erase), i.e. erase in next field: the frame buffers are never
// changed, so no change cuts a drawing (characters remain drawable on the back screen until a change is set).
// The erase is the displayed buffer's, not the drawn one's.
#define FBCR_MANUAL_ERASE	0x0002
// FCM 1, FCT 1: the frame buffers change in the next field.
#define FBCR_MANUAL_CHANGE	0x0003
// PTMR (4.3, p. 45): 00B idle, 01B starts the drawing on the write.
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
// EDSR's CEF, bit 1: the draw end command has been fetched (4.6, p. 52). It is cleared "at the start of drawing"
// (BEF's text, the same page).
//? How soon after the PTMR write CEF reads 0 is not in the manual: each run records its first read's EDSR.
#define EDSR_CEF		0x0002
// FBCR's FCM and FCT take effect when a field changes (4.2, p. 38): two fields after the write, the
// manual mode is in force whichever field the write fell in.
#define SETTLE_FIELDS		2
// The VDP2's sprite priority registers (PRISA to PRISD, two each).
#define SPRITE_REGISTERS	8

// The CPU's interrupt mask: nothing comes in during the measurement, the FRT's overflow either (the poll loop counts
// the wraps itself), so no handler's time lands inside a run.
#define MASK_ALL		15

// FRC set and read as two bytes, unmasked: the console's figures (vdp1_timing.py's CONSOLE, #428) were taken with
// this loop, cpu_frt_count_set/get as they were before #837. #837 masks interrupts around those accesses, which
// lengthens a pass of the poll loop (1300 reads to 1098 in SPR64_M0 on the native) and moves where in it FRC is
// sampled, so the library's versions would time a program the console never ran. Nothing can tear TEMP here: the
// runs go with every interrupt masked (MASK_ALL), so no handler reads FRC between the two bytes.
static inline void __always_inline
_frc_zero(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_ioregs->frch = 0;
	cpu_ioregs->frcl = 0;
}

static inline uint16_t __always_inline
_frc_get(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	const uint16_t high = cpu_ioregs->frch;
	const uint16_t low = cpu_ioregs->frcl;

	return (high << 8) | low;
}

// ---------- The lists ----------
// The preamble: the system clipping area over the 320 x 224 screen user_init sets, and the local coordinates at 0.
#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223
#define PREAMBLE_TABLES		2
// The most tables a case has: its preamble, LOCAL_1024's or SKIP_1024's commands and the draw end.
#define MAX_TABLES		(PREAMBLE_TABLES + 1024 + 1)

// Where the parts are put, by position (vdp1_timing_test.h's VT_POS_*).
#define IN_X			8
#define IN_Y			8
#define RIGHT_X			400
#define BELOW_Y			300
// ENTER's left edge: its lines are 464 dots long from far left of the area into it.
#define ENTER_LEFT_X		(-400)

// The character's bytes: a 64 x 64 character at 16 bits a dot, the largest.
#define CHAR_BYTES		(64 * 64 * 2)
// Not an end code in any colour mode, and with ECD and SPD set every dot is written whatever its code.
#define CHAR_FILL		0x5555
#define LUT_ENTRIES		16
// The Gouraud table's four corners at the middle value: the colour isn't changed, the calculation is still done.
#define GOURAUD_MIDDLE		0x4210
#define GOURAUD_ENTRIES		4

#define POLYGON_COLOR		RGB1555(1, 31, 8, 8)

#if VT_PARTS
#define _cases			parts_cases
#else
typedef struct vt_case {
	const char *name;
	uint8_t kind;
	uint16_t count;
	uint16_t side;
	uint8_t position;
	uint8_t color_mode;
	uint16_t pmod;
	uint16_t gap;
} vt_case_t;

static const vt_case_t _cases[] = {
#define CASE_ENTRY(name, kind, count, side, position, color_mode, pmod, gap) \
	{ #name, kind, count, side, position, color_mode, pmod, gap },
	VT_CASES(CASE_ENTRY)
#undef CASE_ENTRY
};
#endif

static_assert(sizeof(_cases) / sizeof(_cases[0]) == VT_CASE_COUNT);

static const uint8_t _timeline_cases[VT_TIMELINES] = {
	VT_TIMELINE_CASE_0, VT_TIMELINE_CASE_1, VT_TIMELINE_CASE_2
};

typedef struct vt_run {
	uint32_t ticks;
	uint32_t reads;
	uint32_t first_edsr;
} vt_run_t;

static vdp1_cmdt_t _cmdts[MAX_TABLES];
static vt_run_t _runs[VT_CASE_COUNT][VT_REPEATS];
static uint32_t _timeline[VT_TIMELINES][VT_TIMELINE_ENTRIES][2];
static uint32_t _timeline_count[VT_TIMELINES];
#if VT_PARTS
static uint32_t _dots[VT_CASE_COUNT];
#endif

// ---------- Building a list ----------

#if !VT_PARTS
static void
_position(uint8_t position, uint16_t side, int16_t *x, int16_t *y, int16_t *right)
{
	*x = IN_X;
	*y = IN_Y;

	switch (position) {
	case VT_POS_RIGHT:
		*x = RIGHT_X;
		break;
	case VT_POS_STRADDLE:
		*x = (int16_t)(SCREEN_LAST_X + 1 - (side / 2));
		break;
	case VT_POS_BELOW:
		*y = BELOW_Y;
		break;
	default:
		break;
	}

	*right = (int16_t)(*x + side - 1);

	if (position == VT_POS_ENTER) {
		*x = ENTER_LEFT_X;
	}
}

static void
_polygon_make(vdp1_cmdt_t *cmdt, const vt_case_t *c)
{
	int16_t x;
	int16_t y;
	int16_t right;

	_position(c->position, c->side, &x, &y, &right);

	const int16_t bottom = (int16_t)(y + c->side - 1);
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(x, y),
		INT16_VEC2_INITIALIZER(right, y),
		INT16_VEC2_INITIALIZER(right, bottom),
		INT16_VEC2_INITIALIZER(x, bottom)
	};
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = c->pmod };

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_set(cmdt, POLYGON_COLOR);
	vdp1_cmdt_vtx_set(cmdt, points);

	if ((c->pmod & VT_PMOD_GOURAUD) == VT_PMOD_GOURAUD) {
		vdp1_cmdt_gouraud_base_set(cmdt, VDP1_VRAM(GOURAUD_OFFSET));
	}
}

static void
_sprite_make(vdp1_cmdt_t *cmdt, const vt_case_t *c)
{
	int16_t x;
	int16_t y;
	int16_t right;

	_position(c->position, c->side, &x, &y, &right);

	// The colour mode in CMDPMOD bits 5-3 with the case's own bits (ST-013-R3, p. 79); mode 1 reads its colours
	// from the lookup table, the others from the colour bank 0 or the character itself.
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = (uint16_t)(c->pmod | (c->color_mode << 3)) };

	vdp1_cmdt_normal_sprite_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	// CMDCOLR: the lookup table's address / 8 (ST-013-R3, Figure 8.3); the bank modes use colour bank 0.
	cmdt->cmd_colr = (c->color_mode == 1) ? (uint16_t)(LUT_OFFSET >> 3) : 0;
	vdp1_cmdt_char_base_set(cmdt, VDP1_VRAM(CHAR_OFFSET));
	vdp1_cmdt_char_size_set(cmdt, c->side, c->side);
	cmdt->cmd_xa = x;
	cmdt->cmd_ya = y;
}
#endif /* !VT_PARTS */

static uint32_t
_list_make(const vt_case_t *c)
{
	uint32_t n = 0;

	(void)memset(_cmdts, 0, sizeof(_cmdts));

	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);

#if VT_PARTS == 2
	// perf_meter's end_only list is the draw end alone; the list before left the clipping as it is.
	if (c->kind == VT_KIND_BARE) {
#if !VT_CONTROL_NO_END
		vdp1_cmdt_end_set(&_cmdts[n]);
#endif
		return 1;
	}
#endif

	vdp1_cmdt_system_clip_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_cmdts[n], clip);
	n++;
	vdp1_cmdt_local_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_local_coord_set(&_cmdts[n], local);
	n++;
#if VT_PARTS
	n += parts_window_make(&_cmdts[n], c);
#endif

	for (uint32_t i = 0; i < c->count; i++, n++) {
		switch (c->kind) {
		case VT_KIND_SKIP:
			vdp1_cmdt_local_coord_set(&_cmdts[n]);
			vdp1_cmdt_vtx_local_coord_set(&_cmdts[n], local);
			vdp1_cmdt_jump_skip_next(&_cmdts[n]);
			break;
		case VT_KIND_LOCAL:
			vdp1_cmdt_local_coord_set(&_cmdts[n]);
			vdp1_cmdt_vtx_local_coord_set(&_cmdts[n], local);
			break;
#if VT_PARTS
		default:
			parts_command_make(&_cmdts[n], c, i, POLYGON_COLOR);
			break;
#else
		case VT_KIND_POLYGON:
			_polygon_make(&_cmdts[n], c);
			break;
		case VT_KIND_SPRITE:
			_sprite_make(&_cmdts[n], c);
			break;
		default:
			break;
#endif
		}
	}

#if !VT_CONTROL_NO_END
	vdp1_cmdt_end_set(&_cmdts[n]);
#endif
	n++;

	return n;
}

// The list into VDP1 VRAM a word at a time (the CPU's writes to VRAM, outside the timed run).
static void
_list_copy(uint32_t tables)
{
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)_cmdts;

	for (uint32_t i = 0; i < (tables * sizeof(vdp1_cmdt_t)) / 2; i++) {
		vram[i] = src[i];
	}
}

static void
_textures_make(void)
{
	volatile uint16_t * const chr = (volatile uint16_t *)VDP1_VRAM(CHAR_OFFSET);
	volatile uint16_t * const lut = (volatile uint16_t *)VDP1_VRAM(LUT_OFFSET);
	volatile uint16_t * const gouraud = (volatile uint16_t *)VDP1_VRAM(GOURAUD_OFFSET);

	for (uint32_t i = 0; i < CHAR_BYTES / 2; i++) {
		chr[i] = CHAR_FILL;
	}
	for (uint32_t i = 0; i < LUT_ENTRIES; i++) {
		lut[i] = POLYGON_COLOR.raw;
	}
	for (uint32_t i = 0; i < GOURAUD_ENTRIES; i++) {
		gouraud[i] = GOURAUD_MIDDLE;
	}
}

// ---------- The timed run ----------

// One run: FRC from 0, the PTMR write, then reads of FRC, COPR (a timeline's run only) and EDSR until CEF is 1. The
// ticks are the FRC read just before the EDSR read that saw CEF: the draw end came between the read before it and
// that one, so a run is known to within one pass of the loop (the reads it makes say how long a pass is). The repeats
// start their loop at different points of a pass, r turns of a delay apart: started all alike, the three see the draw
// end at the same point of a pass and the least of them can be a whole pass late, which by where the code fell was
// past sdk/tests/vdp1_timing.py's limit in one row or another (on chevoz: POLY64_MON 176 of 173, or SCL_ENTER1 192).
static void
_run(uint32_t k, uint32_t r, int32_t timeline)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint16_t gap = _cases[k].gap;
	vt_run_t * const run = &_runs[k][r];
	uint32_t high = 0;
	uint16_t before = 0;
	uint16_t copr_last = 0xFFFF;

	run->ticks = VT_TIMED_OUT;
	run->reads = 0;

	_frc_zero();
	vdp1_ioregs->ptmr = PTMR_PLOT;
	for (volatile uint32_t i = 0; i < (r * VT_REPEAT_DELAY_TURNS); i++) {
	}

	for (;;) {
		const uint16_t frc = _frc_get();

		// A pass is far shorter than a wrap of the 16-bit counter.
		if (frc < before) {
			high += 0x10000;
		}
		before = frc;

		const uint32_t now = high | frc;

		if (timeline >= 0) {
			const uint16_t copr = vdp1_ioregs->copr;

			if ((copr != copr_last) && (_timeline_count[timeline] < VT_TIMELINE_ENTRIES)) {
				_timeline[timeline][_timeline_count[timeline]][0] = copr;
				_timeline[timeline][_timeline_count[timeline]][1] = now;
				_timeline_count[timeline]++;
			}
			copr_last = copr;
		}

		const uint16_t edsr = vdp1_ioregs->edsr;

		if (run->reads == 0) {
			run->first_edsr = edsr;
		}
		run->reads++;

		if ((edsr & EDSR_CEF) == EDSR_CEF) {
			run->ticks = now;
			break;
		}
		if (now >= VT_TIMEOUT_TICKS) {
			break;
		}

		for (volatile uint32_t i = 0; i < gap; i++) {
		}
	}

	vdp1_ioregs->ptmr = PTMR_IDLE;
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

#if VT_PARTS
// A case's frame buffer. DIE and DIL take effect when the frame buffers change (ST-013-R3 p. 35), so one change is
// asked for (FCT 1) with them, and the manual mode comes back before anything is timed.
static void
_buffer_set(uint8_t buffer)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint16_t fbcr = parts_fbcr_get(buffer);

	_fields_wait(1);
	vdp1_ioregs->tvmr = parts_tvmr_get(buffer);
	vdp1_ioregs->fbcr = fbcr | FBCR_MANUAL_CHANGE;
	_fields_wait(SETTLE_FIELDS);
	vdp1_ioregs->fbcr = fbcr | FBCR_MANUAL_ERASE;
	_fields_wait(SETTLE_FIELDS);
}
#endif

static void
_measure(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);

	// FBCR right after a V-Blank-OUT, as the manual asks (4.2, p. 38), then the fields it needs to take.
	_fields_wait(1);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->fbcr = FBCR_MANUAL_ERASE;
	_fields_wait(SETTLE_FIELDS);

	_textures_make();
#if VT_PARTS
	parts_textures_make();

	uint8_t buffer = VT_BUFFER_16;
#endif

	for (uint32_t k = 0; k < VT_CASE_COUNT; k++) {
		int32_t timeline = -1;

		for (int32_t t = 0; t < VT_TIMELINES; t++) {
			if (_timeline_cases[t] == k) {
				timeline = t;
			}
		}

#if VT_PARTS
		if (_cases[k].buffer != buffer) {
			buffer = _cases[k].buffer;
			_buffer_set(buffer);
		}
		parts_dots_clear(buffer);
#endif
		_list_copy(_list_make(&_cases[k]));

		for (uint32_t r = 0; r < VT_REPEATS; r++) {
			_run(k, r, (r == 0) ? timeline : -1);
		}
#if VT_PARTS
		_dots[k] = parts_dots_count(buffer);
#endif
	}
#if VT_PARTS
	_buffer_set(VT_BUFFER_16);
#endif

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, VT_RECORD_OFFSET);

	record[VT_W_MAGIC] = VT_MAGIC;

	for (uint32_t k = 0; k < VT_CASE_COUNT; k++) {
		for (uint32_t r = 0; r < VT_REPEATS; r++) {
			const uint32_t w = VT_W_RUNS + VT_RUN_WORDS * ((k * VT_REPEATS) + r);

			record[w] = _runs[k][r].ticks;
			record[w + 1] = _runs[k][r].reads;
			record[w + 2] = _runs[k][r].first_edsr;
		}
	}

	for (uint32_t t = 0; t < VT_TIMELINES; t++) {
		for (uint32_t e = 0; e < VT_TIMELINE_ENTRIES; e++) {
			const uint32_t w = VT_W_TIMELINE + 2 * ((t * VT_TIMELINE_ENTRIES) + e);

			record[w] = _timeline[t][e][0];
			record[w + 1] = _timeline[t][e][1];
		}
		record[VT_W_TIMELINE_COUNT + t] = _timeline_count[t];
	}

#if VT_PARTS
	for (uint32_t k = 0; k < VT_CASE_COUNT; k++) {
		record[VT_W_DOTS + k] = _dots[k];
	}
#endif

	record[VT_W_DONE] = VT_DONE;
}

// ---------- The pages ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t
_cycles(uint32_t ticks)
{
	return (ticks == VT_TIMED_OUT) ? 0 : ticks * VT_CYCLES_PER_TICK;
}

// A case's row: its least and most cycles over its runs, the first run's reads, and a mark: T a run timed out, C a
// run's first read still had CEF set.
static void
_page_cases(uint32_t page)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
#if VT_PARTS
	dbgio_printf(AT(2, 1) "case        min cyc max cyc reads  dots");
#else
	dbgio_printf(AT(2, 1) "case          min cyc  max cyc reads");
#endif

	for (uint32_t row = 0; row < ROWS; row++) {
		const uint32_t k = (page * ROWS) + row;

		if (k >= VT_CASE_COUNT) {
			break;
		}

		uint32_t least = 0xFFFFFFFFUL;
		uint32_t most = 0;
		char mark = ' ';

		for (uint32_t r = 0; r < VT_REPEATS; r++) {
			const vt_run_t * const run = &_runs[k][r];

			if (run->ticks == VT_TIMED_OUT) {
				mark = 'T';
			} else if ((run->first_edsr & EDSR_CEF) == EDSR_CEF && mark == ' ') {
				mark = 'C';
			}

			const uint32_t cycles = _cycles(run->ticks);

			least = (cycles < least) ? cycles : least;
			most = (cycles > most) ? cycles : most;
		}

#if VT_PARTS
		dbgio_printf(ROW_AT "%-11s%8lu%8lu%6lu%c%5lu", (unsigned long)(FIRST_ROW + row), _cases[k].name,
		    (unsigned long)least, (unsigned long)most, (unsigned long)_runs[k][0].reads, mark,
		    (unsigned long)_dots[k]);
#else
		dbgio_printf(ROW_AT "%-13s%9lu%9lu%6lu%c", (unsigned long)(FIRST_ROW + row), _cases[k].name,
		    (unsigned long)least, (unsigned long)most, (unsigned long)_runs[k][0].reads, mark);
#endif
	}
}

// The timelines: each change of COPR (the table's address / 8, 4.8, p. 55) and the cycles at the read that saw it.
static void
_page_timelines(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION " COPR");
	dbgio_printf(AT(2, 1) "%-13s%-13s%-13s", _cases[VT_TIMELINE_CASE_0].name, _cases[VT_TIMELINE_CASE_1].name,
	    _cases[VT_TIMELINE_CASE_2].name);

	for (uint32_t row = 0; row < ROWS; row++) {
		dbgio_printf(ROW_AT, (unsigned long)(FIRST_ROW + row));

		for (uint32_t t = 0; t < VT_TIMELINES; t++) {
			if (row < _timeline_count[t]) {
				dbgio_printf("%04lx%8lu ", (unsigned long)_timeline[t][row][0],
				    (unsigned long)_cycles(_timeline[t][row][1]));
			} else {
				dbgio_printf("             ");
			}
		}
	}
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

#if VT_PARTS
	// The frame buffers change here, so what was drawn in them would cover the pages: the sprite layer isn't shown.
	for (uint32_t i = 0; i < SPRITE_REGISTERS; i++) {
		vdp2_sprite_priority_set(i, 0);
	}
#endif

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_measure();
	_record();

	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		if (page < CASE_PAGES) {
			_page_cases(page);
		} else {
			_page_timelines();
		}
		dbgio_printf(ROW_AT "complete! page %lu of %lu", (unsigned long)STATUS_ROW, (unsigned long)(page + 1),
		    (unsigned long)PAGES);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
