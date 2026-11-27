/**
 *    Name:         main.c
 *    Description:  The FRT counters' test disc (#114): runs the calibrated loops on each SH-2 and writes the ticks
 *                  and conversions to VDP2 VRAM, which sdk/tests/frt_perf.py reads, and shows each case's ticks
 *                  against the SH7604 manual's on the screen, for a console with no link (#1-#3).
 *    Version:      0.2.0
 *    Created:      23-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "frt_perf_test.h"

// The loops in loops.sx, called with the iteration count in R4.
void frt_perf_loop_nops(uint32_t iterations);
void frt_perf_loop_branches(uint32_t iterations);
void frt_perf_loop_branches_aligned(uint32_t iterations);

// The cases: the loop's cycles per iteration and the FRT's divisor are known, so the ticks measured are a check
// on the emulator's SH-2 and FRT.
struct frt_perf_case {
	uint8_t cpu;
	uint8_t loop;
	uint32_t iterations;
	uint8_t cks;
	uint8_t mask;
	uint8_t wrap;
};

#define CASE(n) { FRT_PERF_CASE_##n##_CPU, FRT_PERF_CASE_##n##_LOOP, FRT_PERF_CASE_##n##_ITERATIONS, \
		FRT_PERF_CASE_##n##_CKS, FRT_PERF_CASE_##n##_MASK, FRT_PERF_CASE_##n##_WRAP }

static const struct frt_perf_case _cases[FRT_PERF_CASES] = {
	CASE(0), CASE(1), CASE(2), CASE(3), CASE(4), CASE(5), CASE(6),
	CASE(7), CASE(8), CASE(9), CASE(10), CASE(11), CASE(12), CASE(13), CASE(14)
};

static cpu_perf_t _counters[FRT_PERF_CASES];
static volatile bool _slave_done __uncached;

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + FRT_PERF_RECORD_OFFSET))

static void
_run_case(uint32_t k)
{
	const struct frt_perf_case *c = &_cases[k];

	// The FRT's divisor is set by TCR's CKS1-0; cpu_frt_init clears the OVI handler, so cpu_perf_init must follow
	// it to restore the wrap counting.
	if (c->cks != 0) {
		cpu_frt_init(c->cks);
		cpu_perf_init();
	}

	uint8_t cpu_mask = cpu_intc_mask_get();
	uint8_t scu_mask = 0;
	bool scu_changed = false;

	// At mask 14 the FRT's interrupts are enabled; on the master the SCU's must be masked at the SCU too, or its
	// V-BLANK-IN (level 15) would still fire.
	if (c->mask == FRT_PERF_MASK_FRT_ONLY && cpu_dual_executor_get() == CPU_MASTER) {
		scu_mask = scu_ic_mask_get();
		scu_ic_mask_set(SCU_IC_MASK_ALL);
		scu_changed = true;
	}
	cpu_intc_mask_set(c->mask);

	// A wrap case starts near the wrap so that its interval crosses exactly one (frt_perf_test.h).
	if (c->wrap) {
		cpu_frt_count_set(FRT_PERF_WRAP_FRC);
	}

	cpu_perf_clear(&_counters[k]);
	cpu_perf_start(&_counters[k]);

	if (c->loop == FRT_PERF_LOOP_NOPS) {
		frt_perf_loop_nops(c->iterations);
	} else if (c->loop == FRT_PERF_LOOP_BRANCHES) {
		frt_perf_loop_branches(c->iterations);
	} else {
		frt_perf_loop_branches_aligned(c->iterations);
	}

	cpu_perf_stop(&_counters[k]);

	cpu_intc_mask_set(cpu_mask);
	if (scu_changed) {
		scu_ic_mask_set(scu_mask);
	}

	// Restore the default divisor and OVI handler for the next case or the record write.
	if (c->cks != 0) {
		cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
		cpu_perf_init();
	}
}

static void
_slave_entry(void)
{
	cpu_perf_init();

	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		if (_cases[k].cpu == FRT_PERF_SLAVE) {
			_run_case(k);
		}
	}

	_slave_done = true;
}

// The screen, for a console: the console's cursor escape, ESC [ row ; col H, as in the hello sample.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define VERSION			"frt_perf 0.2.0 (#114)"
#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define FIRST_CASE_ROW		5
// The doubling pairs shown: N and 2N of the same CPU, loop, divisor, mask and wrap (frt_perf_test.h's cases).
#define PAIRS			5
#define PAIR_ROW		(FIRST_CASE_ROW + FRT_PERF_CASES + 1)
// The error is shown in hundredths of a percent: 100 is 1%, #114's tolerance.
#define ERROR_SCALE		10000
#define TICKS_SCALE		10	// the expected ticks to one decimal

static const uint8_t _pairs[PAIRS][2] = { { 0, 1 }, { 2, 3 }, { 13, 14 }, { 7, 8 }, { 9, 10 } };

// The loop's cycles per iteration by the SH7604 manual (frt_perf_test.h).
static uint32_t
_loop_cycles(uint8_t loop)
{
	return (loop == FRT_PERF_LOOP_NOPS) ? FRT_PERF_NOPS_CYCLES : FRT_PERF_BRANCHES_CYCLES;
}

static const char *
_loop_name(uint8_t loop)
{
	if (loop == FRT_PERF_LOOP_NOPS) {
		return "nops";
	}
	return (loop == FRT_PERF_LOOP_BRANCHES) ? "bran" : "bral";
}

// A tick is 8 cycles at CKS 0, 32 at CKS 1 (TCR's CKS1-0, SH7604 manual 11.2.6, p.302).
static uint32_t
_divisor(uint8_t cks)
{
	return 8UL << (2 * cks);
}

// Every case's ticks against the manual's (frt_perf.py's expectation: the iterations' cycles less the last
// BF/S's saved state, over the divisor), and each doubling pair's 2N - N against N's cycles alone.
static void
_page(void)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "ticks against the SH7604 tables, 1%% ok");
	dbgio_printf(AT(4, 1) " # c loop  iters   ticks  expected err%%");

	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		const struct frt_perf_case *c = &_cases[k];
		const uint64_t cycles = (uint64_t)_loop_cycles(c->loop) * c->iterations - FRT_PERF_LAST_ITERATION_SAVES;
		const uint64_t expected_x10 = (cycles * TICKS_SCALE + _divisor(c->cks) / 2) / _divisor(c->cks);
		const uint64_t measured_x10 = (uint64_t)cpu_perf_ticks_get(&_counters[k]) * TICKS_SCALE;
		const uint64_t diff = (measured_x10 > expected_x10) ? (measured_x10 - expected_x10) : (expected_x10 - measured_x10);
		const uint32_t error = (uint32_t)((diff * ERROR_SCALE + expected_x10 / 2) / expected_x10);

		dbgio_printf("\x1b[%lu;1H%2lu %c %s %6lu %7lu %7lu.%lu %lu.%02lu", (unsigned long)(FIRST_CASE_ROW + k),
		    (unsigned long)k, (c->cpu == FRT_PERF_MASTER) ? 'M' : 'S', _loop_name(c->loop),
		    (unsigned long)c->iterations, (unsigned long)cpu_perf_ticks_get(&_counters[k]),
		    (unsigned long)(expected_x10 / TICKS_SCALE), (unsigned long)(expected_x10 % TICKS_SCALE),
		    (unsigned long)(error / 100), (unsigned long)(error % 100));
	}

	dbgio_printf("\x1b[%lu;1H2N-N    ticks  expected err%%", (unsigned long)PAIR_ROW);
	for (uint32_t p = 0; p < PAIRS; p++) {
		const struct frt_perf_case *n = &_cases[_pairs[p][0]];
		const uint32_t diff = cpu_perf_ticks_get(&_counters[_pairs[p][1]]) - cpu_perf_ticks_get(&_counters[_pairs[p][0]]);
		const uint64_t expected_x10 = ((uint64_t)_loop_cycles(n->loop) * n->iterations * TICKS_SCALE) / _divisor(n->cks);
		const uint64_t measured_x10 = (uint64_t)diff * TICKS_SCALE;
		const uint64_t off = (measured_x10 > expected_x10) ? (measured_x10 - expected_x10) : (expected_x10 - measured_x10);
		const uint32_t error = (uint32_t)((off * ERROR_SCALE + expected_x10 / 2) / expected_x10);

		dbgio_printf("\x1b[%lu;1H%2u/%-2u %8lu %7lu.%lu %lu.%02lu", (unsigned long)(PAIR_ROW + 1 + p),
		    (unsigned int)_pairs[p][0], (unsigned int)_pairs[p][1], (unsigned long)diff,
		    (unsigned long)(expected_x10 / TICKS_SCALE), (unsigned long)(expected_x10 % TICKS_SCALE),
		    (unsigned long)(error / 100), (unsigned long)(error % 100));
	}

	dbgio_printf(AT(27, 1) "complete! page 1 of 1");
}

void
main(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	// The master's cases, in order.
	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		if (_cases[k].cpu == FRT_PERF_MASTER) {
			_run_case(k);
		}
	}

	// The slave's cases: clear the counters, then load the cached copy of the ticks line so the master's cache
	// holds it before the slave runs; the slave's write-through store updates memory, not the master's cache.
	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		if (_cases[k].cpu == FRT_PERF_SLAVE) {
			cpu_perf_clear(&_counters[k]);
		}
	}
	(void)*(volatile uint32_t *)&_counters[FRT_PERF_CACHED_CASE].ticks;

	_slave_done = false;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();
	while (!_slave_done) {
	}

	// The master's cache may still hold the line from before the slave ran; read it as a plain load to see what
	// the cache has (the SH-2's cache doesn't see the other CPU's writes, p.219).
	const uint32_t cached = *(volatile uint32_t *)&_counters[FRT_PERF_CACHED_CASE].ticks;

	// The record, in VDP2 VRAM: the ticks of each case, the cached copy, the microseconds of case 0, the clock,
	// the conversions, and the done marker last.
	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		RECORD[FRT_PERF_W_TICKS + k] = cpu_perf_ticks_get(&_counters[k]);
	}
	RECORD[FRT_PERF_W_CACHED] = cached;
	RECORD[FRT_PERF_W_US] = cpu_perf_us_get(&_counters[0]);
	RECORD[FRT_PERF_W_CLOCK] = cpu_perf_clock_get();

	uint32_t i = 0;
	for (uint32_t t = 0; t < FRT_PERF_CONV_TICK_COUNTS; t++) {
		const uint32_t ticks = (t == 0) ? FRT_PERF_CONV_TICKS_0 : FRT_PERF_CONV_TICKS_1;
		for (uint8_t cks = 0; cks < FRT_PERF_CONV_CKS_COUNT; cks++) {
			for (uint8_t clock = 0; clock < FRT_PERF_CONV_CLOCKS; clock++) {
				RECORD[FRT_PERF_W_CONV + i++] = cpu_perf_ticks_us(ticks, cks, (cpu_perf_clock_t)clock);
			}
		}
	}

	RECORD[FRT_PERF_W_DONE] = FRT_PERF_DONE;

	// The screen comes after every case and the record: dbgio's flush is a CPU-DMAC transfer, which would share the
	// bus with a case, and its text is in bank B1, away from the record in B0.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	for (uint32_t k = 0; k < FRT_PERF_CASES; k++) {
		printf("frt_perf: case %lu ticks %lu\n", (unsigned long)k, (unsigned long)cpu_perf_ticks_get(&_counters[k]));
	}

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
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
