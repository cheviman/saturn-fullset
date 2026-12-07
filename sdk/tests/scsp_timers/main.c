/**
 *    Name:         main.c
 *    Description:  The SCSP's timer A on a console (#289): the master SH-2 times the first request after a TIMA write
 *                  at TACTL 0 and 3, and counts MCIPD bit 10's requests ("one interrupt each sample") over timer A's
 *                  periods. The results go on the screen, for a photo, and through stdout (the master's SCI).
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     07-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What the SCSP User's Manual (ST-077-R2) says, and what each line of the screen checks:
 *
 *    - Timer A counts up once each 2^TACTL samples, and requests when its count reaches FFH (pp. 92-94, Tables 4.33
 *      to 4.37): written 0, a request each 256 samples. The period line is the control: 16 periods timed by the FRT
 *      give the SH-2's cycles a sample, which the clocks give (26.8741 MHz at NTSC 320 over 44,100 Hz: 609.390).
 *    - Per p. 94, once TIMA, TIMB and TIMC are written the counter starts right away: the first request
 *      comes (255 - TIMA) counts after the write. At TACTL 0 that is (254 - TIMA, 255 - TIMA] samples, the part of a
 *      sample being where in it the write fell. The control is the difference between TIMA 00H and 80H, which must
 *      be 128 samples whatever the rule. The console answered one count later (0.1.0, 06-12-2026: 255.28-255.98
 *      samples for 00H, so the timer's next count takes the write: docs/decisions.md, #289).
 *    - //? Whether a TIMA write restarts TACTL's prescaler isn't in the manual. At TACTL 3 a prescaler that runs on
 *      puts the first request anywhere in ((254 - TIMA) * 8, (255 - TIMA) * 8] samples; one restarted by the write
 *      within a sample of (255 - TIMA) * 8. The 16 writes of each line fall half a sample apart, over 8 samples, so
 *      the spread of min..max says which.
 *    - MCIPD bit 10 is "one interrupt each sample" (p. 98, Table 4.38): over 4 periods of timer A (1024 samples) the
 *      SH-2, polling MCIPD and clearing it in MCIRE (pp. 96-97), counts 1024 when its loop is faster than a sample
 *      (the polls line says how many reads it made). The native's SH-2 saw the chip once a scheduler segment (2-3
 *      samples) and counted 366; since #515 it sees every sample and counts 1,024, as the console does.
 *
 *    The 68000 is stopped (SNDOFF) and no slot is keyed on: nothing else writes the SCSP while the disc measures.
 *    Every wait ends after WAIT_TIMEOUT_FRT and the screen names the step that timed out.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include <janus.h>

#define VERSION				"scsp_timers 0.1.0 (#289)"

// --- The SCSP as the SH-2 sees it (SCSP(x) is 0x25B00000 + x, cache-through, SCU User's Manual Figure 1.5).
#define SCSP_REG(off)			(*(volatile uint16_t *)SCSP(off))

// Timer A at $418: TACTL in bits 10-8, TIMA in bits 7-0 (ST-077-R2 pp. 92-94, sdk/sound/slot.h).
#define SCSP_TIMER_A			0x418
#define TACTL_SHIFT			8
#define TIMER_TOP			0xFF	// the count that requests (p. 93)
#define TICK_SAMPLES			256	// a request each 256 counts, TIMA written 0

// The main CPU's interrupt registers (pp. 28-29 and 96-97; the offsets are the native emulator's,
// emu/src/system_bus/system_bus.cpp, as scsp_envelope takes them): MCIEB enables, MCIPD shows the requests whether
// enabled or not, MCIRE clears them.
#define SCSP_MCIEB			0x42A
#define SCSP_MCIPD			0x42C
#define SCSP_MCIRE			0x42E
#define INT_TIMER_A			(1 << 6)	// Table 4.38: bit 6, timer A
#define INT_SAMPLE			(1 << 10)	// Table 4.38: bit 10, one each sample

// The FRT counts phi/8 (cpu_frt_init); 16 bits wrap each 19.5 ms at 26.8741 MHz, so it is summed while polling.
#define FRT_CYCLES_PER_TICK		8
// Every wait ends after this many FRT ticks, about 0.48 s at NTSC 320's 26.8741 MHz / 8; the longest the disc asks
// for is 256 counts at TACTL 3, 2,048 samples (46 ms).
#define WAIT_TIMEOUT_FRT		1600000

// The expected cycles a sample, x 1000: 26,874,100 Hz (NTSC, 320 dots: the SH-2's clock as the SMPC sets it,
// ST-169-R1) over 44,100 Hz (ST-077-R2 p. 92). //? Shown beside the measure, not used by it.
#define CYCLES_EXPECTED_X1000		609390

#define PERIOD_TICKS			16	// the control: 16 periods, 4,096 samples
#define REPS				16	// writes timed for each case
#define PHASE_STEPS_A_SAMPLE		2	// a write each half sample: REPS cover 8 samples, TACTL 3's prescale
#define EDGE_PERIODS			4	// bit 10 counted over 4 periods, 1,024 samples
#define SAMPLE_SCALE			100	// samples shown to 2 decimals
#define CYCLES_SCALE			1000	// cycles a sample shown to 3 decimals

#define STRINGIFY_(x)			#x
#define STRINGIFY(x)			STRINGIFY_(x)
#define AT(row, col)			"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR				"\x1b[2J"
#define TABLE_ROW			10	// the first case's row; AT() takes constants only

typedef struct {
	uint8_t tactl;
	uint8_t tima;
} case_t;

// TACTL 0: 00H and 80H are the control pair (128 samples apart); F0H and FEH show the rule close to the request.
// TACTL 3: the prescaler question.
static const case_t _cases[] = {
	{ 0, 0x00 }, { 0, 0x80 }, { 0, 0xF0 }, { 0, 0xFE },
	{ 3, 0xF0 }, { 3, 0xFE }
};

#define CASE_COUNT			(sizeof(_cases) / sizeof(_cases[0]))

typedef struct {
	uint32_t min;		// samples x SAMPLE_SCALE
	uint32_t max;
} first_t;

static first_t _first[CASE_COUNT];
static uint32_t _period_frt;
static uint32_t _edges;
static uint32_t _edge_polls;
static uint32_t _edge_periods;
static const char *_timeout_step;

// The FRT summed while polling.
static uint32_t _frt;
static uint16_t _frt_last;

static inline void __always_inline
_frt_poll(void)
{
	const uint16_t now = cpu_frt_count_get();

	_frt += (uint16_t)(now - _frt_last);
	_frt_last = now;
}

// Polls MCIPD until one of the bits in mask is set; false, with the step's name kept, when WAIT_TIMEOUT_FRT passes
// first. A timeout stops every later wait at once, so the run still reaches its screen.
static bool
_wait(uint16_t mask, const char *step)
{
	if (_timeout_step != NULL) {
		return false;
	}

	_frt_poll();

	const uint32_t start = _frt;

	while ((SCSP_REG(SCSP_MCIPD) & mask) == 0) {
		_frt_poll();

		if ((_frt - start) >= WAIT_TIMEOUT_FRT) {
			_timeout_step = step;

			return false;
		}
	}

	_frt_poll();

	return true;
}

// Timer A at TACTL 0, TIMA 0, and its next request waited for and cleared: the count then starts at 00H.
static void
_sync(const char *step)
{
	SCSP_REG(SCSP_TIMER_A) = 0;
	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;
	(void)_wait(INT_TIMER_A, step);
	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;
}

static void
_scsp_init(void)
{
	smpc_smc_sndoff_call();

	// No sound request to the SH-2: the requests are polled.
	SCSP_REG(SCSP_MCIEB) = 0;
	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A | INT_SAMPLE;
}

static uint32_t
_frt_to_samples(uint32_t frt)
{
	if (_period_frt == 0) {
		return 0;
	}

	const uint64_t samples = (uint64_t)PERIOD_TICKS * TICK_SAMPLES;

	return (uint32_t)(((uint64_t)frt * samples * SAMPLE_SCALE + _period_frt / 2) / _period_frt);
}

// The control: PERIOD_TICKS requests of timer A at TACTL 0, TIMA 0, timed from a request to the last.
static void
_measure_period(void)
{
	_sync("period sync");

	const uint32_t start = _frt;

	for (uint32_t i = 0; i < PERIOD_TICKS; i++) {
		(void)_wait(INT_TIMER_A, "period");
		SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;
	}

	_period_frt = _frt - start;
}

// One case: REPS writes, each PHASE_STEP later in the sample than the one before, from a request of timer A at
// TACTL 0; each write's time to the first request after it.
static void
_measure_first(uint32_t index)
{
	const case_t *c = &_cases[index];
	const uint32_t phase_step = _period_frt / (PERIOD_TICKS * TICK_SAMPLES * PHASE_STEPS_A_SAMPLE);
	first_t *first = &_first[index];

	first->min = UINT32_MAX;
	first->max = 0;

	for (uint32_t rep = 0; rep < REPS; rep++) {
		_sync("first sync");

		const uint32_t from = _frt;

		while ((_frt - from) < rep * phase_step) {
			_frt_poll();
		}

		_frt_poll();

		const uint32_t write = _frt;

		SCSP_REG(SCSP_TIMER_A) = (uint16_t)((c->tactl << TACTL_SHIFT) | c->tima);

		if (!_wait(INT_TIMER_A, "first request")) {
			return;
		}

		SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;

		const uint32_t samples = _frt_to_samples(_frt - write);

		first->min = (samples < first->min) ? samples : first->min;
		first->max = (samples > first->max) ? samples : first->max;
	}
}

// Bit 10's requests over EDGE_PERIODS periods of timer A: each seen is counted and cleared.
static void
_measure_edges(void)
{
	_sync("edges sync");
	SCSP_REG(SCSP_MCIRE) = INT_SAMPLE;

	_edges = 0;
	_edge_polls = 0;
	_edge_periods = 0;

	_frt_poll();

	const uint32_t start = _frt;

	while (_edge_periods < EDGE_PERIODS) {
		const uint16_t pending = SCSP_REG(SCSP_MCIPD);

		_edge_polls++;

		if ((pending & INT_SAMPLE) != 0) {
			_edges++;
			SCSP_REG(SCSP_MCIRE) = INT_SAMPLE;
		}

		if ((pending & INT_TIMER_A) != 0) {
			_edge_periods++;
			SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;
		}

		_frt_poll();

		if ((_frt - start) >= WAIT_TIMEOUT_FRT) {
			_timeout_step = "bit 10 count";

			return;
		}
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_print(void)
{
	const uint32_t samples = PERIOD_TICKS * TICK_SAMPLES;
	const uint32_t cycles = (_period_frt == 0) ? 0 : (uint32_t)(((uint64_t)_period_frt * FRT_CYCLES_PER_TICK *
	    CYCLES_SCALE + samples / 2) / samples);

	printf("scsp_timers: period ticks %lu frt %lu cycles_x1000 %lu\n", (unsigned long)PERIOD_TICKS,
	    (unsigned long)_period_frt, (unsigned long)cycles);

	dbgio_printf(CLEAR AT(2, 2) VERSION);
	dbgio_printf(AT(4, 2) "period %lu frt / %lu samples", (unsigned long)_period_frt, (unsigned long)samples);
	dbgio_printf(AT(5, 2) "cycles a sample %lu.%03lu", (unsigned long)(cycles / CYCLES_SCALE),
	    (unsigned long)(cycles % CYCLES_SCALE));
	dbgio_printf(AT(6, 2) "  manual %lu.%03lu", (unsigned long)(CYCLES_EXPECTED_X1000 / CYCLES_SCALE),
	    (unsigned long)(CYCLES_EXPECTED_X1000 % CYCLES_SCALE));

	dbgio_printf(AT(8, 2) "first request, samples, %u writes", REPS);
	dbgio_printf(AT(9, 2) "TACTL TIMA   min..max     manual");

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const case_t *c = &_cases[i];
		const uint32_t counts = TIMER_TOP - c->tima;
		const uint32_t prescale = 1UL << c->tactl;
		const first_t *f = &_first[i];

		printf("scsp_timers: first tactl %u tima %02X min_x100 %lu max_x100 %lu\n", c->tactl, c->tima,
		    (unsigned long)f->min, (unsigned long)f->max);
		dbgio_printf("\x1b[%lu;2H  %u    %02X %4lu.%02lu..%4lu.%02lu %lu..%lu", (unsigned long)(TABLE_ROW + i),
		    c->tactl, c->tima,
		    (unsigned long)(f->min / SAMPLE_SCALE), (unsigned long)(f->min % SAMPLE_SCALE),
		    (unsigned long)(f->max / SAMPLE_SCALE), (unsigned long)(f->max % SAMPLE_SCALE),
		    (unsigned long)((counts - 1) * prescale), (unsigned long)(counts * prescale));
	}

	const uint32_t edge_samples = EDGE_PERIODS * TICK_SAMPLES;

	printf("scsp_timers: bit10 periods %lu edges %lu polls %lu\n", (unsigned long)_edge_periods,
	    (unsigned long)_edges, (unsigned long)_edge_polls);
	dbgio_printf(AT(18, 2) "bit 10 over %lu samples: %lu", (unsigned long)edge_samples, (unsigned long)_edges);
	dbgio_printf(AT(19, 2) "  manual %lu, polls %lu", (unsigned long)edge_samples, (unsigned long)_edge_polls);

	if (_timeout_step != NULL) {
		printf("scsp_timers: timeout at %s\n", _timeout_step);
		dbgio_printf(AT(22, 2) "TIMEOUT at: %s", _timeout_step);
	} else {
		printf("scsp_timers: complete\n");
		dbgio_printf(AT(22, 2) "complete!");
	}

	_screen_show();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(2, 2) VERSION AT(4, 2) "measuring...");
	_screen_show();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	_frt_last = cpu_frt_count_get();
	_scsp_init();

	// No interrupt while the FRT times the chip: a handler's time would land in a measure.
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	_measure_period();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		_measure_first(i);
	}

	_measure_edges();

	cpu_intc_mask_set(mask);

	_print();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(60);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
