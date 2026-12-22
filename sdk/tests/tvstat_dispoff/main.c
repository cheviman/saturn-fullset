/**
 *    Name:         main.c
 *    Description:  TVSTAT's VBLANK and the SMPC's status INTBACK with the display on and off (#416 #566). A and B
 *                  poll vdp2_tvmd_vblank_in() for 500 ms with DISP 1 and DISP 0 (ST-058-R2 p.21: the bit reads 1
 *                  always with the display off). C times vdp2_tvmd_vblank_in_next_wait(6) with DISP 1 at FRT /128,
 *                  so the 16-bit counter does not wrap inside a 6-field wait. With DISP 0 that wait counts fields on
 *                  VCNT (#416's fix), so V first reads VCNT for 100 ms with DISP 0: D times the wait with DISP 0 only
 *                  when VCNT moved, since a VCNT that stands still would hang D with the screen off. E and F run the
 *                  status-only INTBACK (IREG0 01H, IREG1 00H, IREG2 F0H) 100 times with the display on and 10 times
 *                  with it off, watching SF alone, the SMPC's interrupt masked at the SCU. G reads the RTC through
 *                  the status INTBACK and holds 600 RTC seconds against the FRT, in parts per million. Each row is
 *                  printed as its case ends, with the display on, so a hang shows the last case that ended; G,
 *                  which takes ten minutes, comes last.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#define VERSION			"tvstat_dispoff 0.1.0 (#416 #566)"

// ---------- The screen (intback_display's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_AT			"\x1b[%lu;1H"
#define STATUS_ROW		28

// ---------- The display (dispoff's TVMD, ST-058-R2 p.16 and p.267) ----------
// DISP bit 15, BDCLMD bit 8 (0 black); LSMD, VRESO and HRESO at 0 are 320 x 224 non-interlaced.
#define TVMD_DISP		0x8000
#define TVMD_320X224		0x0000
#define TVMD_ON			(TVMD_DISP | TVMD_320X224)
#define TVMD_OFF		TVMD_320X224

// ---------- The SMPC (ST-169-R1) ----------
// The status-only command: IREG0 01H status, no peripheral data; IREG1 00H no PEN, both ports 15 bytes; IREG2 F0H.
#define IREG0_STATUS		0x01
#define IREG1_NONE		0x00
#define IREG2_INTBACK		0xF0
// IREG0's BREAK (bit 6) ends the command (p.50), for a run still busy at its time out.
#define IREG0_BREAK		0x40
// SF (bit 0): busy while a command runs; set to 1 before COMREG is written (figure 2.2, p.14).
#define SF_BUSY			0x01
// OREG0's RESD (bit 7) is the reset button's status (p.39); OREG1..OREG7 are the RTC, p.39.
#define OREG0_RESD		0x80
#define OREG_SECONDS		7
// OREGs are read with the 8-bit MEMORY_READ as intback_display's _smpc_read does.
#define SMPC_READ(reg)		MEMORY_READ(8, reg)

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, 78.6 ms at 26.8 MHz, so no wrap inside a wait.
#define FRT_DIV_FAST		CPU_FRT_CLOCK_DIV_32
// /128 around C and D only: 6 fields are ~100 ms, longer than the /32 counter wraps.
#define FRT_DIV_SLOW		CPU_FRT_CLOCK_DIV_128
#define TIMEOUT_TICKS		60000
#define TIMED_OUT		0xFFFF
// The fields between two runs, for the SMPC to be idle again.
#define SETTLE_FIELDS		2
// With DISP 0 the V-BLANK cannot pace (that is what B shows), so F's runs are spaced on the FRT.
#define SETTLE_MS			40UL

// A and B: the poll of vdp2_tvmd_vblank_in() for SPAN_MS of FRT.
#define SPAN_MS			500UL
// C and D: the fields waited for by vdp2_tvmd_vblank_in_next_wait().
#define WAIT_FIELDS		6
// E and F: the status commands.
#define STATUS_REPEATS		100
#define DISPOFF_REPEATS		10

// V: the span VCNT is read for with DISP 0, a few fields: a counter that moves goes over its whole range in it.
#define VCNT_SPAN_MS		100UL

// G: the RTC poll, the seconds to count, and the FRT divider the ticks are kept at. At /128 the 16-bit counter
// wraps every ~313 ms; G adds its steps at least every POLL_MS, so no wrap is lost.
#define POLL_MS			20UL
#define RTC_SECONDS		600
#define FRT_DIV_G			CPU_FRT_CLOCK_DIV_128
// G's command waits are bounded by loop passes, not by the FRT, whose count G must not reset: ~10 cycles a pass
// is over 50 ms, far past the ~300 us ST-169-R1 p.17 gives the status.
#define SF_SPIN_LIMIT		200000UL
#define SECONDS_NONE		0xFF

typedef struct {
	uint32_t reads;
	uint32_t ones;
	uint32_t edges;
} vbl_count_t;

typedef struct {
	uint16_t ticks;
	uint8_t timed_out;
	uint8_t oreg0;
} st_run_t;

static vbl_count_t _a_vbl;
static vbl_count_t _b_vbl;
static uint16_t _c_ticks;
static uint16_t _d_ticks;

static uint16_t _e_min;
static uint16_t _e_max;
static uint32_t _e_sum;
static uint32_t _e_timeouts;
static uint8_t _e_oreg0;

static st_run_t _f_runs[DISPOFF_REPEATS];

static uint16_t _v_min;
static uint16_t _v_max;
static uint32_t _v_reads;

static uint32_t _g_ticks;
static uint32_t _g_expected;
static int32_t _g_ppm;

// The FRC, read again when its upper byte changed between two reads (dispoff's _frc_get).
static uint16_t
_frc_get(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	while (true) {
		const uint16_t count = cpu_frt_count_get();

		if (cpu_ioregs->frch == (uint8_t)(count >> 8)) {
			return count;
		}
	}
}

// Waits ms milliseconds on the FRT, adding the 16-bit counter's steps so its wraps don't matter (dispoff's _wait_ms).
static void
_wait_ms(uint32_t ms)
{
	const uint32_t target = ms * cpu_frt_count_1ms_get();
	uint32_t ticks = 0;
	uint16_t last = _frc_get();

	while (ticks < target) {
		const uint16_t now = _frc_get();

		ticks += (uint16_t)(now - last);
		last = now;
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
_status(const char *step)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s", (unsigned long)STATUS_ROW, step);
	_screen_show();
}

// Waits for TVSTAT's VBLANK to read the level given, at most TIMEOUT_TICKS: whether it did (intback_display's).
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

// The edge: the other level first, then this one (intback_display's).
static bool
_edge_wait(uint8_t edge)
{
	const bool in = (edge == 0);

	return _vblank_level_wait(!in) && _vblank_level_wait(in);
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		(void)_edge_wait(0);
	}
}

// A and B: the poll of vdp2_tvmd_vblank_in() for SPAN_MS of FRT, counting reads, reads at 1 and rising edges.
static void
_vbl_count(vbl_count_t *c, uint16_t tvmd)
{
	const uint32_t span = SPAN_MS * cpu_frt_count_1ms_get();
	const uint16_t first = _frc_get();
	uint16_t last = first;
	uint32_t ticks = 0;
	bool prev = false;

	c->reads = 0;
	c->ones = 0;
	c->edges = 0;

	MEMORY_WRITE(16, VDP2(TVMD), tvmd);
	// The level before the span is its first read's, so the start isn't counted as an edge.
	prev = vdp2_tvmd_vblank_in();

	while (ticks < span) {
		const bool now = vdp2_tvmd_vblank_in();

		c->reads++;
		if (now) {
			c->ones++;
			if (!prev) {
				c->edges++;
			}
		}
		prev = now;

		const uint16_t frc = _frc_get();
		const uint16_t step = (uint16_t)(frc - last);

		if (frc != last) {
			ticks += step;
			last = frc;
		}
	}
}

// C and D: the ticks vdp2_tvmd_vblank_in_next_wait(WAIT_FIELDS) takes, at the divider in use.
static uint16_t
_wait_ticks(void)
{
	const uint16_t first = _frc_get();

	vdp2_tvmd_vblank_in_next_wait(WAIT_FIELDS);

	return (uint16_t)(uint16_t)(_frc_get() - first);
}

// One status INTBACK: SF idle first (with a time out), then the command, then SF watched until it falls or the time
// is out. A run still busy at its time out gets a BREAK, so that the next command is not stacked on it. The ticks are
// the FRT's at the fall, counted from 0 after SF was set, so they are the counter's own reading, not a span.
static uint16_t
_status_run(uint8_t *oreg0)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);
	uint16_t ticks = TIMED_OUT;

	*oreg0 = 0;

	cpu_frt_count_set(0);
	while ((*sf & SF_BUSY) != 0) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			break;
		}
	}

	MEMORY_WRITE(8, IREG(0), IREG0_STATUS);
	MEMORY_WRITE(8, IREG(1), IREG1_NONE);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);

	*sf = SF_BUSY;
	cpu_frt_count_set(0);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	for (;;) {
		const uint16_t now = cpu_frt_count_get();

		if ((*sf & SF_BUSY) == 0) {
			ticks = now;
			break;
		}
		if (now >= TIMEOUT_TICKS) {
			MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
			break;
		}
	}

	if (ticks != TIMED_OUT) {
		*oreg0 = SMPC_READ(OREG(0));
	}

	return ticks;
}

// E: the status command STATUS_REPEATS times with the display on, the SF alone watched: no SMPC interrupt handler is
// installed and the SCU's mask is left as it is, so the interrupt cannot reach the CPU and SF is all there is.
static void
_case_e(void)
{
	_e_min = TIMED_OUT;
	_e_max = 0;
	_e_sum = 0;
	_e_timeouts = 0;
	_e_oreg0 = 0;

	for (uint32_t i = 0; i < STATUS_REPEATS; i++) {
		uint8_t oreg0 = 0;

		_fields_wait(SETTLE_FIELDS);

		const uint16_t ticks = _status_run(&oreg0);

		if (ticks == TIMED_OUT) {
			_e_timeouts++;
			continue;
		}
		if (i == 0) {
			_e_oreg0 = oreg0;
		}
		_e_min = (ticks < _e_min) ? ticks : _e_min;
		_e_max = (ticks > _e_max) ? ticks : _e_max;
		_e_sum += ticks;
	}
}

// F: the same command DISPOFF_REPEATS times with DISP 0 for the whole case, the runs spaced on the FRT, not on the
// fields: with the display off the V-BLANK cannot pace the program.
static void
_case_f(void)
{
	for (uint32_t i = 0; i < DISPOFF_REPEATS; i++) {
		_wait_ms(SETTLE_MS);
		_f_runs[i].ticks = _status_run(&_f_runs[i].oreg0);
		_f_runs[i].timed_out = (_f_runs[i].ticks == TIMED_OUT);
	}
}

// V: VCNT read for VCNT_SPAN_MS with DISP 0, latched as Janus latches it. Whether it moves decides D: with the
// display off vdp2_tvmd_vblank_in_next_wait() counts fields on VCNT, and a VCNT that stands still would hang it.
static void
_case_v(void)
{
	const uint32_t span = VCNT_SPAN_MS * cpu_frt_count_1ms_get();
	uint32_t ticks = 0;
	uint16_t last = _frc_get();

	_v_min = 0xFFFF;
	_v_max = 0;
	_v_reads = 0;

	MEMORY_WRITE(16, VDP2(TVMD), TVMD_OFF);

	while (ticks < span) {
		vdp2_tvmd_extern_latch();

		const uint16_t vcnt = vdp2_tvmd_vcount_get();

		_v_min = (vcnt < _v_min) ? vcnt : _v_min;
		_v_max = (vcnt > _v_max) ? vcnt : _v_max;
		_v_reads++;

		const uint16_t now = _frc_get();

		ticks += (uint16_t)(now - last);
		last = now;
	}

	MEMORY_WRITE(16, VDP2(TVMD), TVMD_ON);
}

// Adds the FRT's steps since the last call to a running total: G's clock, which nothing may reset.
static void
_frt_advance(uint32_t *total, uint16_t *last)
{
	const uint16_t now = _frc_get();

	*total += (uint16_t)(now - *last);
	*last = now;
}

// The RTC's seconds through one status INTBACK, keeping G's total running: the waits are bounded by loop passes,
// not by the FRT, which _status_run() resets. SECONDS_NONE when SF never fell or the byte isn't BCD.
static uint8_t
_rtc_seconds_get(uint32_t *total, uint16_t *last)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);
	uint32_t spins = 0;

	while (((*sf & SF_BUSY) != 0) && (spins < SF_SPIN_LIMIT)) {
		spins++;
	}

	MEMORY_WRITE(8, IREG(0), IREG0_STATUS);
	MEMORY_WRITE(8, IREG(1), IREG1_NONE);
	MEMORY_WRITE(8, IREG(2), IREG2_INTBACK);
	*sf = SF_BUSY;
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_INTBACK);

	for (spins = 0; ((*sf & SF_BUSY) != 0); spins++) {
		if (spins >= SF_SPIN_LIMIT) {
			MEMORY_WRITE(8, IREG(0), IREG0_BREAK);
			_frt_advance(total, last);
			return SECONDS_NONE;
		}
	}

	_frt_advance(total, last);

	// The seconds byte, OREG7, is BCD (ST-169-R1 p.39); a byte whose nibbles are not digits is not one.
	const uint8_t raw = SMPC_READ(OREG(OREG_SECONDS));
	const uint8_t hi = (uint8_t)((raw >> 4) & 0x0F);
	const uint8_t lo = (uint8_t)(raw & 0x0F);

	return ((hi > 9) || (lo > 9)) ? SECONDS_NONE : (uint8_t)((hi * 10) + lo);
}

// G: the RTC polled every POLL_MS. The count starts at a change of the seconds (the first reading only sets the
// value to change from), and ends RTC_SECONDS changes later, so both ends are edges, each late by one poll at most:
// 20 ms in 600 s, 33 ppm. The FRT's running total over those edges, against the ticks 600 s take at the
// divider's nominal rate, gives the RTC against the FRT in ppm.
static void
_case_g(void)
{
	uint32_t total = 0;
	uint32_t start = 0;
	uint8_t prev = SECONDS_NONE;
	uint32_t changes = 0;
	bool started = false;

	_g_ticks = 0;
	_g_expected = 0;
	_g_ppm = 0;

	cpu_frt_init(FRT_DIV_G);

	uint16_t last = _frc_get();

	while (changes < RTC_SECONDS) {
		const uint8_t seconds = _rtc_seconds_get(&total, &last);

		if (seconds != SECONDS_NONE) {
			if ((prev != SECONDS_NONE) && (seconds != prev)) {
				if (started) {
					changes++;
				} else {
					started = true;
					start = total;
				}
				dbgio_printf(ROW_AT CLEAR_LINE "G rtc %lu/%lu s", (unsigned long)STATUS_ROW,
				    (unsigned long)changes, (unsigned long)RTC_SECONDS);
				_screen_show();
				_frt_advance(&total, &last);
			}
			prev = seconds;
		}

		// POLL_MS on the running total, so the wait itself is counted.
		const uint32_t until = total + (POLL_MS * cpu_frt_count_1ms_get());

		while (total < until) {
			_frt_advance(&total, &last);
		}
	}

	const uint32_t expected = RTC_SECONDS * 1000UL * cpu_frt_count_1ms_get();

	_g_ticks = total - start;
	_g_expected = expected;
	//? #566 gives the native's figure for this as 0.19%; the console's is what this measures. Printed, not judged.
	_g_ppm = (int32_t)((((int64_t)_g_ticks - (int64_t)expected) * 1000000) / (int64_t)expected);
}

// ---------- The page: one row a case, printed when the case ends, with the display on ----------

#define ROW_A			2
#define ROW_B			3
#define ROW_C			4
#define ROW_V			5
#define ROW_D			6
#define ROW_E			7
#define ROW_E_OREG		8
#define ROW_F			9
#define ROW_F_OREG		10
#define ROW_G			11

// FRT ticks to microseconds at the divider in use.
static uint32_t
_ticks_us(uint32_t ticks)
{
	return (uint32_t)(((uint64_t)ticks * 1000) / cpu_frt_count_1ms_get());
}

static void
_row_vbl(unsigned long row, const char *name, const vbl_count_t *c)
{
	dbgio_printf(ROW_AT CLEAR_LINE "%s rd %lu one %lu edg %lu", row, name, (unsigned long)c->reads,
	    (unsigned long)c->ones, (unsigned long)c->edges);
	_screen_show();
}

static void
_row_e(void)
{
	const uint32_t n = STATUS_REPEATS - _e_timeouts;
	const uint32_t mean = (n != 0) ? (_e_sum / n) : 0;

	dbgio_printf(ROW_AT CLEAR_LINE "E st on  %lu-%luus avg %lu t%lu", (unsigned long)ROW_E,
	    (unsigned long)_ticks_us(_e_min), (unsigned long)_ticks_us(_e_max), (unsigned long)_ticks_us(mean),
	    (unsigned long)_e_timeouts);
	dbgio_printf(ROW_AT CLEAR_LINE "E oreg0 %02X", (unsigned long)ROW_E_OREG, (unsigned int)_e_oreg0);
	_screen_show();
}

static void
_row_f(void)
{
	uint16_t least = TIMED_OUT;
	uint16_t most = 0;
	uint32_t timeouts = 0;
	uint8_t oreg0 = 0;
	bool oreg0_kept = false;

	for (uint32_t i = 0; i < DISPOFF_REPEATS; i++) {
		const st_run_t * const run = &_f_runs[i];

		if (run->timed_out) {
			timeouts++;
			continue;
		}
		least = (run->ticks < least) ? run->ticks : least;
		most = (run->ticks > most) ? run->ticks : most;
		if (!oreg0_kept) {
			oreg0 = run->oreg0;
			oreg0_kept = true;
		}
	}

	if (timeouts == DISPOFF_REPEATS) {
		dbgio_printf(ROW_AT CLEAR_LINE "F st off none answered t%lu", (unsigned long)ROW_F, (unsigned long)timeouts);
	} else {
		dbgio_printf(ROW_AT CLEAR_LINE "F st off %lu-%luus t%lu", (unsigned long)ROW_F,
		    (unsigned long)_ticks_us(least), (unsigned long)_ticks_us(most), (unsigned long)timeouts);
		dbgio_printf(ROW_AT CLEAR_LINE "F oreg0 %02X", (unsigned long)ROW_F_OREG, (unsigned int)oreg0);
	}
	_screen_show();
}

// ---------- Entry ----------

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(FRT_DIV_FAST);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	_screen_show();

	// The SMPC's interrupt masked at the SCU for E, F and G: SF alone is watched, and no handler meets an answer.
	scu_ic_mask_set(scu_ic_mask_get() | SCU_IC_MASK_SYSTEM_MANAGER);

	_status("A vbl on");
	_vbl_count(&_a_vbl, TVMD_ON);
	_row_vbl(ROW_A, "A vbl on ", &_a_vbl);

	// B ends with the display put back on, before its row is printed.
	_status("B vbl off");
	_vbl_count(&_b_vbl, TVMD_OFF);
	MEMORY_WRITE(16, VDP2(TVMD), TVMD_ON);
	_row_vbl(ROW_B, "B vbl off", &_b_vbl);

	// C and D at /128: 6 fields are longer than the /32 counter wraps.
	_status("C wait on");
	cpu_frt_init(FRT_DIV_SLOW);
	_c_ticks = _wait_ticks();
	dbgio_printf(ROW_AT CLEAR_LINE "C wait on  %luus", (unsigned long)ROW_C, (unsigned long)_ticks_us(_c_ticks));
	_screen_show();
	cpu_frt_init(FRT_DIV_FAST);

	_status("V vcnt off");
	_case_v();
	dbgio_printf(ROW_AT CLEAR_LINE "V vcnt off %u-%u rd %lu", (unsigned long)ROW_V, (unsigned int)_v_min,
	    (unsigned int)_v_max, (unsigned long)_v_reads);
	_screen_show();

	if (_v_min != _v_max) {
		_status("D wait off");
		cpu_frt_init(FRT_DIV_SLOW);
		MEMORY_WRITE(16, VDP2(TVMD), TVMD_OFF);
		_d_ticks = _wait_ticks();
		MEMORY_WRITE(16, VDP2(TVMD), TVMD_ON);
		dbgio_printf(ROW_AT CLEAR_LINE "D wait off %luus", (unsigned long)ROW_D, (unsigned long)_ticks_us(_d_ticks));
		_screen_show();
		cpu_frt_init(FRT_DIV_FAST);
	} else {
		dbgio_printf(ROW_AT CLEAR_LINE "D skipped: VCNT stood still", (unsigned long)ROW_D);
		_screen_show();
	}

	_status("E st on");
	_case_e();
	_row_e();

	_status("F st off");
	MEMORY_WRITE(16, VDP2(TVMD), TVMD_OFF);
	_case_f();
	MEMORY_WRITE(16, VDP2(TVMD), TVMD_ON);
	_row_f();

	_status("G rtc vs frt");
	_case_g();
	dbgio_printf(ROW_AT CLEAR_LINE "G %lu/%lu tk %ld ppm", (unsigned long)ROW_G, (unsigned long)_g_ticks,
	    (unsigned long)_g_expected, (long)_g_ppm);
	dbgio_printf(ROW_AT CLEAR_LINE "complete", (unsigned long)STATUS_ROW);
	_screen_show();

	for (;;) {
		_fields_wait(1);
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
