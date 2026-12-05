/**
 *    Name:         main.c
 *    Description:  The INTBACK session disc (#281): an INTBACK for the status and the peripherals (IREG0 01H,
 *                  IREG1 08H) followed through its peripheral phase on the master's FRT. Each case answers one of
 *                  the native's rules that no console run backs yet: SF after the status (ST-169-R1 p.43), the
 *                  batch at V-BLANK-OUT (p.17), the end with the last batch, at V-BLANK-IN and on BREAK (p.50), a
 *                  continue in the display, an INTBACK issued in the display, and an IREG0 write that doesn't
 *                  reverse bit 7. Shown on the screen for a console run through SAROO.
 *                  The screen, the V-BLANK edges on TVSTAT and the VCNT probe are intback_display's (#426, branch
 *                  claude/con-426-0a4830, a653a3e1), whose disc times an INTBACK for the peripherals alone.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"intback_session 0.1.0 (#281)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define VCNT_ROW		2
#define FIELD_ROW		3
#define HEADER_ROW		5
#define FIRST_ROW		(HEADER_ROW + 2)
// Two rows a case
#define ROWS_PER_CASE		2
#define BYTES_ROW		(FIRST_ROW + (CASE_COUNT * ROWS_PER_CASE) + 1)
#define STATUS_ROW		28

// ---------- The SMPC (ST-169-R1) ----------
// The INTBACK that acquires the peripheral data after the status (p.43): IREG0 01H all the status, IREG1 08H both
// ports in 15-byte mode with PEN 1 and OPE 0 (the acquisition time optimized), IREG2 F0H.
#define IREG0_STATUS		0x01
#define IREG1_PEN		0x08
#define IREG2_INTBACK		0xF0
// The SH-2 asks the SMPC to continue by flipping IREG bit 7; a break request is signalled by putting
// a 1 into IREG0's bit 6 (p.50). INTBACK's own IREG0 (01H) holds bit 7 at 0, so the first continue
// writes it at 1 and the next at 0.
#define IREG0_CONT		0x80
#define IREG0_CONT_AGAIN	0x00
#define IREG0_BREAK		0x40
// SR (p.66): bit 7 always 1, PDL bit 6 (the first batch), NPE bit 5 (peripheral data remains).
#define SR_NPE			0x20
// SF (p.6): set by the SH-2 to 01H before a command, reset by the SMPC when the command has ended.
#define SF_BUSY			0x01
// The OREGs kept for the batch (OREG0-3: port 1's status, ID and two bytes of data, 3.3)
#define OREGS_KEPT		4
// No action: a case whose second continue isn't sent
#define ACT_NONE		0xFF

// ---------- The points ----------
// The V-BLANK edges seen on TVSTAT's VBLANK (ST-058-R2 p.22), the lines after them counted on the FRT from the
// field's ticks, measured, over its lines (intback_display's method: waiting for VCNT values hung on the console).
//? 263 lines a non-interlaced NTSC field is the NTSC standard's; ST-058-R2's own count is not quoted here. A point
//? is off by its line number x the error, under 1% at 263.
#define LINES_PER_FIELD		263
#define EDGE_OUT		0	// V-BLANK-OUT: the display begins
#define EDGE_IN			1	// V-BLANK-IN: V-BLANK begins
// The INTBACK's window is V-BLANK, from 300 us after V-BLANK-IN to V-BLANK-OUT (p.17, figure 2.5): 300 us is ~5
// lines of 63.5 us, so 16 lines after V-BLANK-IN is in it, and 16 after V-BLANK-OUT is in the display.
#define LINES_ISSUE		16
// The display's middle, for a continue there
#define LINES_MIDDLE		112
// After an interrupt, the SH-2 waits this many lines before it writes IREG0: SF's level after the interrupt is
// seen first.
#define LINES_HOLD		2

// ---------- The timing ----------
// FRT at the CPU clock / 128: 16 bits are 8.4 M cycles, over 17 fields at 26.8 MHz, so a whole run is timed from
// the COMREG write without a wrap. A tick is 128 cycles, ~4.8 us: a line is ~13 ticks.
#define CYCLES_PER_TICK		128
// Every wait gives up past this, ~3.4 fields: an answer at the next V-BLANK-OUT is under 1.2 fields away.
#define TIMEOUT_TICKS		12000
#define NONE			0xFFFF
#define REPEATS			8
// The fields between two runs, for the SMPC to be idle again.
#define SETTLE_FIELDS		2
// The CPU's interrupt mask during a run: open, the SCU's mask lets only the SMPC's interrupt in.
#define MASK_NONE		0
// The VCNT probe's reads: enough to cover more than a field at a few hundred cycles a read.
#define VCNT_PROBE_READS	20000
// The interrupts and SF changes a run keeps
#define IRQS_KEPT		4
#define SF_CHANGES_KEPT		8

// A run's flags, shown as letters
#define FLAG_IDLE		0x01	// 'W': SF still busy before the issue
#define FLAG_EDGE		0x02	// 'E': a V-BLANK edge never came
#define FLAG_STATUS		0x04	// 'S': no interrupt for the status
#define FLAG_CLEANUP		0x08	// 'B': SF still busy at the run's end: a BREAK was sent
#define FLAG_LOST		0x10	// 'L': SF still busy after that BREAK

// Where the first IREG0 write goes, after the status's interrupt
#define AT_HOLD			0	// LINES_HOLD lines after it
#define AT_OUT			1	// the act's lines after the next V-BLANK-OUT
#define AT_OUT_IN		2	// the act's lines after the next V-BLANK-OUT and then V-BLANK-IN

typedef struct case_def {
	const char *name;
	// The INTBACK's point: lines after an edge
	uint8_t issue_edge;
	uint16_t issue_lines;
	// The first IREG0 write: where and what
	uint8_t act_at;
	uint16_t act_lines;
	uint8_t act1;
	// The second, LINES_HOLD lines after the batch's interrupt, if one came
	uint8_t act2;
} case_def_t;

// What each case asks, and what ST-169-R1 answers (the control's part):
// end:  continue in V-BLANK; the batch at V-BLANK-OUT (p.17); a second continue after the last batch gets nothing,
//       the command having ended (p.50 1, p.53) -- the native before #281 collected again.
// brk:  BREAK after the status: the command ends (p.50 3, Table 3.2); SF's fall and any interrupt are timed.
// late: the continue after the next V-BLANK-IN: the collection was not completed by V-BLANK-IN (p.50 2).
// disp: the continue in the display, after V-BLANK-OUT: not described; the native answers at once.
// out:  the INTBACK itself in the display, outside p.17's window: not described.
// same: IREG0 rewritten with 01H (bit 7 not reversed), as for a new INTBACK's parameters: not a continue by p.50's
//       words; the native took the first write of any value as one.
static const case_def_t _cases[] = {
	{ "end",  EDGE_IN,  LINES_ISSUE, AT_HOLD,   0,            IREG0_CONT,   IREG0_CONT_AGAIN },
	{ "brk",  EDGE_IN,  LINES_ISSUE, AT_HOLD,   0,            IREG0_BREAK,  ACT_NONE         },
	{ "late", EDGE_IN,  LINES_ISSUE, AT_OUT_IN, LINES_ISSUE,  IREG0_CONT,   IREG0_CONT_AGAIN },
	{ "disp", EDGE_IN,  LINES_ISSUE, AT_OUT,    LINES_MIDDLE, IREG0_CONT,   IREG0_CONT_AGAIN },
	{ "out",  EDGE_OUT, LINES_ISSUE, AT_HOLD,   0,            IREG0_CONT,   IREG0_CONT_AGAIN },
	{ "same", EDGE_IN,  LINES_ISSUE, AT_HOLD,   0,            IREG0_STATUS, ACT_NONE         },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct irq {
	uint16_t ticks;
	uint16_t vcnt;
	uint8_t sr;
	uint8_t oreg[OREGS_KEPT];
} irq_t;

typedef struct sf_change {
	uint16_t ticks;
	uint16_t vcnt;
	uint8_t level;
} sf_change_t;

// A run: every tick counted from the COMREG write
typedef struct run {
	irq_t irq[IRQS_KEPT];
	// Counted by the interrupt while the SH-2 polls it
	volatile uint8_t irqs;
	sf_change_t sf[SF_CHANGES_KEPT];
	uint8_t sf_changes;
	// The IREG0 writes' ticks, NONE if not made
	uint16_t act1_ticks;
	uint16_t act2_ticks;
	// SF at the end of the run, before the cleanup
	uint8_t sf_end;
	uint8_t flags;
} run_t;

static run_t _runs[CASE_COUNT][REPEATS];

// Written by the SMPC's interrupt: the run in progress
static run_t * volatile _irq_run;

// The field in FRT ticks, V-BLANK-OUT to V-BLANK-OUT, and a line's
static uint16_t _field_ticks;
static uint16_t _line_ticks;

// How VCNT reads: the least and most of a field's reads, latched and bare
static uint16_t _vcnt_latched_min;
static uint16_t _vcnt_latched_max;
static uint16_t _vcnt_bare_min;
static uint16_t _vcnt_bare_max;

static uint8_t
_smpc_read(uint32_t reg)
{
	return MEMORY_READ(8, reg);
}

static uint16_t
_vcnt_get(void)
{
	vdp2_tvmd_extern_latch();

	return vdp2_tvmd_vcount_get();
}

// The SMPC's interrupt: its FRT, latched VCNT, SR and first OREGs, read before the SH-2 writes IREG0 again. The
// trampoline's time is in it (a few dozen cycles, under a tick).
static void
_smpc_handler(void)
{
	run_t * const run = _irq_run;

	if ((run == NULL) || (run->irqs >= IRQS_KEPT)) {
		return;
	}

	irq_t * const irq = &run->irq[run->irqs];

	irq->ticks = cpu_frt_count_get();
	irq->vcnt = _vcnt_get();
	irq->sr = _smpc_read(SMPC(SR));

	for (uint32_t i = 0; i < OREGS_KEPT; i++) {
		irq->oreg[i] = _smpc_read(OREG(i));
	}

	run->irqs++;
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The case and step in progress, on the status row, shown before the step: a hang shows where it is.
static void
_status(const char *name, uint32_t r, const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s rep %lu: %s", (unsigned long)STATUS_ROW, name, (unsigned long)r, step);
	_screen_show();
}

// ---------- The waits: on FRT deltas, never resetting it inside a run ----------

static uint8_t _sf_level;

// SF's changes during a run, with their tick and VCNT
static void
_sf_poll(run_t *run)
{
	const uint8_t level = _smpc_read(SMPC(SF)) & SF_BUSY;

	if ((run == NULL) || (level == _sf_level)) {
		return;
	}

	_sf_level = level;

	if (run->sf_changes < SF_CHANGES_KEPT) {
		sf_change_t * const change = &run->sf[run->sf_changes++];

		change->ticks = cpu_frt_count_get();
		change->vcnt = _vcnt_get();
		change->level = level;
	}
}

// Waits for TVSTAT's VBLANK to read the level given, at most TIMEOUT_TICKS: whether it did
static bool
_vblank_level_wait(bool in, run_t *run)
{
	const uint16_t start = cpu_frt_count_get();

	while (vdp2_tvmd_vblank_in() != in) {
		_sf_poll(run);

		if ((uint16_t)(cpu_frt_count_get() - start) >= TIMEOUT_TICKS) {
			return false;
		}
	}

	return true;
}

// The edge: the other level first, then this one
static bool
_edge_wait(uint8_t edge, run_t *run)
{
	const bool in = (edge == EDGE_IN);

	return _vblank_level_wait(!in, run) && _vblank_level_wait(in, run);
}

static void
_ticks_wait(uint16_t ticks, run_t *run)
{
	const uint16_t start = cpu_frt_count_get();

	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
		_sf_poll(run);
	}
}

// Waits for the run's interrupt count to reach the one given, at most TIMEOUT_TICKS: whether it did
static bool
_irq_wait(run_t *run, uint8_t count)
{
	const uint16_t start = cpu_frt_count_get();

	while (run->irqs < count) {
		_sf_poll(run);

		if ((uint16_t)(cpu_frt_count_get() - start) >= TIMEOUT_TICKS) {
			return false;
		}
	}

	return true;
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		(void)_edge_wait(EDGE_OUT, NULL);
	}
}

// The field's ticks, V-BLANK-OUT to V-BLANK-OUT; 0 if an edge didn't come
static void
_field_measure(void)
{
	_field_ticks = 0;

	if (!_edge_wait(EDGE_OUT, NULL)) {
		return;
	}

	const uint16_t start = cpu_frt_count_get();

	if (!_edge_wait(EDGE_OUT, NULL)) {
		return;
	}

	_field_ticks = (uint16_t)(cpu_frt_count_get() - start);
	_line_ticks = _field_ticks / LINES_PER_FIELD;
}

static void
_vcnt_probe(void)
{
	_vcnt_latched_min = 0xFFFF;
	_vcnt_latched_max = 0;
	_vcnt_bare_min = 0xFFFF;
	_vcnt_bare_max = 0;

	for (uint32_t i = 0; i < VCNT_PROBE_READS; i++) {
		vdp2_tvmd_extern_latch();

		const uint16_t latched = vdp2_tvmd_vcount_get();
		const uint16_t bare = vdp2_tvmd_vcount_get();

		_vcnt_latched_min = (latched < _vcnt_latched_min) ? latched : _vcnt_latched_min;
		_vcnt_latched_max = (latched > _vcnt_latched_max) ? latched : _vcnt_latched_max;
		_vcnt_bare_min = (bare < _vcnt_bare_min) ? bare : _vcnt_bare_min;
		_vcnt_bare_max = (bare > _vcnt_bare_max) ? bare : _vcnt_bare_max;
	}
}

// ---------- A run ----------

// The first IREG0 write's point, after the status's interrupt
static void
_act_point_wait(const case_def_t *c, run_t *run)
{
	switch (c->act_at) {
	case AT_OUT:
		if (!_edge_wait(EDGE_OUT, run)) {
			run->flags |= FLAG_EDGE;
		}
		break;
	case AT_OUT_IN:
		if (!_edge_wait(EDGE_OUT, run) || !_edge_wait(EDGE_IN, run)) {
			run->flags |= FLAG_EDGE;
		}
		break;
	default:
		break;
	}

	const uint16_t lines = (c->act_at == AT_HOLD) ? LINES_HOLD : c->act_lines;

	_ticks_wait((uint16_t)(lines * _line_ticks), run);
}

// One run: the INTBACK issued at the case's point with FRC from 0; the status's interrupt; the first IREG0 write at
// the case's point; the batch's interrupt, if one comes; the second IREG0 write after it, and whatever comes next.
// SF's changes are kept all along. A run whose SF is still busy at the end gets a BREAK, for the next.
static void
_run(const case_def_t *c, run_t *run)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	run->irqs = 0;
	run->sf_changes = 0;
	run->act1_ticks = NONE;
	run->act2_ticks = NONE;
	run->sf_end = 0;
	run->flags = 0;

	const uint16_t idle_start = cpu_frt_count_get();

	while ((*sf & SF_BUSY) != 0) {
		if ((uint16_t)(cpu_frt_count_get() - idle_start) >= TIMEOUT_TICKS) {
			run->flags |= FLAG_IDLE;
			break;
		}
	}

	MEMORY_WRITE(8, IREG(0), IREG0_STATUS);
	MEMORY_WRITE(8, IREG(1), IREG1_PEN);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);

	if (!_edge_wait(c->issue_edge, NULL)) {
		run->flags |= FLAG_EDGE;
	}

	_ticks_wait((uint16_t)(c->issue_lines * _line_ticks), NULL);

	_irq_run = run;
	*sf = SF_BUSY;
	_sf_level = SF_BUSY;
	cpu_frt_count_set(0);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	if (!_irq_wait(run, 1)) {
		run->flags |= FLAG_STATUS;
	} else {
		_act_point_wait(c, run);

		run->act1_ticks = cpu_frt_count_get();
		MEMORY_WRITE(8, IREG(0), c->act1);

		const bool batch = _irq_wait(run, 2);

		if (batch && (c->act2 != ACT_NONE)) {
			_ticks_wait((uint16_t)(LINES_HOLD * _line_ticks), run);

			run->act2_ticks = cpu_frt_count_get();
			MEMORY_WRITE(8, IREG(0), c->act2);

			(void)_irq_wait(run, 3);
		} else if (batch) {
			// Time for a third interrupt that nothing asked for
			(void)_irq_wait(run, 3);
		}
	}

	_sf_poll(run);
	run->sf_end = _sf_level;
	_irq_run = NULL;

	if ((*sf & SF_BUSY) != 0) {
		run->flags |= FLAG_CLEANUP;
		MEMORY_WRITE(8, IREG(0), IREG0_BREAK);

		const uint16_t start = cpu_frt_count_get();

		while ((*sf & SF_BUSY) != 0) {
			if ((uint16_t)(cpu_frt_count_get() - start) >= TIMEOUT_TICKS) {
				run->flags |= FLAG_LOST;
				break;
			}
		}
	}
}

static void
_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_ihr_set(SCU_IC_INTERRUPT_SYSTEM_MANAGER, _smpc_handler);

	// Interleaved: each repeat runs every case once, so a drift over time touches them all alike. The masks are
	// back between runs, for the status row to be shown.
	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CASE_COUNT; k++) {
			_status(_cases[k].name, r, "settle");
			_fields_wait(SETTLE_FIELDS);

			_status(_cases[k].name, r, "run");
			scu_ic_mask_set(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SYSTEM_MANAGER);
			cpu_intc_mask_set(MASK_NONE);

			_run(&_cases[k], &_runs[k][r]);

			scu_ic_mask_set(scu_mask);
			cpu_intc_mask_set(cpu_mask);
		}
	}
}

// ---------- The page ----------

// The first SF fall at or after a tick and before another (NONE: no end), or NULL
static const sf_change_t *
_sf_fall(const run_t *run, uint16_t from, uint16_t to)
{
	for (uint32_t i = 0; i < run->sf_changes; i++) {
		const sf_change_t * const change = &run->sf[i];

		if ((change->level == 0) && (change->ticks >= from) && ((to == NONE) || (change->ticks < to))) {
			return change;
		}
	}

	return NULL;
}

// A number, or "-" when there is none, right-aligned in width
static void
_num_text(char *text, uint32_t width, bool has, uint32_t value)
{
	if (has) {
		(void)snprintf(text, width + 1, "%*lu", (int)width, (unsigned long)value);
	} else {
		(void)snprintf(text, width + 1, "%*s", (int)width, "-");
	}
}

// The letters of a set of flags
static void
_flags_text(uint8_t flags, char *text)
{
	static const char letters[] = "WESBL";
	uint32_t n = 0;

	for (uint32_t bit = 0; letters[bit] != '\0'; bit++) {
		if ((flags & (1U << bit)) != 0) {
			text[n++] = letters[bit];
		}
	}
	text[n] = '\0';
}

static void
_page_head(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(ROW_AT "vcnt latch %lu-%lu bare %lu-%lu", (unsigned long)VCNT_ROW,
	    (unsigned long)_vcnt_latched_min, (unsigned long)_vcnt_latched_max, (unsigned long)_vcnt_bare_min,
	    (unsigned long)_vcnt_bare_max);
	dbgio_printf(ROW_AT "field %lu ticks, line %lu (x128 cyc)", (unsigned long)FIELD_ROW,
	    (unsigned long)_field_ticks, (unsigned long)_line_ticks);
}

// A case's two rows, from its first run, in FRT ticks (x128 cycles) and latched VCNTs:
//  row 1: st  the status's interrupt, ticks from COMREG, and its VCNT;
//         sf  the VCNT where SF fell between that interrupt and the first IREG0 write ("-" it stayed busy);
//         b   the batch's interrupt, ticks from the first IREG0 write, its VCNT and SR.
//  row 2: f   SF's first fall after the first IREG0 write, ticks from it;
//         c   a third interrupt, ticks from the second IREG0 write (or from the batch when none is sent), and VCNT;
//         n   the interrupts of every run, least-most; e SF at the end (1 busy); the flags of every run.
static void
_page(void)
{
	_page_head();
	dbgio_printf(ROW_AT "case st   v  sf    b    v  sr", (unsigned long)HEADER_ROW);
	dbgio_printf(ROW_AT "      f      c    v  n   e fl", (unsigned long)(HEADER_ROW + 1));

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const run_t * const run = &_runs[k][0];
		const bool status = (run->irqs >= 1);
		const bool batch = (run->irqs >= 2);
		const bool third = (run->irqs >= 3);
		const uint16_t act1 = run->act1_ticks;
		const sf_change_t * const sf_status = status ? _sf_fall(run, run->irq[0].ticks, act1) : NULL;
		const sf_change_t * const sf_act = (act1 != NONE) ? _sf_fall(run, act1, NONE) : NULL;
		const uint16_t third_from = (run->act2_ticks != NONE) ? run->act2_ticks : (batch ? run->irq[1].ticks : 0);

		uint8_t irqs_least = 0xFF;
		uint8_t irqs_most = 0;
		uint8_t flags = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			const run_t * const each = &_runs[k][r];

			irqs_least = (each->irqs < irqs_least) ? each->irqs : irqs_least;
			irqs_most = (each->irqs > irqs_most) ? each->irqs : irqs_most;
			flags |= each->flags;
		}

		char st[6], stv[4], sfv[4], b[6], bv[4], f[6], cc[6], cv[4], fl[8];

		_num_text(st, 4, status, status ? run->irq[0].ticks : 0);
		_num_text(stv, 3, status, status ? run->irq[0].vcnt : 0);
		_num_text(sfv, 3, sf_status != NULL, (sf_status != NULL) ? sf_status->vcnt : 0);
		_num_text(b, 5, batch, batch ? (uint16_t)(run->irq[1].ticks - act1) : 0);
		_num_text(bv, 3, batch, batch ? run->irq[1].vcnt : 0);
		_num_text(f, 5, sf_act != NULL, (sf_act != NULL) ? (uint16_t)(sf_act->ticks - act1) : 0);
		_num_text(cc, 5, third, third ? (uint16_t)(run->irq[2].ticks - third_from) : 0);
		_num_text(cv, 3, third, third ? run->irq[2].vcnt : 0);
		_flags_text(flags, fl);

		const uint32_t row = FIRST_ROW + (k * ROWS_PER_CASE);

		dbgio_printf(ROW_AT "%-4s%s %s %s %s %s  %02x", (unsigned long)row, _cases[k].name, st, stv, sfv, b, bv,
		    (unsigned int)(batch ? run->irq[1].sr : 0));
		dbgio_printf(ROW_AT "   %s  %s %s  %u-%u %u %s", (unsigned long)(row + 1), f, cc, cv,
		    (unsigned int)irqs_least, (unsigned int)irqs_most, (unsigned int)run->sf_end, fl);
	}

	// The status's SR and the batch's SR and OREG0-3 of "end", the control: the batch is peripheral data
	const run_t * const control = &_runs[0][0];

	if (control->irqs >= 2) {
		dbgio_printf(ROW_AT "end: st sr %02x b sr %02x %02x%02x%02x%02x", (unsigned long)BYTES_ROW,
		    (unsigned int)control->irq[0].sr, (unsigned int)control->irq[1].sr,
		    (unsigned int)control->irq[1].oreg[0], (unsigned int)control->irq[1].oreg[1],
		    (unsigned int)control->irq[1].oreg[2], (unsigned int)control->irq[1].oreg[3]);
	}

	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_status("start", 0, "field");
	_field_measure();
	_status("start", 0, "vcnt");
	_vcnt_probe();
	_page_head();
	_screen_show();

	_measure();

	_page();
	_screen_show();

	for (;;) {
		(void)_edge_wait(EDGE_OUT, NULL);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
