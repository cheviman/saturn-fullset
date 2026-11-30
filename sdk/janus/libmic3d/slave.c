/**
 *    Name:         slave.c
 *    Description:  libmic3d on both SH-2 (#115): render_cpus_set, the slave's half of a mesh's points, posted and
 *                  waited for as a job of Janus's job system (cpu/job.h, #49), and the slave's time for its part of
 *                  a frame.
 *    Version:      0.2.0
 *    Created:      27-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <cpu/cache.h>
#include <cpu/divu.h>
#include <cpu/job.h>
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
// DVCR's OVFIE (10.2.6, p.289): cpu_divu_ovfi_set turns this CPU's DIVU overflow interrupt on with its handler, and
// the slave's start (cpu_dual's _slave_init, __cpu_divu_init) leaves it off.
#define DIVU_DVCR_OVFIE		0x02

// A shared longword's cache-through address (A31-A29 = 001, SH7604 hardware manual 8.3, table 8.2, p.216).
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

// The slave's job: the master fills it while the slave is idle. It is the argument of the job posted: the job
// system has the slave purge its lines before it reads them, since its cache can hold them from the last job.
static points_job_t _job;
// The job posted for the mesh being drawn.
static cpu_job_id_t _job_id = CPU_JOB_NONE;

static cpu_perf_t _slave_perfs[SLAVE_PERF_COUNTERS];
// Which of _slave_perfs takes this frame's jobs: the master's only.
static uint32_t _slave_perf_index;

// The slave's DIVU overflowed in its last job: written by the slave's handler, read by the master after the job.
static uint32_t _slave_overflow;

static void _slave_points(void *arg);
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

	// The slave's part of a mesh is a job only the slave may run, so the job system shares the slave between
	// libmic3d and the program (#49): started here unless the program already has, and left as it is afterwards.
	// The slave must be among the job system's workers (cpu_jobs_workers_set) while a mesh is drawn split.
	if (cpus == RENDER_CPUS_SPLIT && !cpu_jobs_started()) {
		cpu_jobs_init();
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

	// What the slave writes is purged from the master's cache by render.c, which knows the mesh's pools: no out.
	const cpu_job_t job = {
		.run = _slave_points,
		.arg = &_job,
		.arg_size = sizeof(_job),
		.out = NULL,
		.out_size = 0,
		.dsp = NULL,
		.where = CPU_JOB_SLAVE
	};

	// The job system's table holds the program's jobs too: when it is full they are done first.
	while ((_job_id = cpu_jobs_post(&job)) == CPU_JOB_NONE) {
		cpu_jobs_wait();
	}
}

void
__slave_job_wait(void)
{
	cpu_jobs_job_wait(_job_id);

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

// The slave's half of a mesh's points: what the job system runs on the slave, after purging the job's lines.
static void
_slave_points(void *arg)
{
	const points_job_t * const job = arg;

	// The slave's counter and its DIVU overflow handler, set again whenever cpu_dual has started the slave again
	// (after a clock change, #238), which a flag in work RAM, retained, wouldn't see: each interrupt is off then.
	// Each by its own bit: the job system turns the FRT's on too when its own counters are (cpu/job.h).
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	if ((cpu_ioregs->tier & FRT_TIER_OVIE) == 0) {
		cpu_perf_init();
	}
	if ((cpu_ioregs->dvcr & DIVU_DVCR_OVFIE) == 0) {
		cpu_divu_ovfi_set(_slave_divu_ovfi_handler);
	}

	cpu_perf_t * const perf = job->perf;

	cpu_perf_start(perf);

	// The program's points and normals: the master, or a DMA, may have changed them since this CPU last read
	// them (the SH-2's cache has no snoop function, 8.5.2 and 8.5.3, p.227).
	cpu_cache_area_purge((void *)&job->points[job->first], job->count * sizeof(fix16_vec3_t));

	if (job->lit) {
		cpu_cache_area_purge((void *)&job->normals[job->first], job->count * sizeof(fix16_vec3_t));
	}

	__points_xform(job);

	cpu_perf_stop(perf);
}

static void
_slave_divu_ovfi_handler(void)
{
	*THROUGH(&_slave_overflow) = 1;
}
