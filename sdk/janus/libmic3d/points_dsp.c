/**
 *    Name:         points_dsp.c
 *    Description:  A mesh's points through its matrix on the SCU DSP (#701): the DSP's program (points_dsp.dsp) leaves
 *                  each point before the eye and its sort list in work RAM, 15 at a time, and the master divides,
 *                  projects and tells what is past something, as render.c's _points_project does. Nothing of it is
 *                  compiled without CONFIG_MIC3D_POINTS_DSP.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "points_dsp.h"

#if CONFIG_MIC3D_POINTS_DSP

#include <assert.h>

#include <cpu/cache.h>
#include <cpu/divu.h>
#include <scu/dsp.h>
#include <scu/map.h>

#include "internal.h"
#include "mic3d/points_dsp.h"

#include "points_dsp_program.h"

// points_dsp.dsp's block: its points, and the words it leaves.
#define BLOCK_POINTS		15
#define BLOCK_WORDS		64
#define BLOCK_LEFT		(BLOCK_WORDS - 1)
#define BLOCKS			((CONFIG_MIC3D_POINTS_COUNT + BLOCK_POINTS - 1) / BLOCK_POINTS)
// No count of blocks left: what the last word of a block holds until the DSP writes it.
#define BLOCK_WAITING		0

// The parameters, data RAM 3 from its start. RA0 and WA0 take an address in longwords.
#define PARAMS_RAM		(DSP_RAM_PAGE_3 << 6)
#define PARAMS			7
#define DSP_ADDRESS(p)		((uint32_t)(uintptr_t)(p) >> 2)

// High work RAM, cached addresses.
#define WRAM_H_START		0x06000000UL
#define WRAM_H_SIZE		0x00100000UL

#define WRAM_H_HAS(p)		(((uintptr_t)(p) - WRAM_H_START) < WRAM_H_SIZE)

#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

static uint32_t _blocks[BLOCKS][BLOCK_WORDS] __aligned(16);

static bool _on;
// The program is in the DSP: from the first mesh after render_points_dsp_set, as a clock change (vdp2_tvmd.c), which a
// program has at its start, leaves the SCU at its power-on.
static bool _loaded;
static uint32_t _min = CONFIG_MIC3D_POINTS_DSP_MIN;
static uint32_t _meshes;

static void _xform(const points_job_t *job);
static void _start(const points_job_t *job, uint32_t blocks);
static void _block_project(const points_job_t *job, const uint32_t *block, uint32_t first, uint32_t count,
	bool perspective);

void
render_points_dsp_set(bool on)
{
	// The DSP's DMA writes the blocks, which a program's own linker script can put elsewhere
	_on = on && WRAM_H_HAS(_blocks);
	_loaded = false;
}

void
render_points_dsp_min_set(uint32_t count)
{
	assert(count != 0);

	_min = count;
}

uint32_t
render_points_dsp_count_get(void)
{
	const uint32_t meshes = _meshes;

	_meshes = 0;

	return meshes;
}

// Every mesh asks here, most of them small: the work is in a function of its own, so a mesh that is left to the SH-2
// doesn't save its registers.
bool
__points_dsp_xform(const points_job_t *job)
{
	if (!_on || job->lit || (job->count < _min) || !WRAM_H_HAS(&job->points[job->first]) ||
	    !WRAM_H_HAS(job->view_matrix)) {
		return false;
	}

	_xform(job);

	return true;
}

static void __noinline
_xform(const points_job_t *job)
{
	const uint32_t blocks = (job->count + BLOCK_POINTS - 1) / BLOCK_POINTS;

	_start(job, blocks);
	_meshes++;

	uint32_t first = job->first;
	uint32_t left = job->count;

	for (uint32_t b = 0; b < blocks; b++) {
		const uint32_t count = (left < BLOCK_POINTS) ? left : BLOCK_POINTS;

		// The last word the DSP's DMA writes of a block
		while (*THROUGH(&_blocks[b][BLOCK_LEFT]) == BLOCK_WAITING) {
		}
		// This CPU's cache can hold the block of an earlier mesh: it has no snoop function (SH7604 hardware
		// manual 8.5.2 and 8.5.3, p.227).
		cpu_cache_area_purge(_blocks[b], sizeof(_blocks[b]));

		if (job->camera_type == CAMERA_TYPE_PERSPECTIVE) {
			_block_project(job, _blocks[b], first, count, true);
		} else {
			_block_project(job, _blocks[b], first, count, false);
		}
		first += count;
		left -= count;
	}
}

// The matrix, the points and the job are in memory: the cache writes through (8.4.2, p.219).
static void
_start(const points_job_t *job, uint32_t blocks)
{
	for (uint32_t b = 0; b < blocks; b++) {
		_blocks[b][BLOCK_LEFT] = BLOCK_WAITING;
	}

	// The mesh before was waited for by its last block, which the DSP leaves a few commands before its END
	scu_dsp_program_end_wait();

	if (!_loaded) {
		scu_dsp_program_load(points_dsp_program, POINTS_DSP_PROGRAM_WORDS);
		_loaded = true;
	}

	scu_dsp_program_pc_set(POINTS_DSP_PROGRAM_START);
	MEMORY_WRITE(32, SCU(PDA), PARAMS_RAM);
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(&job->points[job->first]));
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(_blocks));
	MEMORY_WRITE(32, SCU(PDD), blocks);
	MEMORY_WRITE(32, SCU(PDD), DSP_ADDRESS(job->view_matrix));
	MEMORY_WRITE(32, SCU(PDD), job->depth_scale);
	MEMORY_WRITE(32, SCU(PDD), job->sort_scale);
	MEMORY_WRITE(32, SCU(PDD), job->depth_offset);
	scu_dsp_program_start();
}

// _points_project (render.c) from the points before the eye. The divider's 39 cycles (SH7604 hardware manual 10.3,
// p.293) are the point before's work: each division starts a point ahead.
static inline void __always_inline
_block_project(const points_job_t *job, const uint32_t *block, uint32_t first, uint32_t count, bool perspective)
{
	const fix16_t *view_x = (const fix16_t *)&block[0];
	const fix16_t *view_y = (const fix16_t *)&block[BLOCK_POINTS];
	const fix16_t *view_z = (const fix16_t *)&block[2 * BLOCK_POINTS];
	const int32_t *lists = (const int32_t *)&block[3 * BLOCK_POINTS];

	screen_point_t *screen_point = &job->screen_points[first];
	depth_value_t *depth_value = &job->depth_values[first];

	const uint32_t clip_x = job->clip_x;
	const uint32_t clip_y = job->clip_y;
	const uint32_t clip_width = 2 * clip_x;
	const uint32_t clip_height = 2 * clip_y;
	const uint32_t sort_last = job->sort_last;

	uint32_t distance_high;
	uint32_t distance_low;

	cpu_divu_fix16_split(job->screen_distance, &distance_high, &distance_low);

	if (perspective) {
		cpu_divu_64_32_set(distance_high, distance_low, *view_z);
	}

	for (uint32_t left = count; left != 0; left--) {
		const fix16_t scale = perspective ? (fix16_t)cpu_divu_quotient_get() : job->ortho_size;

		view_z++;
		// Past the last point there is nothing to divide by: the word after a block's points may be 0
		if (perspective && (left != 1)) {
			cpu_divu_64_32_set(distance_high, distance_low, *view_z);
		}

		const fix16_t x = *view_x++;
		const fix16_t y = *view_y++;
		const int32_t list = *lists++ >> 16;

		const int32_t screen_x = fix16_high_mul(scale, x);
		const int32_t screen_y = fix16_high_mul(-scale, y);

		if (__builtin_expect((((uint32_t)screen_x + clip_x) <= clip_width) &&
		    (((uint32_t)screen_y + clip_y) <= clip_height) && ((uint32_t)list <= sort_last), 1)) {
			screen_point->raw = ((uint32_t)screen_x << 16) | (uint16_t)screen_y;
			depth_value->raw = (uint32_t)list << 16;
		} else {
			const fix16_vec3_t view_point = { x, y, view_z[-1] };

			__point_past(job, &view_point, screen_x, screen_y, list, screen_point, depth_value);
		}

		screen_point++;
		depth_value++;
	}
}

#endif /* CONFIG_MIC3D_POINTS_DSP */
