/**
 *    Name:         points.h
 *    Description:  What one CPU needs to work out a range of a mesh's points (#115): their screen points, their
 *                  depths and, lit, their colours. The master fills one for its own part and one for the slave's.
 *    Version:      0.2.0
 *    Created:      27-11-2026
 *    Modified:     21-12-2026 (0.2.0: what a point's outcode is told by, #928)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_POINTS_H_
#define _MIC3D_POINTS_H_

#include <stdbool.h>
#include <stdint.h>

#include <cpu/perf.h>
#include <gamemath/fix16.h>

#include "mic3d/types.h"

#include "render.h"

// Everything a range of points is worked out from, taken by the master from libmic3d's state when it fills the
// job, so both CPUs run the same code on the same values. The master's own job points at libmic3d's matrices; the
// slave's points at copies of them in the job (__points_job_own), so the slave reads none of libmic3d's state,
// which its cache can hold from before (the SH-2's cache has no snoop function, SH7604 hardware manual 8.5.2 and
// 8.5.3, p.227). The pools are where the results go: the same for both CPUs, each its own range of them.
typedef struct points_job {
	// The camera's matrix times the mesh's world matrix (render_mesh_xform).
	const fix16_mat43_t *view_matrix;
	// The light matrix turned into the mesh's space, and the colour matrix (light.c), when lit.
	const fix16_mat33_t *world_light_matrix;
	const fix16_mat33_t *color_matrix;
	// light.h's enabled_mask, when lit.
	uint32_t lights_enabled_mask;
	const fix16_vec3_t *points;
	const fix16_vec3_t *normals;
	screen_point_t *screen_points;
	depth_value_t *depth_values;
	rgb1555_t *colors;
	// The range: points first to first + count - 1 of the mesh.
	uint32_t first;
	uint32_t count;
	fix16_t screen_distance;
	fix16_t ortho_size;
	fix16_t depth_scale;
	fix16_t depth_offset;
	int32_t sort_scale;
	// What a point's outcode is told by (#928): half the screen, the last sort list, the near plane, and the slopes
	// of render.h's OUTCODE_OFF.
	int32_t clip_x;
	int32_t clip_y;
	int32_t sort_last;
	fix16_t near;
	fix16_t off_slope_x;
	fix16_t off_slope_y;
	camera_type_t camera_type;
	// The colours too: lighting on and a light on (__light_enabled).
	bool lit;
	// The slave's job only: the copies its matrices point to, and the counter its time goes to (slave.c).
	fix16_mat43_t view_matrix_copy;
	fix16_mat33_t world_light_matrix_copy;
	fix16_mat33_t color_matrix_copy;
	cpu_perf_t *perf;
} __aligned(16) points_job_t;

void __points_job_fill(points_job_t *job, uint32_t first, uint32_t count);
void __points_job_own(points_job_t *job);
void __points_xform(const points_job_t *job);

#endif /* !_MIC3D_POINTS_H_ */
