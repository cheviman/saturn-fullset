/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_MATH3D_H_
#define _JANUS_GAMEMATH_MATH3D_H_

/**
 * @file
 * @brief Declares types and functions for 3D math: look-at basis construction, view distance calculation, and
 * perspective or orthographic point transformation.
 */

#include <sys/cdefs.h>

#include <stdint.h>

#include <gamemath/angle.h>
#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/int16.h>

__BEGIN_DECLS

/// @addtogroup MATH
/// @defgroup MATH_3D 3D Math
/// @ingroup MATH
/// @{

/// @brief A look-at setup: the eye, the target, the up direction, and the three basis vectors built from them.
typedef struct {
    /// @brief The eye position, 16.16.
    const fix16_vec3_t *from;
    /// @brief The target position the eye looks at, 16.16.
    const fix16_vec3_t *to;
    /// @brief The up direction of the view.
    const fix16_vec3_t *up;

    /// @brief Output: the right basis vector of the look-at matrix.
    fix16_vec3_t *basis_right;
    /// @brief Output: the up basis vector of the look-at matrix.
    fix16_vec3_t *basis_up;
    /// @brief Output: the forward basis vector of the look-at matrix.
    fix16_vec3_t *basis_forward;
} lookat_t;

/// @brief A transformed point: its screen position and its depth.
typedef struct xform {
    /// @brief The screen position in dots.
    int16_vec2_t screen_point;
    /// @brief The depth, 16.16.
    fix16_t depth_value;
} xform_t;

// TODO: Not yet used
/// @brief An array of transformed points.
typedef struct xforms {
    /// @brief The screen positions in dots.
    int16_vec2_t* screen_points;
    /// @brief The depths, 16.16.
    fix16_t* depth_values;
    /// @brief How many points are in the arrays.
    uint32_t count;
} xforms_t;

/**
 * Builds the three basis vectors of a look-at matrix from the eye, target and up direction.
 *
 * @param lookat The eye position (from), target position (to), up direction, and the output basis vectors (right, up,
 * forward).
 *
 * ### Example
 * @code{.c}
 * fix16_vec3_t eye = FIX16_VEC3(0.0, 0.0, -10.0), target = FIX16_VEC3(0.0, 0.0, 0.0);
 * fix16_vec3_t world_up = FIX16_VEC3(0.0, 1.0, 0.0), right, up, forward;
 * lookat_t lookat = { .from = &eye, .to = &target, .up = &world_up,
 * 	.basis_right = &right, .basis_up = &up, .basis_forward = &forward };
 * math3d_lookat(&lookat);
 * @endcode
 */
extern void math3d_lookat(const lookat_t *lookat);

/// @brief The distance from the eye to the screen for a horizontal field of view: half the width over the tangent of
/// half the angle, (w / 2) / tan(fov / 2). The angle is clamped to 20 to 120 degrees (math3d.c's MIN_FOV_ANGLE and
/// MAX_FOV_ANGLE). The distance is worked out as (w / 2) * cos / sin, not over fix16_tan, so a screen 352 dots wide
/// at 90 degrees gets 176.0 exactly. The sine and cosine of half the angle are linear between the sine table's points
/// (#1210), so every angle counts: from 20 to 120 degrees the distance is within 0.0096 % of the float one, 0.080 dots
/// for a screen 320 wide and 0.088 for 352.
///
/// @param screen_width The screen's width in dots.
/// @param fov_angle The horizontal field of view, clamped to 20 to 120 degrees.
///
/// @return The distance, 16.16.
///
/// ### Example
/// @code{.c}
/// fix16_t d = math3d_view_distance_calc(320, DEG2ANGLE(90.0));
/// @endcode
extern fix16_t math3d_view_distance_calc(int16_t screen_width,
    angle_t fov_angle);

/// The distance math3d_view_distance_tan_calc gives when the quotient passes it or the tangent is 0: fix16's
/// largest, 32767.99998 (#576).
#define MATH3D_VIEW_DISTANCE_MAX ((fix16_t)INT32_C(0x7FFFFFFF))

/// @brief The distance from the eye to the screen for a given tangent of half the field of view (#576): the
/// caller's tangent, from fix16_tan_trunc, fix16_tan_trunc_step4 or its own table (fix16_angle_table_nearest_get).
///
/// @details The distance is half the width over the tangent's size, (w / 2) / |t|, both as they are: w / 2 whole
/// dots, rounded down from an odd width, t in 16.16, so the 16.16 distance is ((w / 2) << 32) / |t|, the exact
/// quotient rounded down. The size of t is taken because a distance is a length: a field of view past half a turn
/// has a negative tangent of its half. When t is 0 or the quotient passes fix16's largest the result is
/// MATH3D_VIEW_DISTANCE_MAX. Unlike math3d_view_distance_calc nothing clamps the angle: the caller chose its
/// tangent. The division is C's 64 bits by 32 (libgcc's), exact; whether the CPU's divider (cpu/divu.h) could
/// give the same quotient faster isn't measured.
///
/// @param screen_width The screen's width in dots.
/// @param tan_half     The tangent of half the field of view, 16.16.
///
/// @returns The distance, 16.16.
///
/// ### Example
/// @code{.c}
/// fix16_t tan_half = FIX16(0.6682);
/// fix16_t dist = math3d_view_distance_tan_calc(320, tan_half);
/// @endcode
extern fix16_t math3d_view_distance_tan_calc(int16_t screen_width, fix16_t tan_half);

