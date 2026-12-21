/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include <cpu/divu.h>

#include <gamemath/math3d.h>
#include <gamemath/fix16/fix16_trig.h>

#define MIN_FOV_ANGLE DEG2ANGLE( 20.0f)
#define MAX_FOV_ANGLE DEG2ANGLE(120.0f)

void
math3d_lookat(const lookat_t *lookat)
{
    /* forward = normalize(forward)
     * right   = normalize(cross(up, forward))
     * up      = cross(forward, right)
     *
     * LookAt matrix:
     *   rightx   righty   rightz
     *   upx      upy      upz
     *   forwardx forwardy forwardz */

    fix16_vec3_sub(lookat->from, lookat->to, lookat->basis_forward);
    fix16_vec3_normalize(lookat->basis_forward);

    fix16_vec3_cross(lookat->up, lookat->basis_forward, lookat->basis_right);
    fix16_vec3_normalize(lookat->basis_right);

    fix16_vec3_cross(lookat->basis_forward, lookat->basis_right, lookat->basis_up);
}

/* The distance from the eye to the screen for a horizontal field of view:
 * half the width over the tangent of half the angle, (w / 2) / tan(fov / 2)
 * (#137). It was (w / 2) * tan(fov / 2), which agrees only at 90 degrees, so
 * a field of view under 90 drew a wider view and one over 90 a narrower one;
 * the near and far levels (render.c) are taken from this distance too.
 *
 * It is worked out as (w / 2) * cos / sin, not over fix16_tan: fix16_tan is
 * sin * (1 / cos), and its two roundings leave tan(45) at 0xFFFF, so 90
 * degrees came out 175.9973 (0x00AFFF50) and over it would be 176.0027;
 * with cos and sin from the same table entry pair, 90 degrees is 176.0
 * exactly. At every half angle on the sine table's points (fix16_trig.c:
 * 1024 entries, 64 angle_t a step) from 20 to 120 degrees this is within
 * 0.046 of the float distance, over fix16_tan within 0.101. Between the
 * points the table takes the one below, so a field of view whose half is off
 * them gets the distance of the point under it (60 degrees: 306.29 for the
 * float 304.84) */
fix16_t
math3d_view_distance_calc(int16_t screen_width, angle_t fov_angle)
{
    fov_angle = clamp(fov_angle, MIN_FOV_ANGLE, MAX_FOV_ANGLE);

    const angle_t hfov_angle = fov_angle >> 1;
    const fix16_t screen_scale = fix16_int32_from(screen_width) >> 1;

    fix16_t sin;
    fix16_t cos;

    fix16_sincos(hfov_angle, &sin, &cos);

    /* The clamp's 20 degrees takes the table's 9.84 for its half, the least
     * sine it leaves: the quotient stays under 1015 for a screen 352 wide, far
     * inside fix16 */
    return fix16_div(fix16_mul(screen_scale, cos), sin);
}

void
math3d_point_perspective_xform(const fix16_mat43_t *view_matrix, fix16_t view_distance,
  const fix16_vec3_t *point, xform_t *result)
{
    assert(view_matrix != NULL);
    assert(point != NULL);
    assert(result != NULL);

    const fix16_vec3_t * const m0 = &view_matrix->rotation.row[0];
    const fix16_vec3_t * const m1 = &view_matrix->rotation.row[1];
    const fix16_vec3_t * const m2 = &view_matrix->rotation.row[2];

    const fix16_t z = fix16_vec3_inline_dot(m2, point) + view_matrix->translation.z;

    cpu_divu_fix16_set(view_distance, z);

    const fix16_t x = fix16_vec3_inline_dot(m0, point) + view_matrix->translation.x;
    const fix16_t y = fix16_vec3_inline_dot(m1, point) + view_matrix->translation.y;

    const fix16_t scale = cpu_divu_quotient_get();

    result->depth_value = scale;
    result->screen_point.x = fix16_high_mul(scale, x);
    result->screen_point.y = fix16_high_mul(scale, y);
}

/* The division and products math3d_point_perspective_xform makes after its
 * matrix, for a point a caller has put in view space itself (#507: libsgl's
 * polygons, whose points keep the fraction its own matrix gives). The divider
 * is the SH-2's 64 by 32 bits (cpu/divu.h), which cuts the quotient towards
 * zero; fix16_high_mul is dmuls.l's high 32 bits, the product divided by 2^32
 * and rounded down. math3d_point_perspective_xform keeps its own copy of these
 * three steps, as libmic3d's _point_xform does: both start the division before
 * the x and y dot products, so that the divider works while they are made */
void
math3d_view_point_project(fix16_t view_distance, const fix16_vec3_t *view_point,
    xform_t *result)
{
    assert(view_point != NULL);
    assert(result != NULL);

    cpu_divu_fix16_set(view_distance, view_point->z);

    const fix16_t scale = cpu_divu_quotient_get();

    result->depth_value = scale;
    result->screen_point.x = fix16_high_mul(scale, view_point->x);
    result->screen_point.y = fix16_high_mul(scale, view_point->y);
}

void
math3d_point_orthographic_xform(const fix16_mat43_t *view_matrix,
    fix16_t ortho_size, const fix16_vec3_t *point, xform_t *result)
{
    assert(view_matrix != NULL);
    assert(point != NULL);
    assert(result != NULL);

    const fix16_vec3_t * const m0 = &view_matrix->rotation.row[0];
    const fix16_vec3_t * const m1 = &view_matrix->rotation.row[1];
    const fix16_vec3_t * const m2 = &view_matrix->rotation.row[2];

    const fix16_t x = fix16_vec3_inline_dot(m0, point) + view_matrix->translation.x;
    const fix16_t y = fix16_vec3_inline_dot(m1, point) + view_matrix->translation.y;
    const fix16_t z = fix16_vec3_inline_dot(m2, point) + view_matrix->translation.z;

    result->screen_point.x = fix16_high_mul( ortho_size, x);
    result->screen_point.y = fix16_high_mul(-ortho_size, y);
    result->depth_value = z;
}
