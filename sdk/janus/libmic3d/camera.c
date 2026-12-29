/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <gamemath/fix16/fix16_mat33.h>

#include "internal.h"

void
camera_type_set(camera_type_t type)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    render->camera_type = type;

    __points_settings_update();
}

/* The view's translation, which takes the position to the origin: less each axis by it. fix16_mat43_lookat leaves the
 * position itself there, right only for a camera on the axis it looks along (#1170) */
static void
_position_set(fix16_mat43_t *camera_matrix, const fix16_vec3_t *position)
{
    const fix16_vec3_t * const m00 = &camera_matrix->rotation.row[0];
    const fix16_vec3_t * const m01 = &camera_matrix->rotation.row[1];
    const fix16_vec3_t * const m02 = &camera_matrix->rotation.row[2];

    camera_matrix->translation.x = -fix16_vec3_dot(m00, position);
    camera_matrix->translation.y = -fix16_vec3_dot(m01, position);
    camera_matrix->translation.z = -fix16_vec3_dot(m02, position);
}

void
camera_lookat(const camera_t *camera)
{
    POSTED_CHECK();

    assert(camera != NULL);

    render_t * const render = __state.render;
    fix16_mat43_t * const camera_matrix = render->camera_matrix;

    fix16_mat43_lookat(&camera->position, &camera->target, &camera->up, camera_matrix);
    _position_set(camera_matrix, &camera->position);

    __cull_camera_changed(false);
}

void
camera_moveto(const camera_t *camera)
{
    POSTED_CHECK();

    assert(camera != NULL);

    render_t * const render = __state.render;

    _position_set(render->camera_matrix, &camera->position);

    __cull_camera_changed(false);
}

fix16_mat43_t *
camera_matrix_get(void)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    __cull_camera_changed(true);

    return render->camera_matrix;
}
