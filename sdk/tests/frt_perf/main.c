/**
 *    Name:         main.c
 *    Description:  The FRT counters' test disc (#114): runs the calibrated loops on each SH-2 and writes the ticks
 *                  and conversions to VDP2 VRAM, which sdk/tests/frt_perf.py reads.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "frt_perf_test.h"

// The loops in loops.sx, called with the iteration count in R4.
void frt_perf_loop_nops(uint32_t iterations);
void frt_perf_loop_branches(uint32_t iterations);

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
	CASE(7), CASE(8), CASE(9), CASE(10), CASE(11), CASE(12)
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
	} else {
		frt_perf_loop_branches(c->iterations);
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

	while (true) {
	}
}
