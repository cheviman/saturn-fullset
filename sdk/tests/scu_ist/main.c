/**
 *    Name:         main.c
 *    Description:  The SCU interrupt status disc (#284): what IST reads once the SH-2 takes an SCU interrupt, with
 *                  the handler writing IST and without, after a masked source fires and then is unmasked, and
 *                  whether a bit that should rise is lost while IST is written (the SCU bulletin's item 07). The
 *                  control is Table 3.8's: a 0 written resets the bit, a 1 keeps it. Shown on the screen for a
 *                  console photo.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"scu_ist 0.1.0 (#284)"

// ---------- The screen (intback_display's escapes, #426) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define FIELD_ROW		2
#define CONTROL_ROW		3
#define IRQ_HEADER_ROW		5
#define IRQ_FIRST_ROW		(IRQ_HEADER_ROW + 1)
#define MASK_HEADER_ROW		(IRQ_FIRST_ROW + IRQ_CASE_COUNT + 1)
#define MASK_ROW		(MASK_HEADER_ROW + 1)
#define RACE_HEADER_ROW		(MASK_ROW + 2)
#define RACE_FIRST_ROW		(RACE_HEADER_ROW + 1)
#define LEGEND_ROW		(RACE_FIRST_ROW + RACE_CASE_COUNT + 1)
#define STATUS_ROW		28

// ---------- The SCU (SCU User's Manual, third version) ----------
// IST bits and IMS bits of the two sources used (Figure 3.21, p.57; Figure 3.22, p.58): H-Blank-IN is bit 2, timer 0
// bit 3; their vectors 42H and 43H at levels D and C (Table 2.1, p.27).
#define IST_HBLANK_IN		SCU_IC_IST_HBLANK_IN
#define IST_TIMER_0		SCU_IC_IST_TIMER_0
#define IMS_TIMER_0		SCU_IC_MASK_TIMER_0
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
#define TIMED_OUT		0xFFFF
//? 263 lines a non-interlaced NTSC field is the NTSC standard's, not a quote from ST-058-R2 (as #426's disc); it only
//? sizes a line for the race buckets, measured from the field.
#define LINES_PER_FIELD		263
// After the unmask in the masked case, how long the handler is given: ~20 lines, far from the next field's T0C line.
#define UNMASK_WAIT_LINES	20
// A handler entered this many times in one run is a request the SCU holds while the bit is 1: it masks IMS itself so
// that the program goes on, and the run is flagged.
#define STORM_LIMIT		64
#define REPEATS			4
// H-Blank-IN trials a race run makes, in the display only
#define RACE_TRIALS		256
// The CPU's interrupt mask during a run: open (the SCU's IMS chooses)
#define MASK_NONE		0

// A run's flags, shown as letters
#define FLAG_EDGE		0x01	// 'E': a V-BLANK edge never came
#define FLAG_IRQ		0x02	// 'I': the handler never ran
#define FLAG_RISE		0x04	// 'R': the masked bit never rose
#define FLAG_STORM		0x08	// 'M': STORM_LIMIT entries, the handler masked IMS
#define FLAG_LETTERS		"EIRM"

// ---------- The cases ----------
// Unmasked timer 0, the handler writing IST (its own bit 0) or not
typedef struct irq_case {
	const char *name;
	bool handler_writes;
} irq_case_t;

static const irq_case_t _irq_cases[] = {
	{ "ack",  false },
	{ "ackw", true },
};

#define IRQ_CASE_COUNT		(sizeof(_irq_cases) / sizeof(_irq_cases[0]))

// Masked H-Blank-IN cleared, then watched until it rises: with only reads, the control, or with IST written 1s (Table
// 3.8: nothing changes) between the reads, the bulletin's item 07.
typedef struct race_case {
	const char *name;
	bool writes;
} race_case_t;

static const race_case_t _race_cases[] = {
	{ "read",  false },
	{ "write", true },
};

#define RACE_CASE_COUNT		(sizeof(_race_cases) / sizeof(_race_cases[0]))

typedef struct irq_run {
	uint32_t pre;		// IST after the program's 0 write, before the interrupt
	uint32_t entry;		// IST at the handler's first read
	uint32_t written;	// IST in the handler after its 0 write (ackw)
	uint32_t after;		// IST in the program after the handler returned
	uint16_t count;
	uint8_t flags;
} irq_run_t;

typedef struct mask_run {
	uint32_t pre;		// IST after the 0 write: the control, 0
	uint32_t risen;		// IST once the masked bit rose
	uint32_t kept;		// IST after a write of 1s: the control, still 1
	uint32_t entry;		// IST at the handler's first read, after the unmask
	uint32_t after;		// IST once the unmask's wait is over
	uint16_t count;
	uint8_t flags;
} mask_run_t;

typedef struct race_run {
	uint16_t trials;
	uint16_t one_line;	// rose within 1.5 lines
	uint16_t two_lines;	// within 2.5: one rise lost
	uint16_t more;		// later
	uint16_t timeouts;
	uint16_t most;		// the most ticks
} race_run_t;

static irq_run_t _irq_runs[IRQ_CASE_COUNT][REPEATS];
static mask_run_t _mask_runs[REPEATS];
static race_run_t _race_runs[RACE_CASE_COUNT][REPEATS];

static volatile uint32_t _h_entry;
static volatile uint32_t _h_written;
static volatile uint16_t _h_count;
static volatile bool _h_writes;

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

// Timer 0's handler, on the SH-2's own vector (no BIOS dispatcher in between). IST is its first read.
static void __interrupt_handler
_timer0_handler(void)
{
	const uint32_t ist = _ist();

	if (_h_count == 0) {
		_h_entry = ist;
		if (_h_writes) {
			_ist_write(~(uint32_t)IST_TIMER_0);
			// The read also makes the write land before the RTE
			_h_written = _ist();
		}
	} else if (_h_writes) {
		_ist_write(~(uint32_t)IST_TIMER_0);
		(void)_ist();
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
_handler_arm(bool writes)
{
	_h_entry = 0;
	_h_written = 0;
	_h_count = 0;
	_h_writes = writes;
}

// Unmasked timer 0: in V-BLANK the bit is reset with a 0, then timer 0 alone is unmasked and fires at T0C_LINE.
static void
_irq_run(const irq_case_t *c, irq_run_t *run)
{
	run->flags = 0;
	run->after = 0;

	_ims_write(IMS_ALL);

	if (!_vblank_in_wait()) {
		run->flags |= FLAG_EDGE;
	}

	_handler_arm(c->handler_writes);
	_ist_write(~(uint32_t)IST_TIMER_0);
	run->pre = _ist();
	_ims_write(IMS_TIMER_0_ONLY);

	if (_handler_wait(TIMEOUT_TICKS)) {
		run->after = _ist();
	} else {
		run->flags |= FLAG_IRQ;
	}

	_ims_write(IMS_ALL);

	run->entry = _h_entry;
	run->written = _h_written;
	run->count = _h_count;

	if (run->count >= STORM_LIMIT) {
		run->flags |= FLAG_STORM;
	}
}

// Masked timer 0: reset in V-BLANK, watched until it rises, written 1s, then unmasked
static void
_mask_run(mask_run_t *run)
{
	run->flags = 0;
	run->risen = 0;
	run->kept = 0;
	run->after = 0;

	_ims_write(IMS_ALL);
	_handler_arm(false);

	if (!_vblank_in_wait()) {
		run->flags |= FLAG_EDGE;
	}

	_ist_write(~(uint32_t)IST_TIMER_0);
	run->pre = _ist();

	cpu_frt_count_set(0);
	for (;;) {
		const uint32_t ist = _ist();

		if ((ist & IST_TIMER_0) != 0) {
			run->risen = ist;
			break;
		}
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			run->flags |= FLAG_RISE;
			break;
		}
	}

	_ist_write(IST_KEEP_ALL);
	run->kept = _ist();

	_ims_write(IMS_TIMER_0_ONLY);

	const uint16_t wait = (uint16_t)(UNMASK_WAIT_LINES * _line_ticks);

	if (!_handler_wait(wait)) {
		run->flags |= FLAG_IRQ;
	}
	run->after = _ist();

	_ims_write(IMS_ALL);

	run->entry = _h_entry;
	run->count = _h_count;

	if (run->count >= STORM_LIMIT) {
		run->flags |= FLAG_STORM;
	}
}

// Masked H-Blank-IN: each trial resets it with a 0 in the display and counts the ticks until it reads 1 again.
static void
_race_run(const race_case_t *c, race_run_t *run)
{
	const uint16_t one_and_half = (uint16_t)((3 * _line_ticks) / 2);
	const uint16_t two_and_half = (uint16_t)((5 * _line_ticks) / 2);

	run->trials = 0;
	run->one_line = 0;
	run->two_lines = 0;
	run->more = 0;
	run->timeouts = 0;
	run->most = 0;

	_ims_write(IMS_ALL);

	while (run->trials < RACE_TRIALS) {
		// H-Blank-IN in V-BLANK is not what is asked: trials start in the display only
		if (vdp2_tvmd_vblank_in()) {
			if (!_vblank_level_wait(false)) {
				run->timeouts++;
				break;
			}
			continue;
		}

		uint16_t ticks = TIMED_OUT;

		_ist_write(~(uint32_t)IST_HBLANK_IN);
		cpu_frt_count_set(0);

		if (c->writes) {
			for (;;) {
				_ist_write(IST_KEEP_ALL);
				if ((_ist() & IST_HBLANK_IN) != 0) {
					ticks = cpu_frt_count_get();
					break;
				}
				if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
					break;
				}
			}
		} else {
			for (;;) {
				if ((_ist() & IST_HBLANK_IN) != 0) {
					ticks = cpu_frt_count_get();
					break;
				}
				if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
					break;
				}
			}
		}

		run->trials++;

		if (ticks == TIMED_OUT) {
			run->timeouts++;
			continue;
		}

		run->most = (ticks > run->most) ? ticks : run->most;

		if (ticks <= one_and_half) {
			run->one_line++;
		} else if (ticks <= two_and_half) {
			run->two_lines++;
		} else {
			run->more++;
		}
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
		for (uint32_t k = 0; k < IRQ_CASE_COUNT; k++) {
			_status(_irq_cases[k].name, r, "irq");
			cpu_intc_mask_set(MASK_NONE);
			_irq_run(&_irq_cases[k], &_irq_runs[k][r]);
			scu_ic_mask_set(scu_mask);
			cpu_intc_mask_set(cpu_mask);
		}

		_status("mask", r, "rise+unmask");
		cpu_intc_mask_set(MASK_NONE);
		_mask_run(&_mask_runs[r]);
		scu_ic_mask_set(scu_mask);
		cpu_intc_mask_set(cpu_mask);

		for (uint32_t k = 0; k < RACE_CASE_COUNT; k++) {
			_status(_race_cases[k].name, r, "race");
			cpu_intc_mask_set(MASK_NONE);
			_race_run(&_race_cases[k], &_race_runs[k][r]);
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

	// The control, Table 3.8: every 0 write read back 0, every 1s write kept the 1
	uint32_t ctl_bad = 0;
	uint32_t ctl_n = 0;

	for (uint32_t r = 0; r < REPEATS; r++) {
		for (uint32_t k = 0; k < IRQ_CASE_COUNT; k++) {
			ctl_bad += ((_irq_runs[k][r].pre & IST_TIMER_0) != 0) ? 1 : 0;
			ctl_n++;
		}
		ctl_bad += ((_mask_runs[r].pre & IST_TIMER_0) != 0) ? 1 : 0;
		ctl_n++;
		if ((_mask_runs[r].flags & FLAG_RISE) == 0) {
			ctl_bad += ((_mask_runs[r].kept & IST_TIMER_0) == 0) ? 1 : 0;
			ctl_n++;
		}
	}

	dbgio_printf(ROW_AT "control %s: %lu of %lu off", (unsigned long)CONTROL_ROW, (ctl_bad == 0) ? "OK" : "FAIL",
	    (unsigned long)ctl_bad, (unsigned long)ctl_n);

	// Unmasked timer 0: of REPEATS runs, how many read IST bit 3 as 1 at each point; handler entries least-most
	dbgio_printf(ROW_AT "irq  ent  wrt  aft    n   ist@ent  fl", (unsigned long)IRQ_HEADER_ROW);

	for (uint32_t k = 0; k < IRQ_CASE_COUNT; k++) {
		const irq_run_t *runs = _irq_runs[k];
		uint16_t least = 0xFFFF;
		uint16_t most = 0;
		uint8_t flags = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			least = (runs[r].count < least) ? runs[r].count : least;
			most = (runs[r].count > most) ? runs[r].count : most;
			flags |= runs[r].flags;
		}

		char text[8];

		_flags_text(flags, text);

		const uint32_t stride = sizeof(irq_run_t) / sizeof(uint32_t);

		dbgio_printf(ROW_AT "%-4s %lu/%lu  %lu/%lu  %lu/%lu %2u-%-2u %08lx %s", (unsigned long)(IRQ_FIRST_ROW + k),
		    _irq_cases[k].name,
		    (unsigned long)_ones(&runs[0].entry, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)(_irq_cases[k].handler_writes ? _ones(&runs[0].written, stride, IST_TIMER_0) : 0),
		    (unsigned long)REPEATS,
		    (unsigned long)_ones(&runs[0].after, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned int)least, (unsigned int)most, (unsigned long)runs[0].entry, text);
	}

	// Masked timer 0, then unmasked
	{
		uint16_t least = 0xFFFF;
		uint16_t most = 0;
		uint8_t flags = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			least = (_mask_runs[r].count < least) ? _mask_runs[r].count : least;
			most = (_mask_runs[r].count > most) ? _mask_runs[r].count : most;
			flags |= _mask_runs[r].flags;
		}

		char text[8];

		_flags_text(flags, text);

		const uint32_t stride = sizeof(mask_run_t) / sizeof(uint32_t);

		dbgio_printf(ROW_AT "mask  rose kept entry after  n    fl", (unsigned long)MASK_HEADER_ROW);
		dbgio_printf(ROW_AT "      %lu/%lu  %lu/%lu  %lu/%lu   %lu/%lu  %u-%u %s", (unsigned long)MASK_ROW,
		    (unsigned long)_ones(&_mask_runs[0].risen, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)_ones(&_mask_runs[0].kept, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)_ones(&_mask_runs[0].entry, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned long)_ones(&_mask_runs[0].after, stride, IST_TIMER_0), (unsigned long)REPEATS,
		    (unsigned int)least, (unsigned int)most, text);
	}

	// H-Blank-IN rises after a reset, summed over the runs: within 1.5 lines, 2.5, later, never; the most ticks
	dbgio_printf(ROW_AT "race  trials  1ln  2ln more  t/o  most", (unsigned long)RACE_HEADER_ROW);

	for (uint32_t k = 0; k < RACE_CASE_COUNT; k++) {
		uint32_t trials = 0;
		uint32_t one = 0;
		uint32_t two = 0;
		uint32_t more = 0;
		uint32_t timeouts = 0;
		uint16_t most = 0;

		for (uint32_t r = 0; r < REPEATS; r++) {
			const race_run_t * const run = &_race_runs[k][r];

			trials += run->trials;
			one += run->one_line;
			two += run->two_lines;
			more += run->more;
			timeouts += run->timeouts;
			most = (run->most > most) ? run->most : most;
		}

		dbgio_printf(ROW_AT "%-5s %6lu %4lu %4lu %4lu %4lu %5u", (unsigned long)(RACE_FIRST_ROW + k),
		    _race_cases[k].name, (unsigned long)trials, (unsigned long)one, (unsigned long)two, (unsigned long)more,
		    (unsigned long)timeouts, (unsigned int)most);
	}

	dbgio_printf(ROW_AT "fl: E edge I no irq R no rise M storm", (unsigned long)LEGEND_ROW);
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
