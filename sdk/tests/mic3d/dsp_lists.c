/**
 *    Name:         dsp_lists.c
 *    Description:  What dsp_lists.py links into each mic3d disc (#701): it turns libmic3d's points on the SCU DSP on
 *                  before main, and each mesh the DSP does is done again by the SH-2 in memory of its own and compared,
 *                  every frame the disc draws.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <scu/dsp.h>
#include <scu/map.h>

#include "mic3d/points_dsp.h"
#include "points_dsp.h"

// dsp_lists.py compiles points_dsp.c with its entry point under this name, and this file's takes its place.
bool __points_dsp_real_xform(const points_job_t *job);

// Data RAM 3's last words, which points_dsp.dsp doesn't use and the emulator dumps (scu-dsp-data.bin): the meshes the
// DSP did and those that aren't the SH-2's, in the order dsp_lists.py reads them.
#define COUNTS_ADDRESS		((DSP_RAM_PAGE_3 << 6) + 62)

static screen_point_t _screen_points[CONFIG_MIC3D_POINTS_COUNT];
static depth_value_t _depth_values[CONFIG_MIC3D_POINTS_COUNT];

static uint32_t _meshes;
static uint32_t _different;

__attribute__((constructor)) static void
_dsp_on(void)
{
	render_points_dsp_min_set(1);
	render_points_dsp_set(true);
}

bool
__points_dsp_xform(const points_job_t *job)
{
	if (!__points_dsp_real_xform(job)) {
		return false;
	}

	points_job_t own = *job;

	own.screen_points = _screen_points;
	own.depth_values = _depth_values;
	__points_xform(&own);

	const uint32_t first = job->first;

	_meshes++;
	if ((memcmp(&job->screen_points[first], &_screen_points[first], job->count * sizeof(_screen_points[0])) != 0) ||
	    (memcmp(&job->depth_values[first], &_depth_values[first], job->count * sizeof(_depth_values[0])) != 0)) {
		_different++;
	}

	scu_dsp_program_end_wait();
	MEMORY_WRITE(32, SCU(PDA), COUNTS_ADDRESS);
	MEMORY_WRITE(32, SCU(PDD), _meshes);
	MEMORY_WRITE(32, SCU(PDD), _different);

	return true;
}
