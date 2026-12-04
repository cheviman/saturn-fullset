/**
 *    Name:         main.c
 *    Description:  The INTBACK in the display disc (#426): an INTBACK for the peripherals alone issued at a known
 *                  line, with the display active and, as the control, in V-BLANK, timed on the master's FRT from the
 *                  COMREG write to the fall of SF and to the SMPC's interrupt. Shown on the screen for a console.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"intback_display 0.1.0 (#426)"

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
#define FIRST_ROW		4
// The second table, the bytes of each case's first run, below the first.
#define BYTES_HEADER_ROW	(FIRST_ROW + CASE_COUNT + 1)
#define BYTES_FIRST_ROW		(BYTES_HEADER_ROW + 1)
#define STATUS_ROW		(BYTES_FIRST_ROW + CASE_COUNT + 1)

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
// The OREGs shown for each case's first run: port 1's status, ID and its two bytes, and port 2's status (3.3).
#define OREGS_SHOWN		5

// ---------- The lines (ST-058-R2) ----------
// 224 lines a field at NTSC: VCNT 0-223 the display, 224 V-BLANK-IN, up to 262 V-BLANK, 0 V-BLANK-OUT.
// ST-169-R1 gives the INTBACK a window, V-BLANK from 300 us after V-BLANK-IN to V-BLANK-OUT (p.17, figure 2.5,
// p.56). A line is 63.5 us at NTSC (ST-058-R2 table 2.2's 910 dots at 14.3 MHz), so 300 us is ~5 lines: 240 is in
// the window, 226 before it.
#define LINE_EARLY		16
#define LINE_MIDDLE		112
#define LINE_LATE		200
#define LINE_LAST		222
#define LINE_VBLANK_EARLY	226
#define LINE_VBLANK		240

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, over 4 fields at 26.8 MHz, so no wrap inside a run.
#define CYCLES_PER_TICK		32
// A run gives up past this, ~4 fields: an answer at the next V-BLANK-OUT is under 1.3 fields away.
#define TIMEOUT_TICKS		60000
#define TIMED_OUT		0xFFFF
#define REPEATS			8
// The fields between two runs, for the SMPC to be idle again.
#define SETTLE_FIELDS		2
// The CPU's interrupt mask during a run: open, the SCU's mask lets only the SMPC's interrupt in.
#define MASK_NONE		0

typedef struct case_def {
	const char *name;
	uint16_t line;
	uint8_t ireg1;
} case_def_t;

// The X-Men vs. Street Fighter case is IREG1 08H after V-BLANK-OUT (docs/decisions.md, #281/#279); the control is
// the same request in V-BLANK, whose answer the manual gives (collection from V-BLANK-OUT).
static const case_def_t _cases[] = {
	{ "vbl240",  LINE_VBLANK,       IREG1_PEN },
	{ "vbl226",  LINE_VBLANK_EARLY, IREG1_PEN },
	{ "d016",    LINE_EARLY,        IREG1_PEN },
	{ "d112",    LINE_MIDDLE,       IREG1_PEN },
	{ "d200",    LINE_LATE,         IREG1_PEN },
	{ "d222",    LINE_LAST,         IREG1_PEN },
	{ "vbl240o", LINE_VBLANK,       IREG1_PEN | IREG1_OPE },
	{ "d016o",   LINE_EARLY,        IREG1_PEN | IREG1_OPE },
	{ "d112o",   LINE_MIDDLE,       IREG1_PEN | IREG1_OPE },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct run {
	uint16_t sf_ticks;
	uint16_t irq_ticks;
	uint16_t irq_vcnt;
	uint8_t status_reg;
	uint8_t broke;
	uint8_t oreg[OREGS_SHOWN];
} run_t;

static run_t _runs[CASE_COUNT][REPEATS];

static volatile uint16_t _irq_ticks;
static volatile uint16_t _irq_vcnt;
static volatile bool _irq_seen;

// The SMPC's interrupt: the FRT and the line when it came. The trampoline's time is in it (a few dozen cycles).
static void
_smpc_handler(void)
{
	_irq_ticks = cpu_frt_count_get();
	vdp2_tvmd_extern_latch();
	_irq_vcnt = vdp2_tvmd_vcount_get();
	_irq_seen = true;
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

static uint8_t
_smpc_read(uint32_t reg)
{
	return MEMORY_READ(8, reg);
}

// One run: the INTBACK issued at the case's line with FRC from 0, then SF and the interrupt watched until both have
// come or the time is out. A batch whose SR says more remains gets a BREAK, so that SF falls.
static void
_run(const case_def_t *c, run_t *run)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	run->sf_ticks = TIMED_OUT;
	run->irq_ticks = TIMED_OUT;
	run->irq_vcnt = 0;
	run->broke = 0;

	// A run before this one that timed out may have left the SMPC busy: bounded, so the disc still shows its page.
	cpu_frt_count_set(0);
	while (((*sf & SF_BUSY) != 0) && (cpu_frt_count_get() < TIMEOUT_TICKS)) {
	}

	_irq_seen = false;

	MEMORY_WRITE(8, IREG(0), IREG0_NO_STATUS);
	MEMORY_WRITE(8, IREG(1), c->ireg1);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);

	vdp2_tvmd_vcount_wait(c->line);

	*sf = SF_BUSY;
	cpu_frt_count_set(0);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	for (;;) {
		const uint16_t now = cpu_frt_count_get();
		const bool busy = ((*sf & SF_BUSY) != 0);

		if (!busy && (run->sf_ticks == TIMED_OUT)) {
			run->sf_ticks = now;
		}

		if (_irq_seen && (run->irq_ticks == TIMED_OUT)) {
			run->irq_ticks = _irq_ticks;
			run->irq_vcnt = _irq_vcnt;
			run->status_reg = _smpc_read(SMPC(SR));

			for (uint32_t i = 0; i < OREGS_SHOWN; i++) {
				run->oreg[i] = _smpc_read(OREG(i));
			}

			if (busy && ((run->status_reg & SR_NPE) != 0)) {
				MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
				run->broke = 1;
			}
		}

		if ((run->sf_ticks != TIMED_OUT) && (run->irq_ticks != TIMED_OUT)) {
			break;
		}
		if (now >= TIMEOUT_TICKS) {
			// Still busy at the end: a BREAK, so the next run finds the SMPC idle.
			if (busy) {
				MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
				run->broke = 1;
			}
			break;
		}
	}
}

static void
_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_ihr_set(SCU_IC_INTERRUPT_SYSTEM_MANAGER, _smpc_handler);
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~SCU_IC_MASK_SYSTEM_MANAGER);
	cpu_intc_mask_set(MASK_NONE);

	// Interleaved: each repeat runs every case once, so a drift over time touches them all alike.
	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CASE_COUNT; k++) {
			_fields_wait(SETTLE_FIELDS);
			_run(&_cases[k], &_runs[k][r]);
		}
	}

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);
}

// ---------- The page ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t
_cycles(uint16_t ticks)
{
	return (ticks == TIMED_OUT) ? 0 : (uint32_t)ticks * CYCLES_PER_TICK;
}

// A case's row: the least and most cycles to the interrupt and to SF's fall, and the line of the first run's
// interrupt; a mark: T a run timed out, B a run needed a BREAK.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles from COMREG, CPU clk / FRT x32");
	dbgio_printf(AT(3, 1) "case   irq min irq max sf min sf max  ln");

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		uint32_t irq_least = 0xFFFFFFFFUL;
		uint32_t irq_most = 0;
		uint32_t sf_least = 0xFFFFFFFFUL;
		uint32_t sf_most = 0;
		char mark = ' ';

		for (uint32_t r = 0; r < REPEATS; r++) {
			const run_t * const run = &_runs[k][r];

			if ((run->irq_ticks == TIMED_OUT) || (run->sf_ticks == TIMED_OUT)) {
				mark = 'T';
			} else if (run->broke && (mark == ' ')) {
				mark = 'B';
			}

			const uint32_t irq = _cycles(run->irq_ticks);
			const uint32_t sfc = _cycles(run->sf_ticks);

			irq_least = (irq < irq_least) ? irq : irq_least;
			irq_most = (irq > irq_most) ? irq : irq_most;
			sf_least = (sfc < sf_least) ? sfc : sf_least;
			sf_most = (sfc > sf_most) ? sfc : sf_most;
		}

		dbgio_printf(ROW_AT "%-7s%7lu%7lu%7lu%7lu%4lu%c", (unsigned long)(FIRST_ROW + k), _cases[k].name,
		    (unsigned long)irq_least, (unsigned long)irq_most, (unsigned long)sf_least, (unsigned long)sf_most,
		    (unsigned long)_runs[k][0].irq_vcnt, mark);
	}

	dbgio_printf(ROW_AT "case    SR OREG0-4 (first run)", (unsigned long)BYTES_HEADER_ROW);

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const run_t * const run = &_runs[k][0];

		dbgio_printf(ROW_AT "%-7s %02x %02x %02x %02x %02x %02x", (unsigned long)(BYTES_FIRST_ROW + k),
		    _cases[k].name, (unsigned int)run->status_reg, (unsigned int)run->oreg[0], (unsigned int)run->oreg[1],
		    (unsigned int)run->oreg[2], (unsigned int)run->oreg[3], (unsigned int)run->oreg[4]);
	}

	dbgio_printf(ROW_AT "complete!", (unsigned long)STATUS_ROW);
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
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_measure();

	_page();
	_screen_show();

	for (;;) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
