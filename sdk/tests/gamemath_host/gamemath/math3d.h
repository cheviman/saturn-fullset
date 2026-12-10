/**
 *    Name:         math3d.h
 *    Description:  What libsgl's perspective.c takes from gamemath's math3d.h, for building it on the PC
 *                  (sgl_list.py with --cc, #576)
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *                  09-12-2026 (0.2.0: math3d_view_point_project and xform_t, for libmic3d's model_draw.c, #586)
 *    Author:       Sebastian Toyos
 *
 *    gamemath's math3d.h takes the SH-2's headers. This folder stands first on the PC's include path, so
 *    <gamemath/math3d.h> is this file there: the view distance's two functions, declared as gamemath declares
 *    them, and gamemath's own math3d_view.c compiled as it is (plain C). The rule is gamemath's header's.
 */

#ifndef GAMEMATH_HOST_MATH3D_H
#define GAMEMATH_HOST_MATH3D_H

#include <stdint.h>

#include <gamemath/fix16/fix16_trig_trunc.h>

#define MATH3D_VIEW_DISTANCE_MAX ((fix16_t)0x7FFFFFFF)

fix16_t math3d_view_distance_tan_calc(int16_t screen_width, fix16_t tan_half);
fix16_t math3d_view_distance_fov_calc(int16_t screen_width, angle_t fov_angle, uint32_t step_shift);

/* The perspective's division and products (#507), which libmic3d's model_draw.c calls (#586): gamemath's xform_t, with
 * int16_vec2_t's two coordinates, and the function as gamemath declares it. gamemath_host.c has its body, with
 * the SH-2's divider as C's. */
#include <gamemath/fix16/fix16_mat43.h>

typedef struct int16_vec2 {
	int16_t x;
	int16_t y;
} int16_vec2_t;

typedef struct xform {
	int16_vec2_t screen_point;
	fix16_t depth_value;
} xform_t;

void math3d_view_point_project(fix16_t view_distance, const fix16_vec3_t *view_point, xform_t *result);

#endif /* !GAMEMATH_HOST_MATH3D_H */
