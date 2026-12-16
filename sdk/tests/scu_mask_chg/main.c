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
 *    Version:      0.2.0
 *    Created:      14-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"scu_mask_chg 0.2.0 (#822)"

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

			// "ack", scu_ist's console answer (#284): one entry, bit 3 at 0 at the handler's first read and after
			if (_chg_cases[k].how == CHG_NONE) {
				ctl_bad += (run->count != 1) ? 1 : 0;
				ctl_bad += ((run->entry & IST_TIMER_0) != 0) ? 1 : 0;
				ctl_bad += ((run->after & IST_TIMER_0) != 0) ? 1 : 0;
				ctl_n += 3;
			}
		}
	}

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

	_page();
	_screen_show();

	for (;;) {
		(void)_vblank_in_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}