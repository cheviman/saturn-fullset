/*
 * Name:         host.c
 * Description:  mic3d_clip.py's program on the PC: libmic3d's cut of a face by its planes (#964), render.c's own
 *               text in clip_code.h, which the script takes from it. It reads a face a line and prints the corners
 *               left of it.
 * Version:      0.1.0
 * Created:      22-12-2026
 * Modified:     22-12-2026
 * Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* render.c's and gamemath's types and helpers the text takes, as they do their
 * arithmetic on the SH-2: dmuls.l and the DIVU, both truncating as C does */
typedef int32_t fix16_t;
typedef struct {
    fix16_t x;
    fix16_t y;
    fix16_t z;
} fix16_vec3_t;

#define COLOR_CHANNELS  3

#define __noinline
#define __always_inline

typedef enum {
    CAMERA_TYPE_PERSPECTIVE,
    CAMERA_TYPE_ORTHOGRAPHIC
} camera_type_t;

typedef struct {
    bool corners_colored;
} pipeline_t;

typedef struct {
    camera_type_t camera_type;
    pipeline_t *pipeline;
    fix16_t near;
    fix16_t view_distance;
    fix16_t screen_distance;
    fix16_t fov_angle;
    fix16_t ortho_size;
    fix16_t ortho_scale;
    fix16_t off_slope_x;
    fix16_t off_slope_y;
    fix16_t guard_slope;
    fix16_t guard_reach;
    uint32_t guard_slope_limit;
    uint32_t guard_reach_limit;
    int32_t clip_x;
    int32_t clip_y;
    struct {
        fix16_t unit_width;
        uint32_t dots_shift;
        fix16_t ortho_dividend;
    } display;
} render_t;

static render_t _render;
static pipeline_t _pipeline;

static struct {
    render_t *render;
} __state = {
    &_render
};

static fix16_t _view_distance;
static fix16_t _quotient;

static inline fix16_t
fix16_mul(fix16_t a, fix16_t b)
{
    return (fix16_t)(((int64_t)a * b) >> 16);
}

static inline fix16_t
fix16_div(fix16_t dividend, fix16_t divisor)
{
    return (fix16_t)(((int64_t)dividend * 65536) / divisor);
}

static inline fix16_t
fix16_int32_from(int32_t value)
{
    return (fix16_t)((uint32_t)value << 16);
}

static inline void
cpu_divu_fix16_set(fix16_t dividend, fix16_t divisor)
{
    _quotient = fix16_div(dividend, divisor);
}

static inline fix16_t
cpu_divu_quotient_get(void)
{
    return _quotient;
}

static inline fix16_t
math3d_view_distance_calc(fix16_t width, fix16_t fov_angle)
{
    (void)width;
    (void)fov_angle;

    return _view_distance;
}

#include "clip_code.h"

/* A line: far (1 to call the 64-bit cut itself), the camera (0 perspective, 1
 * orthographic), near, the view distance or the orthographic size (raw fix16),
 * then each corner's x, y, z and three channels */
int
main(void)
{
    int far_direct;
    int camera;
    int near;
    int distance;

    _render.pipeline = &_pipeline;
    _pipeline.corners_colored = true;

    while (scanf("%d %d %d %d", &far_direct, &camera, &near, &distance) == 4) {
        clip_corner_t face[POLYGON_CORNERS];

        for (int k = 0; k < POLYGON_CORNERS; k++) {
            int v[3 + COLOR_CHANNELS];

            if (scanf("%d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4],
                    &v[5]) != 6) {
                return 1;
            }

            face[k].point.x = v[0];
            face[k].point.y = v[1];
            face[k].point.z = v[2];
            memcpy(face[k].channels, &v[3], sizeof(face[k].channels));
        }

        _render.camera_type = (camera == 0)
            ? CAMERA_TYPE_PERSPECTIVE : CAMERA_TYPE_ORTHOGRAPHIC;
        _render.near = near;
        _render.display.dots_shift = 0;
        _render.display.ortho_dividend = distance;
        _render.ortho_scale = fix16_int32_from(1);
        _view_distance = distance;

        _perspective_update();
        _orthographic_update();

        clip_corner_t made[CLIP_MADE_MAX];
        const clip_corner_t *corners[CLIP_CORNERS_MAX] = {
            &face[0], &face[1], &face[2], &face[3]
        };

        const uint32_t count = far_direct
            ? _clip_corners_cut_far(corners, made)
            : _clip_corners_cut(corners, made);

        printf("%u", (unsigned)count);

        for (uint32_t i = 0; i < count; i++) {
            printf(" %d %d %d %d %d %d", (int)corners[i]->point.x,
                (int)corners[i]->point.y, (int)corners[i]->point.z,
                (int)corners[i]->channels[0], (int)corners[i]->channels[1],
                (int)corners[i]->channels[2]);
        }

        printf("\n");
    }

    return 0;
}
