/**
 *    Name:         main.c
 *    Description:  The SCU mask change disc (#780): whether scu_ic_mask_chg(and_mask, or_mask), which sets IMS =
 *                  (the BIOS's copy of IMS & and_mask) | or_mask, resets the IST bit of a source while it is pending:
 *                  timer 0 unmasked by it, kept masked by it, left masked while it unmasks another source, and
 *                  already unmasked while it unmasks another, each with SR's mask at 15 so that nothing takes the
 *                  interrupt before the bit is read. On the native emulator with BIOS 1.01a only the bit of what the
 *                  call unmasks is reset and that fire is lost (0.1.0's rows under "native"). The control is the
 *                  direct IMS write. The console (SAROO, 15-12-2026) answered: the call loses nothing, as the direct write
 *                  (both read the bit 0 after the unmask and take the interrupt once at the open), and the bit stays 1
 *                  after the interrupt in "bkeep"; the native differs in dir, bios and bkeep (#822).
 *                  0.2.0 (#822): two cases separate the readings of those rows. "dirnw" and "bkpnw" are dir and
 *                  bkeep without the write of 1s to IST after the rise (Table 3.8's keep), which 0.1.0 made in every
 *                  case; and a second table shows the handler's first IST read for each case, with "ack" (scu_ist's
 *                  case, timer 0 taken as it rises) as that column's control. 0.1.0's five cases run as they did, so
 *                  their rows are compared with #780's, printed under them.
 *                  Shown on the screen for a console photo.
 *                  0.3.0 (cheviman/saturn-chevoz#288): page 1 is 0.2.0's, with "ack"'s control expecting the console's
 *                  answer (held: no entry, the bit left at 1). Page 2 asks whether the hold ends at an IMS write that
 *                  changes nothing, whether it holds other sources, what the bit of a rise passed under SR 15 reads,
 *                  and what masking a waiting request does. Its rows and page 1's go over the SCI. Pages turn every 8 s.
 *    Version:      0.3.0
 *    Created:      14-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>

#define VERSION			"scu_mask_chg 0.3.0 (#822)"

// ---------- The screen (intback_display's escapes, #426) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define FIELD_ROW		2
#define CONTROL_ROW		3
#define CHG_HEADER_ROW		4
#define CHG_FIRST_ROW		(CHG_HEADER_ROW + 1)
#define ENTRY_HEADER_ROW	(CHG_FIRST_ROW + CHG_CASE_COUNT)
#define ENTRY_FIRST_ROW		(ENTRY_HEADER_ROW + 1)
#define EXPECT_ROW		(ENTRY_FIRST_ROW + CHG_CASE_COUNT)
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual, third version) ----------
// IST bits and IMS bits of the two sources used (Figure 3.21, p.57; Figure 3.22, p.58): timer 0 bit 3, its vector 43H
// at level C (Table 2.1, p.27).
#define IST_TIMER_0		SCU_IC_IST_TIMER_0
#define IMS_TIMER_0		SCU_IC_MASK_TIMER_0
#define IMS_DSP_END		SCU_IC_MASK_DSP_END	// the DSP end's IMS bit, bit 5 (Figure 3.21, p.57); the DSP is stopped, so it never fires
#define VECTOR_TIMER_0		((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_TIMER_0)
// Table 3.8 (p.59): an IST bit written 0 "resets interrupt", written 1 "maintains current interrupt status".
#define IST_KEEP_ALL		0xFFFFFFFFUL
// IMS: 1 masks (p.57); every source masked, and all but timer 0
#define IMS_ALL			SCU_IC_MASK_ALL
#define IMS_TIMER_0_ONLY	(SCU_IC_MASK_ALL & ~IMS_TIMER_0)
// Timer 0 interrupts on the line its count of H-Blank-INs, cleared at V-Blank-OUT, equals T0C (p.55, T1MD's enable
// bit 0, Figure 1.16 p.11): a line in the display, once a field.
#define T0C_LINE		100

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are over 4 fields, so no wrap inside a wait.
#define TIMEOUT_TICKS		60000
//? 263 lines a non-interlaced NTSC field is the NTSC standard's, not a quote from ST-058-R2 (as #426's disc); it only
//? sizes a line for the wait, measured from the field.
#define LINES_PER_FIELD		263
// After the mask opens, how long the handler is given: ~20 lines, far from the next field's T0C line.
#define UNMASK_WAIT_LINES	20
// A handler entered this many times in one run is a request the SCU holds while the bit is 1: it masks IMS itself so
// that the program goes on, and the run is flagged.
#define STORM_LIMIT		64
#define REPEATS			4
// Fields a page stays on the screen
#define PAGE_FIELDS		480

// SR's interrupt mask at 15 holds off every SCU interrupt (the SH7604 hardware manual, the status register's I3-I0,
// 2.1.2, p.16), so nothing can take timer 0 during the call.
#define SR_MASKED		15
// The CPU's mask once the call is over: open (the SCU's IMS chooses)
#define MASK_OPEN		0

// A run's flags, shown as letters
#define FLAG_EDGE		0x01	// 'E': a V-BLANK edge never came
#define FLAG_RISE		0x02	// 'R': the masked bit never rose
#define FLAG_IRQ		0x04	// 'I': an unmasking case had no entry
#define FLAG_SR			0x08	// 'S': the call changed SR's mask
#define FLAG_STORM		0x10	// 'M': STORM_LIMIT entries, the handler masked IMS
#define FLAG_LETTERS		"ERISM"

// ---------- The cases ----------
// Timer 0's IST bit is reset with a 0 in V-BLANK and left to rise; then the case changes IMS, and the run watches
// whether the bit is still 1 when SR's mask opens. SR's mask is at 15 from before the 0 write until then, so nothing
// takes timer 0 in between, masked in IMS or not (all but "ack").
#define CHG_DIRECT		0	// "dir":    IMS written directly, timer 0 unmasked: the control
#define CHG_BIOS		1	// "bios":   scu_ic_mask_chg(~IMS_TIMER_0, SCU_IC_MASK_NONE): timer 0 unmasked by the BIOS
#define CHG_BIOS_MASK		2	// "bmask":  scu_ic_mask_chg(SCU_IC_MASK_ALL, IMS_TIMER_0): timer 0 stays masked
#define CHG_BIOS_OTHER		3	// "bother": scu_ic_mask_chg(~IMS_DSP_END, SCU_IC_MASK_NONE): another source unmasked
// "bkeep": timer 0 already unmasked in IMS and in the BIOS's copy while it rises (SR holds it), then the BIOS's call
// unmasks the DSP end: whether the call resets the bits of what it unmasks now or of everything unmasked after it
#define CHG_BIOS_KEEP		4
// 0.2.0 (#822): "dirnw" and "bkpnw" are "dir" and "bkeep" without the write of 1s to IST after the rise. On the
// console (0.1.0, #780) dir's bit read 0 right after the unmask and bkeep's stayed 1 after its interrupt; whether the
// 1s write (Table 3.8, p.59: 1 "maintains") is part of either is what these two tell.
// "ack": no change, timer 0 unmasked and SR's mask open from before the 0 write, no 1s write: scu_ist's "ack" (#284),
// whose handler read bit 3 at 0 on the console with one entry and the bit 0 after. It is the control of the handler's
// IST read, the column 0.2.0 adds.
#define CHG_NONE		5

typedef struct chg_case {
	const char *name;
	uint8_t how;
	bool unmasks;		// timer 0 is unmasked after the change: an entry is due at the open if its bit is 1
	bool open_before;	// timer 0 unmasked before the 0 write, in IMS and in the BIOS's copy
	bool keep_write;	// 1s written to IST once the bit rose, as 0.1.0 did in every case
} chg_case_t;

static const chg_case_t _chg_cases[] = {
	{ "dir",    CHG_DIRECT,      true,  false, true  },
	{ "bios",   CHG_BIOS,        true,  false, true  },
	{ "bmask",  CHG_BIOS_MASK,   false, false, true  },
	{ "bother", CHG_BIOS_OTHER,  false, false, true  },
	{ "bkeep",  CHG_BIOS_KEEP,   true,  true,  true  },
	{ "dirnw",  CHG_DIRECT,      true,  false, false },
	{ "bkpnw",  CHG_BIOS_KEEP,   true,  true,  false },
	{ "ack",    CHG_NONE,        true,  true,  false },
};

#define CHG_CASE_COUNT		(sizeof(_chg_cases) / sizeof(_chg_cases[0]))

typedef struct chg_run {
	uint32_t pre;		// IST after the 0 write: the control, 0
	uint32_t risen;		// IST once the masked bit rose
	uint32_t kept;		// IST after a write of 1s: the control, still 1 (read without the write in dirnw, bkpnw)
	uint32_t call;		// IST right after the change, SR still at 15
	uint32_t after;		// IST once the mask is open and the wait is over
	uint32_t entry;		// the handler's first IST read, on its first entry; 0 when it never ran
	uint16_t count_call;	// handler entries before the mask opened: 0 unless the call opened SR
	uint16_t count;		// handler entries in all
	uint8_t sr;		// SR's mask read right after the change: 15 unless the call changed it
	uint8_t flags;
} chg_run_t;

static chg_run_t _chg_runs[CHG_CASE_COUNT][REPEATS];

static volatile uint32_t _h_entry;
static volatile uint16_t _h_count;

static uint16_t _field_ticks;
static uint16_t _line_ticks;

static inline uint32_t
_ist(void)
{
	return MEMORY_READ(32, SCU(IST));
}

static inline void
_ist_write(uint32_t value)
{
	MEMORY_WRITE(32, SCU(IST), value);
}

// IMS written directly during a run: the BIOS's setter is code the measurement would include. The BIOS's copy is
// put back after the run with scu_ic_mask_set.
static inline void
_ims_write(uint32_t value)
{
	MEMORY_WRITE(32, SCU(IMS), value);
}

// Timer 0's handler, on the SH-2's own vector (no BIOS dispatcher in between). IST is its first read; it never writes
// IST, so what the run reads back is the SCU's own.
static void __interrupt_handler
_timer0_handler(void)
{
	const uint32_t ist = _ist();

	if (_h_count == 0) {
		_h_entry = ist;
	}

	_h_count++;

	if (_h_count >= STORM_LIMIT) {
		_ims_write(IMS_ALL);
		(void)_ist();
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

// V-BLANK-IN's edge: out first, then in
static bool
_vblank_in_wait(void)
{
	return _vblank_level_wait(false) && _vblank_level_wait(true);
}

// The field's ticks, V-BLANK-OUT to V-BLANK-OUT; 0 if an edge didn't come
static void
_field_measure(void)
{
	_field_ticks = 0;
	_line_ticks = 0;

	if (!_vblank_level_wait(true) || !_vblank_level_wait(false)) {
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

// Waits for the handler to have run, at most `ticks`: whether it did
static bool
_handler_wait(uint16_t ticks)
{
	cpu_frt_count_set(0);

	while (_h_count == 0) {
		if (cpu_frt_count_get() >= ticks) {
			return false;
		}
	}

	return true;
}

static void
_handler_arm(void)
{
	_h_entry = 0;
	_h_count = 0;
}

// The case's change of IMS, with SR's mask at 15: the direct write, or the BIOS's mask change call
static void
_chg_apply(uint8_t how)
{
	switch (how) {
	case CHG_DIRECT:
		_ims_write(IMS_TIMER_0_ONLY);
		break;
	case CHG_BIOS:
		scu_ic_mask_chg(~IMS_TIMER_0, SCU_IC_MASK_NONE);
		break;
	case CHG_BIOS_MASK:
		scu_ic_mask_chg(SCU_IC_MASK_ALL, IMS_TIMER_0);
		break;
	case CHG_BIOS_OTHER:
	case CHG_BIOS_KEEP:
		scu_ic_mask_chg(~IMS_DSP_END, SCU_IC_MASK_NONE);
		break;
	default:
		break;
	}
}

// Timer 0 held off by SR: reset in V-BLANK, watched until it rises, written 1s, changed, then SR's mask opened
static void
_chg_run(const chg_case_t *c, chg_run_t *run)
{
	run->flags = 0;
	run->risen = 0;
	run->kept = 0;
	run->call = 0;
	run->after = 0;
	run->entry = 0;

	// From here to the open nothing takes an interrupt: a bit that is 1 at the open is the SCU's, not an entry's left.
	// "ack" keeps SR's mask open throughout: the SH-2 takes timer 0 as it rises.
	const uint8_t sr_hold = (c->how == CHG_NONE) ? MASK_OPEN : SR_MASKED;

	cpu_intc_mask_set(sr_hold);

	// The BIOS's copy of IMS as the case starts from, so its mask change works from it; done before the 0 write, so
	// whatever it does to IST is reset by it
	const uint32_t ims_before = c->open_before ? IMS_TIMER_0_ONLY : IMS_ALL;

	scu_ic_mask_set(ims_before);
	_ims_write(ims_before);
	_handler_arm();

	if (!_vblank_in_wait()) {
		run->flags |= FLAG_EDGE;
	}

	_ist_write(~(uint32_t)IST_TIMER_0);
	run->pre = _ist();
	// "ack": counted from the 0 write, so an entry of the field before isn't its own
	if (c->how == CHG_NONE) {
		_handler_arm();
	}

	cpu_frt_count_set(0);
	for (;;) {
		const uint32_t ist = _ist();

		// "ack": its handler may take the bit before this read sees it
		if (((ist & IST_TIMER_0) != 0) || ((c->how == CHG_NONE) && (_h_count != 0))) {
			run->risen = ist;
			break;
		}
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			run->flags |= FLAG_RISE;
			break;
		}
	}

	if (c->keep_write) {
		_ist_write(IST_KEEP_ALL);
	}
	run->kept = _ist();

	_chg_apply(c->how);
	run->call = _ist();
	run->sr = cpu_intc_mask_get();
	run->count_call = _h_count;

	cpu_intc_mask_set(MASK_OPEN);
	(void)_handler_wait((uint16_t)(UNMASK_WAIT_LINES * _line_ticks));
	run->after = _ist();

	_ims_write(IMS_ALL);
	scu_ic_mask_set(IMS_ALL);
	run->count = _h_count;
	run->entry = _h_entry;

	if (run->sr != sr_hold) {
		run->flags |= FLAG_SR;
	}
	// 'I' on "ack" is the console's answer (16-12-2026), not a fault of the run: timer 0, taken in the V-BLANK wait,
	// is held until IMS is written, and nothing writes it before the rise; scu_ist's "ack" writes it there (#822)
	if (c->unmasks && run->count == 0) {
		run->flags |= FLAG_IRQ;
	}
	if (run->count >= STORM_LIMIT) {
		run->flags |= FLAG_STORM;
	}
}

static void
_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	cpu_intc_ihr_set(VECTOR_TIMER_0, _timer0_handler);
	scu_timer_t0_value_set(T0C_LINE);
	scu_timer_enable();

	// Interleaved: each repeat runs every case once. The masks are back between runs, for the status row.
	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CHG_CASE_COUNT; k++) {
			_status(_chg_cases[k].name, r, "chg");
			cpu_intc_mask_set(MASK_OPEN);
			_chg_run(&_chg_cases[k], &_chg_runs[k][r]);
			scu_ic_mask_set(scu_mask);
			cpu_intc_mask_set(cpu_mask);
		}
	}

	scu_timer_disable();
}

// ---------- The page ----------

static void
_flags_text(uint8_t flags, char *text)
{
	static const char letters[] = FLAG_LETTERS;
	uint32_t n = 0;

	for (uint32_t bit = 0; letters[bit] != '\0'; bit++) {
		if ((flags & (1U << bit)) != 0) {
			text[n++] = letters[bit];
		}
	}
	text[n] = '\0';
}

// How many runs read the bit as 1
static uint32_t
_ones(const uint32_t *values, uint32_t stride, uint32_t bit)
{
	uint32_t n = 0;

	for (uint32_t r = 0; r < REPEATS; r++) {
		if ((values[r * stride] & bit) != 0) {
			n++;
		}
	}

	return n;
}

static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(ROW_AT "field %lu ticks, line %lu (x32 cyc)", (unsigned long)FIELD_ROW, (unsigned long)_field_ticks,
	    (unsigned long)_line_ticks);

	// The control, Table 3.8: every 0 write read back 0, every 1s write kept the 1; and on "dir", scu_ist's console
	// answer of 04-12-2026: no entry before the mask opened, one after, and the bit 0 once it is read
	uint32_t ctl_bad = 0;
	uint32_t ctl_n = 0;

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < CHG_CASE_COUNT; k++) {
			const chg_run_t * const run = &_chg_runs[k][r];

			ctl_bad += ((run->pre & IST_TIMER_0) != 0) ? 1 : 0;
			ctl_n++;

			if (_chg_cases[k].keep_write && ((run->flags & FLAG_RISE) == 0)) {
				ctl_bad += ((run->kept & IST_TIMER_0) == 0) ? 1 : 0;
				ctl_n++;
			}

			if ((_chg_cases[k].how == CHG_DIRECT) && _chg_cases[k].keep_write) {
				ctl_bad += (run->count_call != 0) ? 1 : 0;
				ctl_bad += (run->count != 1) ? 1 : 0;
				ctl_bad += ((run->after & IST_TIMER_0) != 0) ? 1 : 0;
				ctl_n += 3;
			}

			// "ack", the console's answer (16-12-2026, #822): timer 0 was taken before the rise and is held: no
			// entry, the bit left at 1
			if (_chg_cases[k].how == CHG_NONE) {
				ctl_bad += (run->count != 0) ? 1 : 0;
				ctl_bad += ((run->after & IST_TIMER_0) == 0) ? 1 : 0;
				ctl_n += 2;
			}
		}
	}

	(void)printf("mask_chg page1 control %lu of %lu off\n", (unsigned long)ctl_bad, (unsigned long)ctl_n);
	dbgio_printf(ROW_AT "control %s: %lu of %lu off", (unsigned long)CONTROL_ROW, (ctl_bad == 0) ? "OK" : "FAIL",
	    (unsigned long)ctl_bad, (unsigned long)ctl_n);

	// One row per case: the call's bit, the entries before the mask opened, the lowest SR's mask, the entries
	dbgio_printf(ROW_AT "case   cal ec sr ent aft ist@call fl", (unsigned long)CHG_HEADER_ROW);

	for (uint32_t k = 0; k < CHG_CASE_COUNT; k++) {
		const chg_run_t *runs = _chg_runs[k];
		uint32_t entries_call = 0;
		uint16_t least = 0xFFFF;
		uint16_t most = 0;
		uint8_t sr = 0xFF;
		uint8_t flags = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			entries_call += runs[r].count_call;
			least = (runs[r].count < least) ? runs[r].count : least;
			most = (runs[r].count > most) ? runs[r].count : most;
			sr = (runs[r].sr < sr) ? runs[r].sr : sr;
			flags |= runs[r].flags;
		}

		char text[8];

		_flags_text(flags, text);

		const uint32_t stride = sizeof(chg_run_t) / sizeof(uint32_t);

		(void)printf("mask_chg chg %s %lu %lu %u %u %u %lu %s\n", _chg_cases[k].name,
		    (unsigned long)_ones(&runs[0].call, stride, IST_TIMER_0), (unsigned long)entries_call, (unsigned int)sr,
		    (unsigned int)least, (unsigned int)most, (unsigned long)_ones(&runs[0].after, stride, IST_TIMER_0), text);
		dbgio_printf(ROW_AT "%-6s %lu/%lu %2lu %2u %u-%u %lu/%lu %08lx %s", (unsigned long)(CHG_FIRST_ROW + k),
		    _chg_cases[k].name,
		    (unsigned long)_ones(&runs[0].call, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)entries_call, (unsigned int)sr, (unsigned int)least, (unsigned int)most,
		    (unsigned long)_ones(&runs[0].after, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)runs[0].call, text);
	}

	// 0.2.0 (#822): the handler's first IST read, on each run's first entry. hen: how many of the runs that entered
	// read bit 3 set there, of how many entered; ist@entry: the first run that entered, all of IST; "-" when none did
	dbgio_printf(ROW_AT "case   hen ist@entry", (unsigned long)ENTRY_HEADER_ROW);

	for (uint32_t k = 0; k < CHG_CASE_COUNT; k++) {
		const chg_run_t *runs = _chg_runs[k];
		uint32_t entered = 0;
		uint32_t set = 0;
		uint32_t first = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			if (runs[r].count == 0) {
				continue;
			}
			if (entered == 0) {
				first = runs[r].entry;
			}
			entered++;
			set += ((runs[r].entry & IST_TIMER_0) != 0) ? 1 : 0;
		}

		if (entered == 0) {
			dbgio_printf(ROW_AT "%-6s -", (unsigned long)(ENTRY_FIRST_ROW + k), _chg_cases[k].name);
		} else {
			dbgio_printf(ROW_AT "%-6s %lu/%lu %08lx", (unsigned long)(ENTRY_FIRST_ROW + k), _chg_cases[k].name,
			    (unsigned long)set, (unsigned long)entered, (unsigned long)first);
		}
	}

	// The columns, in 40 characters: cal and aft how many runs read bit 3 set, ec the entries before the mask opened,
	// sr the lowest SR mask after the call, ent the entries least-most; the flags E edge, R rise, I no interrupt, S SR
	// changed, M storm (no room on the page for their legend)
	// The console's rows of 0.1.0's five cases (#780, SAROO, 15-12-2026, the console's own BIOS), to read the photo's
	// first five against, column by column (ist@call left out: its other bits depend on when the case ran)
	static const char * const console_rows[] = {
		"dir    0/4  0 15 1-1 0/4",
		"bios   0/4  0 15 1-1 0/4",
		"bmask  4/4  0 15 0-0 4/4",
		"bother 4/4  0 15 0-0 4/4",
		"bkeep  4/4  0 15 1-1 4/4",
	};

	dbgio_printf(ROW_AT "console 0.1.0, #780, 15-12-2026:", (unsigned long)EXPECT_ROW);

	for (uint32_t k = 0; k < (sizeof(console_rows) / sizeof(console_rows[0])); k++) {
		dbgio_printf(ROW_AT "%s", (unsigned long)(EXPECT_ROW + 1 + k), console_rows[k]);
	}
	dbgio_printf(ROW_AT CLEAR_LINE "complete!", (unsigned long)STATUS_ROW);
}

// ---------- 0.3.0: the hold after a source is taken (cheviman/saturn-chevoz#288) ----------
// Timer 1 (Table 2.1, p.27: vector 44H at level B), IST bit 4 (Figure 3.22, p.58). T1S counts down from the H-Blank-IN
// and T1MD's bit 8 lets it fire only on timer 0's line (p.55; Figure 1.16, p.11).
#define IST_TIMER_1		SCU_IC_IST_TIMER_1
#define IMS_TIMER_1		SCU_IC_MASK_TIMER_1
#define VECTOR_TIMER_1		((cpu_intc_interrupt_t)SCU_IC_INTERRUPT_TIMER_1)
// Late enough on the line that timer 0's request has been taken: 256 of its counts.
//? What a count lasts doesn't matter here beyond being after timer 0's rise, which "b1" needs.
#define T1S_COUNT		0x100
#define T1MD_ON_T0_LINE		0x00000101UL

#define HOLD_A0			0	// taken, then 0 and a rise, no IMS write: the console's "ack", the control
#define HOLD_A1			1	// the same with IMS written unchanged before the 0
#define HOLD_A2			2	// the same with IMS written changed (DSP end unmasked too): scu_ist's answer
#define HOLD_B0			3	// timer 1 alone on its line: the control, timer 1 is taken
#define HOLD_B1			4	// timer 0 and timer 1 unmasked: does timer 1 pass after timer 0 was taken?
#define HOLD_C0			5	// masked, SR 15: the bit polled over a field: the control, it reads 1
#define HOLD_C1			6	// unmasked, SR 15: does the bit of a passed rise read 1?
#define HOLD_D0			7	// waiting under SR 15, no IMS write: the control, taken once
#define HOLD_D1			8	// waiting, masked, unmasked, then SR open
#define HOLD_D2			9	// waiting, masked, then SR open: withdrawn?
#define HOLD_CASES		10

static const char * const _hold_names[HOLD_CASES] = {"a0", "a1", "a2", "b0", "b1", "c0", "c1", "d0", "d1", "d2"};

typedef struct hold_run {
	uint8_t t0;		// timer 0's handler entries
	uint8_t t1;		// timer 1's
	uint8_t read[3];	// the source's IST bit (timer 1's in b0, b1) at each read the case makes
	uint8_t edge;		// a V-blank edge never came
	uint16_t line;		// VCNT at timer 1's first entry (b0, b1)
} hold_run_t;

static hold_run_t _hold_runs[HOLD_CASES][REPEATS];
static volatile uint16_t _h1_count;
static volatile uint8_t _h1_after;	// timer 0 had been taken when timer 1 first was
static volatile uint16_t _h1_line;	// VCNT at timer 1's first entry

static void __interrupt_handler
_timer1_handler(void)
{
	if (_h1_count == 0) {
		_h1_after = (_h_count != 0) ? 1 : 0;
		vdp2_tvmd_extern_latch();
		_h1_line = vdp2_tvmd_vcount_get();
	}
	_h1_count++;

	if (_h1_count >= STORM_LIMIT) {
		_ims_write(IMS_ALL);
		(void)_ist();
	}
}

static inline uint8_t
_bit(uint32_t bit)
{
	return ((_ist() & bit) != 0) ? 1 : 0;
}

static void
_hold_run(uint32_t how, hold_run_t *run)
{
	uint32_t ims = IMS_TIMER_0_ONLY;

	run->edge = 0;
	run->line = 0;
	run->read[0] = 0;
	run->read[1] = 0;
	run->read[2] = 0;
	if (how == HOLD_B0) {
		ims = IMS_ALL & ~IMS_TIMER_1;
	} else if (how == HOLD_B1) {
		ims = IMS_ALL & ~(IMS_TIMER_0 | IMS_TIMER_1);
	} else if (how == HOLD_C0) {
		ims = IMS_ALL;
	}

	cpu_intc_mask_set(SR_MASKED);
	if (!_vblank_in_wait()) {
		run->edge = 1;
	}
	// The bits reset while both are masked: an unmasking write would pass a bit left from before (#280). IMS goes
	// from ALL to the case's, so every case starts after a write that changes it.
	_ims_write(IMS_ALL);
	_ist_write(~(uint32_t)(IST_TIMER_0 | IST_TIMER_1));
	_ims_write(ims);
	_h_count = 0;
	_h1_count = 0;
	_h1_after = 0;
	_h1_line = 0;

	switch (how) {
	case HOLD_A0:
	case HOLD_A1:
	case HOLD_A2:
		cpu_intc_mask_set(MASK_OPEN);
		// The first take, on this field's line T0C_LINE
		if (!_vblank_in_wait()) {
			run->edge = 1;
		}
		run->read[0] = (uint8_t)_h_count;
		if (how == HOLD_A1) {
			_ims_write(ims);
		} else if (how == HOLD_A2) {
			_ims_write(ims & ~IMS_DSP_END);
		}
		_ist_write(~(uint32_t)IST_TIMER_0);
		if (!_vblank_in_wait()) {
			run->edge = 1;
		}
		run->read[1] = _bit(IST_TIMER_0);
		break;
	case HOLD_B0:
	case HOLD_B1:
		cpu_intc_mask_set(MASK_OPEN);
		if (!_vblank_in_wait()) {
			run->edge = 1;
		}
		run->read[0] = _bit(IST_TIMER_1);
		run->read[1] = _h1_after;
		run->line = _h1_line;
		break;
	case HOLD_C0:
	case HOLD_C1: {
		// Polled from V-blank out to the next V-blank in: line T0C_LINE is in between.
		uint8_t seen = 0;

		if (!_vblank_level_wait(false)) {
			run->edge = 1;
		}
		cpu_frt_count_set(0);
		while (!vdp2_tvmd_vblank_in()) {
			seen |= _bit(IST_TIMER_0);
			if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
				run->edge = 1;
				break;
			}
		}
		run->read[0] = seen;
		run->read[1] = _bit(IST_TIMER_0);
		cpu_intc_mask_set(MASK_OPEN);
		(void)_handler_wait((uint16_t)(UNMASK_WAIT_LINES * _line_ticks));
		run->read[2] = _bit(IST_TIMER_0);
		break;
	}
	default:
		// d0-d2: the rise comes under SR 15 and waits
		if (!_vblank_in_wait()) {
			run->edge = 1;
		}
		run->read[0] = _bit(IST_TIMER_0);
		if (how != HOLD_D0) {
			_ims_write(IMS_ALL);
		}
		run->read[1] = _bit(IST_TIMER_0);
		if (how == HOLD_D1) {
			_ims_write(ims);
		}
		run->read[2] = _bit(IST_TIMER_0);
		cpu_intc_mask_set(MASK_OPEN);
		cpu_frt_count_set(0);
		while (cpu_frt_count_get() < (uint16_t)(UNMASK_WAIT_LINES * _line_ticks)) {
		}
		break;
	}

	_ims_write(IMS_ALL);
	run->t0 = (uint8_t)_h_count;
	run->t1 = (uint8_t)_h1_count;
}

static void
_hold_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	cpu_intc_ihr_set(VECTOR_TIMER_0, _timer0_handler);
	cpu_intc_ihr_set(VECTOR_TIMER_1, _timer1_handler);
	scu_timer_t0_value_set(T0C_LINE);
	MEMORY_WRITE(32, SCU(T1S), T1S_COUNT);
	MEMORY_WRITE(32, SCU(T1MD), T1MD_ON_T0_LINE);

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < HOLD_CASES; k++) {
			_status(_hold_names[k], r, "hold");
			cpu_intc_mask_set(MASK_OPEN);
			_hold_run(k, &_hold_runs[k][r]);
			scu_ic_mask_set(scu_mask);
			cpu_intc_mask_set(cpu_mask);
		}
	}

	MEMORY_WRITE(32, SCU(T1MD), 0);
}

// A case's four runs as digits, one a run.
static void
_digits(const uint8_t *first, char *text)
{
	for (uint32_t r = 0; r < REPEATS; r++) {
		const uint8_t v = first[r * sizeof(hold_run_t)];

		text[r] = (char)((v > 9) ? '+' : ('0' + v));
	}
	text[REPEATS] = '\0';
}

// The controls' answers, all four runs: a0 one take (the console's "ack"), a2 two (scu_ist's sequence), b0 timer 1
// taken once, c0 the bit seen, d0 one take.
static uint32_t
_hold_bad(void)
{
	uint32_t bad = 0;

	for (uint32_t r = 0; r < REPEATS; r++) {
		bad += (_hold_runs[HOLD_A0][r].t0 != 1) ? 1 : 0;
		bad += (_hold_runs[HOLD_A2][r].t0 != 2) ? 1 : 0;
		bad += (_hold_runs[HOLD_B0][r].t1 != 1) ? 1 : 0;
		bad += (_hold_runs[HOLD_C0][r].read[0] != 1) ? 1 : 0;
		bad += (_hold_runs[HOLD_D0][r].t0 != 1) ? 1 : 0;
	}
	return bad;
}

static void
_hold_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) "scu_mask_chg 0.3.0 (#288) 2/2");
	dbgio_printf(AT(2, 1) "4 runs, one digit each");
	dbgio_printf(AT(3, 1) "case t0   t1   r1   r2   r3   edge");

	for (uint32_t k = 0; k < HOLD_CASES; k++) {
		const hold_run_t * const run = _hold_runs[k];
		char t0[5];
		char t1[5];
		char r1[5];
		char r2[5];
		char r3[5];
		char edge[5];

		_digits(&run[0].t0, t0);
		_digits(&run[0].t1, t1);
		_digits(&run[0].read[0], r1);
		_digits(&run[0].read[1], r2);
		_digits(&run[0].read[2], r3);
		_digits(&run[0].edge, edge);
		dbgio_printf(ROW_AT "%-4s %s %s %s %s %s %s", (unsigned long)(4 + k), _hold_names[k], t0, t1, r1, r2, r3,
		    edge);
	}

	dbgio_printf(AT(15, 1) "a: taken, [a1 IMS same, a2 IMS new],");
	dbgio_printf(AT(16, 1) "   IST 0, a second rise. r1 takes, r2 bit");
	dbgio_printf(AT(17, 1) "b0 T1 alone, b1 both. r1 bit, r2 after t0");
	dbgio_printf(AT(22, 1) "   T1 first taken at VCNT %u and %u", _hold_runs[HOLD_B0][0].line,
	    _hold_runs[HOLD_B1][0].line);
	dbgio_printf(AT(18, 1) "c: SR 15. c0 masked, c1 unmasked.");
	dbgio_printf(AT(19, 1) "   r1 bit seen, r2 after, r3 opened");
	dbgio_printf(AT(20, 1) "d: waits at SR 15; bit, [mask], bit,");
	dbgio_printf(AT(21, 1) "   [d1 unmask], bit; then SR open");
	dbgio_printf(AT(23, 1) "controls a0=1 a2=2 b0=0/1 c0 r1=1 d0=1");

	const uint32_t bad = _hold_bad();

	dbgio_printf(AT(24, 1) "control %s (%lu off)", (bad == 0) ? "OK" : "FAIL", (unsigned long)bad);
}

static void
_hold_report(void)
{
	for (uint32_t k = 0; k < HOLD_CASES; k++) {
		(void)printf("mask_chg %s", _hold_names[k]);
		for (uint32_t r = 0; r < REPEATS; r++) {
			const hold_run_t * const run = &_hold_runs[k][r];

			(void)printf(" %u,%u,%u,%u,%u,%u", run->t0, run->t1, run->read[0], run->read[1], run->read[2], run->edge);
		}
		(void)printf(" line %u\n", _hold_runs[k][0].line);
	}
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

	_measure();
	_hold_measure();

	_page();
	_screen_show();
	_hold_report();
	(void)printf("mask_chg done hold control %lu off\n", (unsigned long)_hold_bad());

	for (;;) {
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_hold_page();
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page();
		_screen_show();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}