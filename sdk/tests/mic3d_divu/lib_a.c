/**
 *    Name:         lib_a.c
 *    Description:  sdk/tests/mic3d_divu's overlay DIVUA (#1168): a split frame with its copy of libmic3d, the first of the two,
 *                  the frame with points on the camera's plane that must not stop (#1192), and what its divisions that
 *                  overflow give (#1198).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/cache.h>
#include <cpu/job.h>

#include "divu_test.h"
#include "frame.h"

// A point on each side of the eye's axis on the camera's plane, and one the least in front of it.
static const fix16_vec3_t _on_plane[3] = {
	FIX16_VEC3_INITIALIZER(3, -1, 0), FIX16_VEC3_INITIALIZER(-3, -1, 0),
	{ .x = FIX16(3), .y = FIX16(-1), .z = -1 }
};

// The slave's values, written by its job and read through the cache-through partition.
static uint32_t _slave_values[DIVU_VALUES];

void
diva_saturation(uint32_t values[DIVU_VALUES])
{
	xform_t xforms[3];

	render_points_xform(&_world, _on_plane, xforms, 3);

	for (uint32_t i = 0; i < 3; i++) {
		values[2 * i] = (uint32_t)xforms[i].depth_value;
		values[(2 * i) + 1] = (uint32_t)(int32_t)xforms[i].screen_point.x;
	}

	// Quotients of 131068 and -131068, past fix16's 32767; volatile so the DIVU divides them, not the compiler.
	volatile fix16_t dividend = FIX16(32767);
	volatile fix16_t divisor = FIX16(0.25);

	values[6] = (uint32_t)fix16_div(dividend, divisor);
	values[7] = (uint32_t)fix16_div(-dividend, divisor);
}

static void
_saturation_run(void *arg)
{
	(void)arg;

	// libmic3d's state, which the master wrote since this CPU last read it
	cpu_cache_purge();

	uint32_t values[DIVU_VALUES];

	diva_saturation(values);

	for (uint32_t i = 0; i < DIVU_VALUES; i++) {
		*(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_slave_values[i]) = values[i];
	}
}

void
diva_saturation_slave(uint32_t values[DIVU_VALUES])
{
	const cpu_job_t job = {
		.run = _saturation_run,
		.where = CPU_JOB_SLAVE
	};

	cpu_jobs_job_wait(cpu_jobs_post(&job));

	for (uint32_t i = 0; i < DIVU_VALUES; i++) {
		values[i] = *(volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_slave_values[i]);
	}
}

uint32_t
diva_plane(workarea_mic3d_t *workarea, bool plane)
{
	_points = plane ? _plane_points : _front;
	(void)_frame_draw(workarea);
	_points = _front;

	return render_cmdt_count_get();
}

uint32_t
diva_draw(workarea_mic3d_t *workarea)
{
	return _frame_draw(workarea);
}
