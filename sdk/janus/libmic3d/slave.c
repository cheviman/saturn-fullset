/**
 *    Name:         slave.c
 *    Description:  libmic3d on both SH-2 (#115): render_cpus_set, the slave's half of a mesh's points, posted and
 *                  waited for through Janus's cpu_dual, and the slave's time for its part of a frame.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <cpu/cache.h>
#include <cpu/divu.h>
#include <cpu/dual.h>
#include <cpu/perf.h>
#include <cpu/registers.h>

#include "internal.h"

// The slave's counters: one takes this frame's jobs while the other holds the last frame's, which
// render_slave_perf_get gives; render_end swaps them. Every access to a cpu_perf_t goes through the cache-through
// partition (cpu/perf.h), so the master reads and clears what the slave counted.
#define SLAVE_PERF_COUNTERS	2

// TIER's OVIE (SH7604 hardware manual 11.2.4, p.300): cpu_perf_init turns this CPU's FRT overflow interrupt on to
// count its wraps, and cpu_frt_init, which cpu_dual's start of the slave runs, turns it off.
#define FRT_TIER_OVIE		0x02

// A shared longword's cache-through address (A31-A29 = 001, SH7604 hardware manual 8.3, table 8.2, p.216).
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

// The slave's job: the master fills it while the slave is idle, the slave reads it after the notify, having purged
// its lines first, since its cache can hold them from the last job.
static points_job_t _job;

static cpu_perf_t _slave_perfs[SLAVE_PERF_COUNTERS];
// Which of _slave_perfs takes this frame's jobs: the master's only.
static uint32_t _slave_perf_index;

// The slave's DIVU overflowed in its last job: written by the slave's handler, read by the master after the job.
static uint32_t _slave_overflow;

static void _slave_entry(void);
static void _slave_divu_ovfi_handler(void);

void
render_cpus_set(render_cpus_t cpus)
{
	render_t * const render = __state.render;

	// Nothing to do when it doesn't change, and nothing of the frame is cleared when it does (the slave's counters
	// are render_end's), so a program can split only its big meshes, mesh by mesh: on the native the hand-off
	// costs about the work of 9 lit points or 16 unlit ones (docs/decisions.md).
	if (cpus == render->cpus) {
		return;
	}

	render->cpus = cpus;

	if (cpus == RENDER_CPUS_SPLIT) {
		// The slave's entry is libmic3d's from here on: cpu_dual has one, and #49's job system is what will
		// share the slave between libmic3d and the program.
		cpu_dual_slave_set(_slave_entry);
	} else {
		cpu_dual_slave_clear();
	}
}

const cpu_perf_t *
render_slave_perf_get(void)
{
	return &_slave_perfs[_slave_perf_index ^ 1];
}

points_job_t *
__slave_job_get(void)
{
	return &_job;
}

void
__slave_job_post(void)
{
	_job.perf = &_slave_perfs[_slave_perf_index];

	// The job is in memory before the notify: the cache is write-through and the CPU waits until a write is done
	// on the internal bus (8.4.2, p.219), and the notify is a write after it.
	cpu_dual_slave_notify();
}

void
__slave_job_wait(void)
{
	cpu_dual_notification_wait();

	// A DIVU overflow on the slave stops the program as the master's does (render.c's handler), from the master,
	// which owns the screen.
	assert(*THROUGH(&_slave_overflow) == 0);
}

void
__slave_frame_end(void)
{
	// Every job of the frame was waited for, so the slave is idle and its counter is the frame's.
	_slave_perf_index ^= 1;

	cpu_perf_clear(&_slave_perfs[_slave_perf_index]);
}

static void
_slave_entry(void)
{
	// The slave's counter and its DIVU overflow handler, set again whenever cpu_dual has started the slave again
	// (after a clock change, #238), which a flag in work RAM, retained, wouldn't see: the FRT's overflow
	// interrupt is off then.
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if ((cpu_ioregs->tier & FRT_TIER_OVIE) == 0) {
		cpu_perf_init();
		cpu_divu_ovfi_set(_slave_divu_ovfi_handler);
	}

	// The job's lines first: this CPU's cache can hold them from the last job (the SH-2's cache has no snoop
	// function, 8.5.2 and 8.5.3, p.227; an associative purge clears one line, 8.4.7, p.224).
	cpu_cache_area_purge(&_job, sizeof(_job));

	cpu_perf_t * const perf = _job.perf;

	cpu_perf_start(perf);

	// The program's points and normals: the master, or a DMA, may have changed them since this CPU last read
	// them.
	cpu_cache_area_purge((void *)&_job.points[_job.first], _job.count * sizeof(fix16_vec3_t));

	if (_job.lit) {
		cpu_cache_area_purge((void *)&_job.normals[_job.first], _job.count * sizeof(fix16_vec3_t));
	}

	__points_xform(&_job);

	cpu_perf_stop(perf);

	// What the slave wrote is in memory before the notify, as the master's job was (8.4.2, p.219).
	cpu_dual_master_notify();
}

static void
_slave_divu_ovfi_handler(void)
{
	*THROUGH(&_slave_overflow) = 1;
}