/// @brief The distance from the eye to the screen for a field of view taken at its nearest step (#576).
///
/// @details The angle is taken at its nearest step of 2^step_shift angles, a half step rounded up:
/// n = (fov + 2^step_shift / 2) >> step_shift, the angle n 2^step_shift, whose half is n 2^(step_shift - 1). The
/// distance is math3d_view_distance_tan_calc's for fix16_tan_trunc of that half (fix16_trig_trunc.h). The step is
/// 8 angles at the least (0.044 degrees), so the half is a multiple of 4 and its tangent is read from
/// fix16_tan_trunc_step4's 16 KB table, not fix16_tan_trunc's 64 KB one (#623): a finer field of view is the
/// caller's, math3d_view_distance_tan_calc of fix16_tan_trunc of its own half. The angle is
/// taken as its 16 bits, 0 to 65535: past the turn's last half step n reaches 65536 >> step_shift, a whole turn,
/// whose half's tangent is 0 and gives MATH3D_VIEW_DISTANCE_MAX; a half at a quarter turn (a fov of half a turn)
/// gives the tangent's pole, FIX16_TAN_TRUNC_POLE, so its distance is (w / 2) / 32767.99998. Nothing clamps the
/// angle.
///
/// @param screen_width The screen's width in dots.
/// @param fov_angle    The field of view, 65536 a turn.
/// @param step_shift   The step, a power of two: 3 to 16 (its half is a multiple of 4).
///
/// @returns The distance, 16.16.
///
/// ### Example
/// @code{.c}
/// // a 320-dot screen seen across a quarter turn, the angle in steps of 8
/// fix16_t distance = math3d_view_distance_fov_calc(320, DEG2ANGLE(90), 3);
/// @endcode
extern fix16_t math3d_view_distance_fov_calc(int16_t screen_width, angle_t fov_angle, uint32_t step_shift);

/// @brief Transforms a point through the view matrix and divides by depth for perspective projection, using the CPU's
/// divider (cpu_divu).
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param view_matrix The view matrix to transform the point by.
/// @param view_distance The distance from the eye to the screen, 16.16.
/// @param point The point in world space, 16.16.
/// @param[out] result The screen point and the depth scale.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t vm;
/// fix16_mat43_identity(&vm);
/// fix16_t dist = FIX16(160.0);
/// fix16_vec3_t pt = FIX16_VEC3(1.0, 2.0, 30.0);
/// xform_t xf;
/// math3d_point_perspective_xform(&vm, dist, &pt, &xf);
/// @endcode
extern void math3d_point_perspective_xform(const fix16_mat43_t *view_matrix,
    fix16_t view_distance, const fix16_vec3_t *point, xform_t *result);

/// @brief The screen point of a point already in view space, by the perspective's fixed-point division (#507).
///
/// @details The scale is `view_distance` over the point's z, both 16.16: the CPU's divider takes `view_distance`
/// times 65536 (64 bits) over z (32 bits), signed, and its quotient is cut towards zero. Each of x and y times the
/// scale is a 64-bit product, and the screen coordinate is its high 32 bits, the product divided by 2^32 and
/// rounded down, of which `screen_point` keeps the low 16 bits (a VDP1 command's word). `depth_value` is the
/// scale. For example a distance of 160.0 and the point (20.0, -20.0, 100.0) give the scale 1.6 (0x0001999A) and
/// the screen point (32, -32).
///
/// It is the division and the products of math3d_point_perspective_xform, without its matrix: for a caller that
/// puts the point in view space by rules of its own (libsgl's matrix, whose points keep their 16.16 fraction,
/// spec/sgl/polygon.md, "The projection").
///
/// //? A z of 0, and a quotient past 32 bits (z under view_distance / 32768 in size), are the divider's overflow,
/// whose quotient the console isn't measured for (#519).
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param      view_distance The distance from the eye to the screen, 16.16.
/// @param      view_point    The point in view space, 16.16.
/// @param[out] result        The screen point and the scale.
///
/// ### Example
/// @code{.c}
/// fix16_t view_distance = FIX16(160.0);
/// fix16_vec3_t view_point = { .x = FIX16(20.0), .y = FIX16(-20.0), .z = FIX16(100.0) };
/// xform_t result;
/// math3d_view_point_project(view_distance, &view_point, &result);
/// @endcode
extern void math3d_view_point_project(fix16_t view_distance, const fix16_vec3_t *view_point, xform_t *result);

/// @brief Transforms a point from view space to an orthographic screen projection, producing screen coordinates and a
/// depth value.
///
/// @param view_matrix The view matrix, 16.16.
/// @param ortho_size The orthographic projection size, 16.16.
/// @param point The point in view space, 16.16.
/// @param[out] result The screen point and the depth value.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t view;
/// fix16_mat43_identity(&view);
/// fix16_t ortho_size = FIX16(64.0);
/// fix16_vec3_t point = FIX16_VEC3(1.0, 2.0, 3.0);
/// xform_t result;
/// math3d_point_orthographic_xform(&view, ortho_size, &point, &result);
/// @endcode
extern void math3d_point_orthographic_xform(const fix16_mat43_t *view_matrix,
    fix16_t ortho_size, const fix16_vec3_t *point, xform_t *result);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_MATH3D_H_ */
