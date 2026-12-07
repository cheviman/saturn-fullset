/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_MATH3D_H_
#define _JANUS_GAMEMATH_MATH3D_H_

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

/// @brief Not yet documented.
typedef struct {
    /// @brief Not yet documented.
    const fix16_vec3_t *from;
    /// @brief Not yet documented.
    const fix16_vec3_t *to;
    /// @brief Not yet documented.
    const fix16_vec3_t *up;

    /// @brief Not yet documented.
    fix16_vec3_t *basis_right;
    /// @brief Not yet documented.
    fix16_vec3_t *basis_up;
    /// @brief Not yet documented.
    fix16_vec3_t *basis_forward;
} lookat_t;

/// @brief Not yet documented.
typedef struct xform {
    /// @brief Not yet documented.
    int16_vec2_t screen_point;
    /// @brief Not yet documented.
    fix16_t depth_value;
} xform_t;

// TODO: Not yet used
/// @brief Not yet documented.
typedef struct xforms {
    /// @brief Not yet documented.
    int16_vec2_t* screen_points;
    /// @brief Not yet documented.
    fix16_t* depth_values;
    /// @brief Not yet documented.
    uint32_t count;
} xforms_t;

extern void math3d_lookat(const lookat_t *lookat);

/// @brief Not yet documented.
///
/// @param screen_width  Not yet documented.
/// @param fov_angle     Not yet documented.
///
/// @returns Not yet documented.
extern fix16_t math3d_view_distance_calc(int16_t screen_width,
    angle_t fov_angle);

/// @brief Not yet documented.
///
/// @param      view_matrix   Not yet documented.
/// @param      view_distance Not yet documented.
/// @param      point         Not yet documented.
/// @param[out] result        Not yet documented.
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
/// @param      view_distance The distance from the eye to the screen, 16.16.
/// @param      view_point    The point in view space, 16.16.
/// @param[out] result        The screen point and the scale.
extern void math3d_view_point_project(fix16_t view_distance, const fix16_vec3_t *view_point, xform_t *result);

/// @brief Not yet documented.
///
/// @param      view_matrix Not yet documented.
/// @param      ortho_size  Not yet documented.
/// @param      point       Not yet documented.
/// @param[out] result      Not yet documented.
extern void math3d_point_orthographic_xform(const fix16_mat43_t *view_matrix,
    fix16_t ortho_size, const fix16_vec3_t *point, xform_t *result);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_MATH3D_H_ */
