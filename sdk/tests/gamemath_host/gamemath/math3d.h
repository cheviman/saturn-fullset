/**
 *    Name:         math3d.h
 *    Description:  What libsgl's perspective.c takes from gamemath's math3d.h, for building it on the PC
 *                  (sgl_list.py with --cc, #576)
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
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

#endif /* !GAMEMATH_HOST_MATH3D_H */
