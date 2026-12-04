/**
 *    Name:         main.c
 *    Description:  The INTBACK in the display disc (#426): an INTBACK for the peripherals alone issued at a known
 *                  point, with the display active and, as the control, in V-BLANK, timed on the master's FRT from the
 *                  COMREG write to the fall of SF and to the SMPC's interrupt. Shown on the screen for a console.
 *                  0.2.0: 0.1.0 never left "measuring..." on the console (04-12-2026): every wait has an FRT
 *                  timeout that is recorded and passed, the case and the step in progress are on the screen before
 *                  each step, the issue points are counted on the FRT from the V-BLANK edges (TVSTAT) instead of
 *                  waited for on VCNT, and a first page records how VCNT reads on the console.
 *    Version:      0.2.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"intback_display 0.2.0 (#426)"

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define VCNT_ROW		2
#define FIELD_ROW		3
#define HEADER_ROW		5
#define FIRST_ROW		(HEADER_ROW + 1)
// The bytes of each case's first run, two cases a row, below the table.
#define BYTES_HEADER_ROW	(FIRST_ROW + CASE_COUNT + 1)
#define BYTES_FIRST_ROW		(BYTES_HEADER_ROW + 1)
#define STATUS_ROW		28

// ---------- The SMPC (ST-169-R1) ----------
// INTBACK's parameters (p.36-38): IREG0 00H no status; IREG1's PEN (bit 3) asks for the peripheral data, both ports
// in 15-byte mode (bits 7-4 at 0), OPE (bit 1) 0 the acquisition time optimized, 1 not; IREG2 always F0H.
#define IREG0_NO_STATUS		0x00
#define IREG1_PEN		0x08
#define IREG1_OPE		0x02
#define IREG2_INTBACK		0xF0
// IREG0's BREAK (bit 6) ends the peripheral phase (p.50), for a batch whose SR says more data remains.
#define IREG0_BREAK		0x40
// SR's NPE (bit 5): peripheral data remains (p.43).
#define SR_NPE			0x20
// SF (bit 0): busy while a command runs; set to 1 before COMREG is written (figure 2.2, p.14).
#define SF_BUSY			0x01
// The OREGs shown for each case's first run: port 1's status, ID and its two bytes (3.3).
#define OREGS_SHOWN		4

// ---------- The issue points ----------
// ST-169-R1 gives the INTBACK a window, V-BLANK from 300 us after V-BLANK-IN to V-BLANK-OUT (p.17, figure 2.5,
// p.56). The points are lines after a V-BLANK edge, seen on TVSTAT's VBLANK (ST-058-R2 p.22), counted on the FRT:
// 0.1.0 waited for VCNT values and hung on the console. A line's ticks are the field's ticks, measured, over its
// lines.
//? 263 lines a non-interlaced NTSC field (262.5 a frame of two fields) is the NTSC standard's; ST-058-R2's own
//? count of the field's lines is not quoted here. A point is off by its line number x the error, under 1% at 263.
#define LINES_PER_FIELD		263
#define EDGE_OUT		0	// lines after V-BLANK-OUT: the display
#define EDGE_IN			1	// lines after V-BLANK-IN: V-BLANK
// 300 us is ~5 lines of 63.5 us: 2 lines after V-BLANK-IN is before the window, 16 in it.
#define LINES_VBLANK_EARLY	2
#define LINES_VBLANK		16
#define LINES_EARLY		16
#define LINES_MIDDLE		112
#define LINES_LATE		200
#define LINES_LAST		222

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, over 4 fields at 26.8 MHz, so no wrap inside a wait.
#define CYCLES_PER_TICK		32
// Every wait gives up past this, ~4 fields: an answer at the next V-BLANK-OUT is under 1.3 fields away.
#define TIMEOUT_TICKS		60000
#define TIMED_OUT		0xFFFF
#define REPEATS			8
// The fields between two runs, for the SMPC to be idle again.
#define SETTLE_FIELDS		2
// The CPU's interrupt mask during a run: open, the SCU's mask lets only the SMPC's interrupt in.
#define MASK_NONE		0
// The VCNT probe's reads: enough to cover more than a field at a few hundred cycles a read.
#define VCNT_PROBE_READS	20000

// A run's flags, shown as letters: what timed out or was needed.
#define FLAG_IDLE		0x01	// 'W': SF still busy before the issue
#define FLAG_EDGE		0x02	// 'E': the V-BLANK edge never came
#define FLAG_IRQ		0x04	// 'I': no SMPC interrupt
#define FLAG_SF			0x08	// 'S': SF never fell
#define FLAG_BREAK		0x10	// 'B': a BREAK was sent
#define FLAG_STORM		0x20	// 'M': more than one interrupt in the run

typedef struct case_def {
	const char *name;
	uint8_t edge;
	uint16_t lines;
	uint8_t ireg1;
} case_def_t;

// The X-Men vs. Street Fighter case is IREG1 08H after V-BLANK-OUT (docs/decisions.md, #281/#279); the control is
// the same request in V-BLANK, whose answer the manual gives (collection from V-BLANK-OUT).
static const case_def_t _cases[] = {
	{ "vbl16",  EDGE_IN,  LINES_VBLANK,       IREG1_PEN },
	{ "vbl02",  EDGE_IN,  LINES_VBLANK_EARLY, IREG1_PEN },
	{ "d016",   EDGE_OUT, LINES_EARLY,        IREG1_PEN },
	{ "d112",   EDGE_OUT, LINES_MIDDLE,       IREG1_PEN },
	{ "d200",   EDGE_OUT, LINES_LATE,         IREG1_PEN },
	{ "d222",   EDGE_OUT, LINES_LAST,         IREG1_PEN },
	{ "vbl16o", EDGE_IN,  LINES_VBLANK,       IREG1_PEN | IREG1_OPE },
	{ "d016o",  EDGE_OUT, LINES_EARLY,        IREG1_PEN | IREG1_OPE },
	{ "d112o",  EDGE_OUT, LINES_MIDDLE,       IREG1_PEN | IREG1_OPE },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct run {
	uint16_t sf_ticks;
	uint16_t irq_ticks;
	uint16_t irq_vcnt;
	uint8_t irqs;
	uint8_t flags;
	uint8_t status_reg;
	uint8_t oreg[OREGS_SHOWN];
} run_t;

static run_t _runs[CASE_COUNT][REPEATS];

static volatile uint16_t _irq_ticks;
static volatile uint16_t _irq_vcnt;
static volatile uint8_t _irq_count;

// The field in FRT ticks, V-BLANK-OUT to V-BLANK-OUT, and a line's
static uint16_t _field_ticks;
static uint16_t _line_ticks;

// How VCNT reads: the least and most of a field's reads, latched as Janus latches it and read bare
static uint16_t _vcnt_latched_min;
static uint16_t _vcnt_latched_max;
static uint16_t _vcnt_bare_min;
static uint16_t _vcnt_bare_max;

// The SMPC's interrupt: the FRT and the latched VCNT at the first one of a run, and how many came. The
// trampoline's time is in it (a few dozen cycles).
static void
_smpc_handler(void)
{
	if (_irq_count == 0) {
		_irq_ticks = cpu_frt_count_get();
		vdp2_tvmd_extern_latch();
		_irq_vcnt = vdp2_tvmd_vcount_get();
	}
	if (_irq_count < 0xFF) {
		_irq_count++;
	}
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

// Waits for TVSTAT's VBLANK to read the level given, at most TIMEOUT_TICKS: whether it did
static bool
_vblank_level_wait(bool in)
{
	cpu_frt_count_set(0);

	while (vdp2_tvmd_vblank_in() != in) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			return false;
		}
	}

	return true;
}

// The edge: the other level first, then this one
static bool
_edge_wait(uint8_t edge)
{
	const bool in = (edge == EDGE_IN);

	return _vblank_level_wait(!in) && _vblank_level_wait(in);
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		(void)_edge_wait(EDGE_OUT);
	}
}

static uint8_t
_smpc_read(uint32_t reg)
{
	return MEMORY_READ(8, reg);
}

// The field's ticks, V-BLANK-OUT to V-BLANK-OUT; 0 if an edge didn't come
static void
_field_measure(void)
{
	_field_ticks = 0;

	if (!_edge_wait(EDGE_OUT)) {
		return;
	}
	if (!_vblank_level_wait(true)) {
		return;
	}

	const uint16_t to_in = cpu_frt_count_get();

	if (!_vblank_level_wait(false)) {
		return;
	}

	_field_ticks = to_in + cpu_frt_count_get();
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

// One run: the INTBACK issued at the case's point with FRC from 0, then SF and the interrupt watched until both have
// come or the time is out. A batch whose SR says more remains gets a BREAK, so that SF falls; so does a run still
// busy at its time out.
static void
_run(const case_def_t *c, run_t *run)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	run->sf_ticks = TIMED_OUT;
	run->irq_ticks = TIMED_OUT;
	run->irq_vcnt = 0;
	run->irqs = 0;
	run->flags = 0;
	run->status_reg = 0;

	cpu_frt_count_set(0);

	while ((*sf & SF_BUSY) != 0) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			run->flags |= FLAG_IDLE;
			break;
		}
	}

	MEMORY_WRITE(8, IREG(0), IREG0_NO_STATUS);
	MEMORY_WRITE(8, IREG(1), c->ireg1);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);

	if (!_edge_wait(c->edge)) {
		run->flags |= FLAG_EDGE;
	}

	const uint16_t delay = (uint16_t)(c->lines * _line_ticks);

	cpu_frt_count_set(0);
	while (cpu_frt_count_get() < delay) {
	}

	_irq_count = 0;
	*sf = SF_BUSY;
	cpu_frt_count_set(0);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	bool collected = false;

	for (;;) {
		const uint16_t now = cpu_frt_count_get();
		const bool busy = ((*sf & SF_BUSY) != 0);

		if (!busy && (run->sf_ticks == TIMED_OUT)) {
			run->sf_ticks = now;
		}

		if ((_irq_count != 0) && !collected) {
			collected = true;
			run->irq_ticks = _irq_ticks;
			run->irq_vcnt = _irq_vcnt;
			run->status_reg = _smpc_read(SMPC(SR));

			for (uint32_t i = 0; i < OREGS_SHOWN; i++) {
				run->oreg[i] = _smpc_read(OREG(i));
			}

			if (busy && ((run->status_reg & SR_NPE) != 0)) {
				MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
				run->flags |= FLAG_BREAK;
			}
		}

		if ((run->sf_ticks != TIMED_OUT) && collected) {
			break;
		}
		if (now >= TIMEOUT_TICKS) {
			if (busy) {
				MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
				run->flags |= FLAG_BREAK;
			}
			break;
		}
	}

	run->irqs = _irq_count;

	if (!collected) {
		run->flags |= FLAG_IRQ;
	}
	if (run->sf_ticks == TIMED_OUT) {
		run->flags |= FLAG_SF;
	}
	if (run->irqs > 1) {
		run->flags |= FLAG_STORM;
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

// The letters of a set of flags, at most 4
static void
_flags_text(uint8_t flags, char *text)
{
	static const char letters[] = "WEISBM";
	uint32_t n = 0;

	for (uint32_t bit = 0; (letters[bit] != '\0') && (n < 4); bit++) {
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
	dbgio_printf(ROW_AT "field %lu ticks, line %lu (x32 cyc)", (unsigned long)FIELD_ROW, (unsigned long)_field_ticks,
	    (unsigned long)_line_ticks);
}

// A case's row, in FRT ticks (x32 cycles) from COMREG: the least and most to the interrupt and to SF's fall, the
// latched VCNT at the first run's interrupt, and every flag any run had.
static void
_page(void)
{
	_page_head();
	dbgio_printf(ROW_AT "case   irqlo irqhi  sflo  sfhi  ln fl", (unsigned long)HEADER_ROW);

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		uint16_t irq_least = TIMED_OUT;
		uint16_t irq_most = 0;
		uint16_t sf_least = TIMED_OUT;
		uint16_t sf_most = 0;
		uint8_t flags = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			const run_t * const run = &_runs[k][r];

			flags |= run->flags;

			if (run->irq_ticks != TIMED_OUT) {
				irq_least = (run->irq_ticks < irq_least) ? run->irq_ticks : irq_least;
				irq_most = (run->irq_ticks > irq_most) ? run->irq_ticks : irq_most;
			}
			if (run->sf_ticks != TIMED_OUT) {
				sf_least = (run->sf_ticks < sf_least) ? run->sf_ticks : sf_least;
				sf_most = (run->sf_ticks > sf_most) ? run->sf_ticks : sf_most;
			}
		}

		char text[8];

		_flags_text(flags, text);

		// A count no run reached prints as 65535 (TIMED_OUT)
		dbgio_printf(ROW_AT "%-6s%6u%6u%6u%6u%4u %s", (unsigned long)(FIRST_ROW + k), _cases[k].name,
		    (unsigned int)irq_least, (unsigned int)irq_most, (unsigned int)sf_least, (unsigned int)sf_most,
		    (unsigned int)_runs[k][0].irq_vcnt, text);
	}

	dbgio_printf(ROW_AT "case  SR+OREG0-3 irqs (first run)", (unsigned long)BYTES_HEADER_ROW);

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const run_t * const run = &_runs[k][0];
		const uint32_t row = BYTES_FIRST_ROW + (k / 2);
		const uint32_t col = 1 + ((k % 2) * 20);

		dbgio_printf("\x1b[%lu;%luH%-7s%02x %02x%02x%02x%02x%2u", (unsigned long)row, (unsigned long)col,
		    _cases[k].name, (unsigned int)run->status_reg, (unsigned int)run->oreg[0], (unsigned int)run->oreg[1],
		    (unsigned int)run->oreg[2], (unsigned int)run->oreg[3], (unsigned int)run->irqs);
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

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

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
		(void)_edge_wait(EDGE_OUT);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
