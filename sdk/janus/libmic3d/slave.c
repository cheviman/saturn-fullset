/**
 *    Name:         slave.c
 *    Description:  libmic3d on both SH-2 (#115): render_cpus_set, the slave's half of a mesh's points and then its
 *                  last faces (#871), posted and waited for as a job of Janus's job system (cpu/job.h, #49), and
 *                  the slave's time for its part of a frame.
 *    Version:      0.4.3
 *    Created:      27-11-2026
 *    Modified:     29-12-2026 (0.4.3: only where the program raised the DIVU's level, #1198);
 *                  29-12-2026 (0.4.2: each copy sets its own DIVU handler on the slave, #1168);
 *                  29-12-2026 (0.4.1: its calls stop while a list is posted, #1140);
 *                  28-12-2026 (0.4.0: what batch.c's job takes from the split's, #1125);
 *                  24-12-2026 (0.3.2: records for faces in pieces, #1014);
 *                  24-12-2026 (0.3.1: the wait for the slave's points is counted as wait, #1003);
 *                  17-12-2026 (0.3.0: the slave's faces, #871)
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

// A shared longword's cache-through address (A31-A29 = 001, SH7604 hardware manual 8.3, table 8.2, p.216).
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

// The slave's job: the master fills it while the slave is idle. It is the argument of the job posted: the job
// system has the slave purge its lines before it reads them, since its cache can hold them from the last job.
static slave_job_t _job;

// The slave's faces (#871): its own pipeline, and the faces it leaves for the master, with their count, written
// by the slave and read by the master after the job (the count through the cache, the faces after a purge).
static pipeline_t _pipeline;
static split_face_t _faces[CONFIG_MIC3D_SPLIT_RECORDS_COUNT];
static uint32_t _faces_count;

// The two CPUs' points of a mesh whose faces are split, each done: set by the one, read by the other, through the
// cache. The master clears both before it posts the job, which no CPU then runs.
static uint32_t _points_done;
static uint32_t _faces_go;
// The job posted for the mesh being drawn.
static cpu_job_id_t _job_id = CPU_JOB_NONE;

static cpu_perf_t _slave_perfs[SLAVE_PERF_COUNTERS];
// Which of _slave_perfs takes this frame's jobs: the master's only.
static uint32_t _slave_perf_index;

// The slave's DIVU overflowed in its last job: written by the slave's handler, read by the master after the job.
static uint32_t _slave_overflow;

static void _slave_mesh(void *arg);
static void _slave_divu_ovfi_handler(void);

void
render_cpus_set(render_cpus_t cpus)
{
	POSTED_CHECK();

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
	POSTED_CHECK();

	return &_slave_perfs[_slave_perf_index ^ 1];
}

slave_job_t *
__slave_job_get(void)
{
	return &_job;
}

void
__slave_job_post(void)
{
	_job.points.perf = &_slave_perfs[_slave_perf_index];

	*THROUGH(&_points_done) = 0;
	*THROUGH(&_faces_go) = 0;

	// What the slave writes is purged from the master's cache by render.c, which knows the mesh's pools, and by
	// __slave_faces_get: no out.
	__slave_run_post(_slave_mesh, &_job, sizeof(_job));
}

void
__slave_run_post(cpu_job_run_t run, void *arg, uint32_t arg_size)
{
	const cpu_job_t job = {
		.run = run,
		.arg = arg,
		.arg_size = arg_size,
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
__slave_faces_go(void)
{
	*THROUGH(&_faces_go) = 1;
}

void
__slave_points_wait(void)
{
	if (*THROUGH(&_points_done) != 0) {
		return;
	}

	// The job goes on to its faces, so the job system doesn't see this wait and is told of it (#1003)
	cpu_jobs_wait_begin();

	while (*THROUGH(&_points_done) == 0) {
	}

	cpu_jobs_wait_end();
}

const split_face_t *
__slave_faces_get(uint32_t *count)
{
	*count = *THROUGH(&_faces_count);

	// This CPU's cache can hold lines of them from an earlier mesh (8.5.2 and 8.5.3, p.227).
	cpu_cache_area_purge(_faces, *count * sizeof(split_face_t));

	return _faces;
}

void
__slave_frame_end(void)
{
	// Every job of the frame was waited for, so the slave is idle and its counter is the frame's.
	_slave_perf_index ^= 1;

	cpu_perf_clear(&_slave_perfs[_slave_perf_index]);
}

// The slave's half of a mesh's points, then its faces: what the job system runs on the slave, after purging the
// job's lines.
static void
_slave_mesh(void *arg)
{
	const slave_job_t * const mesh_job = arg;
	const points_job_t * const job = &mesh_job->points;

	__slave_job_start();

	cpu_perf_t * const perf = job->perf;

	cpu_perf_start(perf);

	// The program's points and normals: the master, or a DMA, may have changed them since this CPU last read
	// them (the SH-2's cache has no snoop function, 8.5.2 and 8.5.3, p.227).
	cpu_cache_area_purge((void *)&job->points[job->first], job->count * sizeof(fix16_vec3_t));

	if (job->lit) {
		cpu_cache_area_purge((void *)&job->normals[job->first], job->count * sizeof(fix16_vec3_t));
	}

	__points_xform(job);

	if (mesh_job->faces_count != 0) {
		*THROUGH(&_points_done) = 1;

		while (*THROUGH(&_faces_go) == 0) {
		}

		// The faces read libmic3d's state for the mesh (the matrices, the lights, the settings) and every point,
		// all of which the master wrote since this CPU last read them; what the slave's cache holds of them is
		// purged, all of it, since they are spread over libmic3d's memory and the program's (8.5.2 and 8.5.3,
		// p.227). The master's writes are in memory: the cache writes through (8.4.2, p.219).
		cpu_cache_purge();

		*THROUGH(&_faces_count) = __faces_split_xform(mesh_job, &_pipeline, _faces,
			CONFIG_MIC3D_SPLIT_RECORDS_COUNT);
	}

	cpu_perf_stop(perf);
}

// The slave's counters and its DIVU's handler, at the start of a job of libmic3d's.
void
__slave_job_start(void)
{
	// The slave's counter is set again whenever cpu_dual has started the slave again (after a clock change, #238),
	// which a flag in work RAM, retained, wouldn't see: its interrupt is off then. The job system starts the FRT's
	// counting too when its own counters are on (cpu/job.h), and a cpu_perf interval of the program's on the slave
	// keeps its wraps (#415), so it is asked about first.
	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}

	// Only where the program raised the slave's DIVU level (#1198): at 0 the handler would never run, and OVFIE
	// alone would leave an overflowed quotient unsaturated (SH7604 10.3.3, p.293). Then at every job (#1168): a
	// program can hold two copies of libmic3d (#1155), and the slave has one handler, so one that is on may be the
	// other copy's, whose flag this one never reads, or lie in a region another overlay has been loaded over. No
	// division is running here: a job's start is between the slave's jobs.
	if (cpu_divu_interrupt_priority_get() != 0) {
		cpu_divu_ovfi_set(_slave_divu_ovfi_handler);
	}
}

cpu_perf_t *
__slave_perf_get(void)
{
	// The slave asks before its purge, and the master has changed it since the last frame
	return &_slave_perfs[*THROUGH(&_slave_perf_index)];
}

split_face_t *
__slave_records_get(void)
{
	return _faces;
}

pipeline_t *
__slave_pipeline_get(void)
{
	return &_pipeline;
}

static void
_slave_divu_ovfi_handler(void)
{
	*THROUGH(&_slave_overflow) = 1;
}
