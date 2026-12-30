/**
 *    Name:         zone_cost.c
 *    Description:  What the profiling zones cost on a console, and whether the FRT gives their lengths (#712). On the
 *                  master, on the slave alone and on both at once: a long word written to CS0, where a zone's start
 *                  and end go (<sys/profile.h>); an empty zone, its start and its end; and profile_zones' three
 *                  zones, timed by that SH-2's own FRT beside the cycles the SH7604 manual's table gives them.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     30-12-2026 (0.1.1: the control never counts a loop a tick shorter as a cost)
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#include <sys/profile.h>

#include "../profile_zones/profile_zones_test.h"

#ifndef CONTROL
#define CONTROL			0
#endif

// sdk/tests/frt_perf/loops.sx's loops and zone_cost_loops.sx's.
void frt_perf_loop_nops(uint32_t iterations);
void frt_perf_loop_branches(uint32_t iterations);
void zone_cost_writes(uint32_t iterations, uint32_t address);
void zone_cost_nops(uint32_t iterations, uint32_t address);

#define ALL_MASKED		15
#define WRITE_ITERATIONS	1000
#define WRITES_AN_ITERATION	8
#define ZONE_REPEATS		256
#define ZONE_LOOP_ITERATIONS	8
// An iteration's cycles by the SH7604 hardware manual's instruction table: DT, five NOPs and a taken BF/S with its
// slot's; DT, two BRAs of 2 with their slots' NOPs and the BF/S (frt_perf, #114).
#define NOPS_CYCLES		8
#define BRANCHES_CYCLES		10
#define TOLERANCE_PARTS		100
#define SLAVE_SETTLE		PROFILE_ZONES_SLAVE_SETTLE_ITERATIONS
#define SPIN_ITERATIONS		200
#define PASSES			2

typedef struct cost {
	uint32_t write_hundredths;	// of a cycle, one long word
	uint32_t zone_hundredths;	// a start and an end
	uint32_t zone_cycles[PROFILE_ZONES_COUNT];
} cost_t;

static cost_t _costs[3] __uncached;
static cost_t _slave_cost __uncached;
static volatile bool _slave_done __uncached;

static const uint32_t _tables[PROFILE_ZONES_COUNT] = {
	PROFILE_ZONES_0_ITERATIONS * NOPS_CYCLES,
	PROFILE_ZONES_1_ITERATIONS * BRANCHES_CYCLES,
	PROFILE_ZONES_2_ITERATIONS * NOPS_CYCLES
};

static uint32_t
_cycles_get(void)
{
	return (uint32_t)cpu_frt_count_get() * PROBE_TICK_CYCLES;
}

static uint32_t
_writes_time(uint32_t address)
{
	cpu_frt_count_set(0);
#if CONTROL
	// The control: no write in the loop that times them
	zone_cost_nops(WRITE_ITERATIONS, address);
#else
	zone_cost_writes(WRITE_ITERATIONS, address);
#endif

	return _cycles_get();
}

static uint32_t
_nops_time(uint32_t address)
{
	cpu_frt_count_set(0);
	zone_cost_nops(WRITE_ITERATIONS, address);

	return _cycles_get();
}

static uint32_t
_zones_time(void)
{
	cpu_frt_count_set(0);
	for (uint32_t i = 0; i < ZONE_REPEATS; i++) {
		PROFILE_BEGIN("short");
		frt_perf_loop_nops(ZONE_LOOP_ITERATIONS);
		PROFILE_END("short");
	}

	return _cycles_get();
}

static uint32_t
_bare_time(void)
{
	cpu_frt_count_set(0);
	for (uint32_t i = 0; i < ZONE_REPEATS; i++) {
		frt_perf_loop_nops(ZONE_LOOP_ITERATIONS);
	}

	return _cycles_get();
}

// Everything of one SH-2, twice: the first pass brings the code into the cache and is written over.
static void
_measure(cost_t *cost)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(ALL_MASKED);
	cpu_frt_init(PROBE_FRT_DIV);
	for (uint32_t pass = 0; pass < PASSES; pass++) {
		const uint32_t writes = _writes_time(PROFILE_BEGIN_ADDR);
		const uint32_t nops = _nops_time(PROFILE_BEGIN_ADDR);
		const uint32_t count = WRITE_ITERATIONS * WRITES_AN_ITERATION;

		// Less the NOPs' loop, plus the cycle a NOP takes. The control's two loops are one, and the first may read a
		// tick less than the second: that is no cost, not a negative one
		cost->write_hundredths = (((writes > nops) ? ((writes - nops) * 100) : 0) / count) + 100;

		const uint32_t zones = _zones_time();
		const uint32_t bare = _bare_time();

		cost->zone_hundredths = ((zones - bare) * 100) / ZONE_REPEATS;

		cpu_frt_count_set(0);
		PROFILE_BEGIN(PROFILE_ZONES_0_NAME);
		frt_perf_loop_nops(PROFILE_ZONES_0_ITERATIONS);
		PROFILE_END(PROFILE_ZONES_0_NAME);
		cost->zone_cycles[0] = _cycles_get();

		cpu_frt_count_set(0);
		PROFILE_BEGIN(PROFILE_ZONES_1_NAME);
		frt_perf_loop_branches(PROFILE_ZONES_1_ITERATIONS);
		PROFILE_END(PROFILE_ZONES_1_NAME);
		cost->zone_cycles[1] = _cycles_get();

		cpu_frt_count_set(0);
		PROFILE_BEGIN(PROFILE_ZONES_2_NAME);
		frt_perf_loop_nops(PROFILE_ZONES_2_ITERATIONS);
		PROFILE_END(PROFILE_ZONES_2_NAME);
		cost->zone_cycles[2] = _cycles_get();
	}
	cpu_intc_mask_set(mask);
}

static void
_slave_entry(void)
{
	frt_perf_loop_nops(SLAVE_SETTLE);
	_measure(&_slave_cost);
	_slave_done = true;
}

// The master waits in its cache, off the bus the slave is timed on.
static void
_slave_wait(void)
{
	while (!_slave_done) {
		frt_perf_loop_nops(SPIN_ITERATIONS);
	}
}

static bool
_cost_show(const char *name, const cost_t *cost)
{
	bool near = true;

	probe_line("%s: a write %lu.%02lu, a zone %lu.%02lu", name, cost->write_hundredths / 100,
	    cost->write_hundredths % 100, cost->zone_hundredths / 100, cost->zone_hundredths % 100);
	probe_line(" %lu %lu %lu", cost->zone_cycles[0], cost->zone_cycles[1], cost->zone_cycles[2]);
	for (uint32_t i = 0; i < PROFILE_ZONES_COUNT; i++) {
		const uint32_t less = _tables[i] - (_tables[i] / TOLERANCE_PARTS);
		const uint32_t more = _tables[i] + (_tables[i] / TOLERANCE_PARTS);

		near = near && (cost->zone_cycles[i] >= less) && (cost->zone_cycles[i] <= more);
	}

	return near;
}

int
main(void)
{
	probe_begin("zone_cost 0.1.0 (#712)");
	probe_line("cycles: a write to CS0, an empty zone,");
	probe_line("then 3 zones, by the manual's table:");
	probe_line(" %lu %lu %lu", _tables[0], _tables[1], _tables[2]);
	probe_show();

	cpu_dual_slave_set(_slave_entry);

	_measure(&_costs[0]);

	_slave_done = false;
	cpu_dual_slave_notify();
	_slave_wait();
	_costs[1] = _slave_cost;

	_slave_done = false;
	cpu_dual_slave_notify();
	_measure(&_costs[2]);
	_slave_wait();

	bool near = _cost_show("master alone", &_costs[0]);

	near = _cost_show("slave alone", &_costs[1]) && near;
	(void)_cost_show("master, both", &_costs[2]);
	(void)_cost_show("slave, both", &_slave_cost);
	probe_end(near && (_costs[0].write_hundredths > 100) && (_costs[1].write_hundredths > 100));
}

void
user_init(void)
{
	probe_video_init();
}
