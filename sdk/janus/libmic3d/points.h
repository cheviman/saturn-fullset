/**
 *    Name:         points.h
 *    Description:  What one CPU needs to work out a range of a mesh's points (#115): their screen points, their
 *                  depths and, lit, their colours. The master keeps one for its own part and one for the slave's.
 *                  With it, a point times a matrix's row, which the cull's test takes too.
 *    Version:      0.3.0
 *    Created:      27-11-2026
 *    Modified:     24-12-2026 (0.3.0: a job keeps its settings from a mesh to the next, #698; the row helper's here)
 *                  21-12-2026 (0.2.0: what a point's outcode is told by, #928)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_POINTS_H_
#define _MIC3D_POINTS_H_

#include <stdbool.h>
#include <stddef.h>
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
	// What a point's outcode is told by (#928): what shows of the screen (#1016), as what takes its first dot to 0 and
	// its last one then; half the screen, the last sort list, the near plane, and the slopes of render.h's OUTCODE_OFF.
	int32_t shown_x;
	int32_t shown_y;
	int32_t shown_width;
	int32_t shown_height;
	// It isn't the whole screen.
	bool windowed;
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

// modes is the mesh's FACES_* (slave.h).
void __points_job_fill(points_job_t *job, uint32_t modes, uint32_t first, uint32_t count);
// After the projection, the depths, the sort lists or the camera's type change. With the DIVU.
void __points_settings_update(void);
void __points_job_own(points_job_t *job);
void __points_xform(const points_job_t *job);

/* A point times row number at of a matrix's rotation, plus its translation:
 * fix16_vec3_dot's, the 64-bit sum of three products floored by 2^16. row is at
 * the matrix's row at, and is left at row next; point is left at the next
 * point, or at the same one when again. The multiplier is still at the last
 * product after its MAC.L, and STS MACH waits for it (SH7604 hardware manual,
 * section 7), so the pointers are moved meanwhile. What it reads is named, so
 * the compiler keeps the stores to it before */
static inline fix16_t __always_inline
__row_point_transform(const fix16_t **row, const fix16_t **point, int32_t at,
    int32_t next, bool again)
{
    fix16_t translation;
    uint32_t mach;
    fix16_t out;

    __declare_asm("\tclrmac\n"
                  "\tmac.l @%[row]+, @%[point]+\n"
                  "\tmac.l @%[row]+, @%[point]+\n"
                  "\tmac.l @%[row]+, @%[point]+\n"
                  "\tmov.l @(%O[offset],%[row]), %[translation]\n"
                  /* No instruction for a step of none */
                  "\t.if %O[row_step]\n"
                  "\tadd %[row_step], %[row]\n"
                  "\t.endif\n"
                  "\t.if %O[point_step]\n"
                  "\tadd %[point_step], %[point]\n"
                  "\t.endif\n"
                  "\tsts mach, %[mach]\n"
                  "\tsts macl, %[out]\n"
                  "\txtrct %[mach], %[out]\n"
                  "\tadd %[translation], %[out]\n"
                  /* Output */
                  : [row] "+r" (*row),
                    [point] "+r" (*point),
                    [translation] "=&r" (translation),
                    [mach] "=&r" (mach),
                    [out] "=&r" (out)
                  /* Input: from the end of row at to the translation's
                   * component at, and to row next */
                  : [offset] "i" (offsetof(fix16_mat43_t, translation) +
                        (at * sizeof(fix16_t)) -
                        ((at + 1) * sizeof(fix16_vec3_t))),
                    [row_step] "i" ((next - at - 1) *
                        (int32_t)sizeof(fix16_vec3_t)),
                    [point_step] "i" (again
                        ? -(int32_t)sizeof(fix16_vec3_t) : 0),
                    "m" (*(const fix16_vec3_t *)*row),
                    "m" (*(const fix16_vec3_t *)*point),
                    "m" (*(*row + ((offsetof(fix16_mat43_t, translation) -
                        (at * sizeof(fix16_vec3_t))) / sizeof(fix16_t)) + at))
                  : "mach", "macl");

    return out;
}

#endif /* !_MIC3D_POINTS_H_ */
