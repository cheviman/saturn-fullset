/*
 * Name:         host.c
 * Description:  mic3d_clip.py's program on the PC: libmic3d's cut of a face by its planes (#964) and into pieces
 *               (#980), render.c's own text in clip_types.h and clip_code.h, which the script takes from it. It reads
 *               a face a line and prints the corners left of it, or of each of its pieces.
 * Version:      0.2.1
 * Created:      22-12-2026
 * Modified:     24-12-2026 (0.2.1: the face being cut is given, no longer the renderer's, #1014); 23-12-2026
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
typedef struct {
    int16_t x;
    int16_t y;
} int16_vec2_t;

#define COLOR_CHANNELS  3

#undef __always_inline
#define __noinline
#define __always_inline
#define __cold
#define FIX16(x) ((fix16_t)((x) * 65536.0f))

#define VDP1_CMDT_CHAR_FLIP_H 0x0010
#define VDP1_CMDT_CHAR_FLIP_V 0x0020
#define TEXTURE_PIECES_COLUMNS_MAX 8

typedef enum {
    CAMERA_TYPE_PERSPECTIVE,
    CAMERA_TYPE_ORTHOGRAPHIC
} camera_type_t;

typedef struct {
    uint16_t vram_index;
    uint16_t size;
} texture_t;

typedef struct {
    bool corners_colored;
    const texture_t *piece_texture;
} pipeline_t;

typedef struct {
    uint16_t vram_index;
    uint16_t size;
    uint16_t stride;
    uint8_t columns;
    uint8_t rows;
} texture_pieces_t;

typedef struct {
    struct {
        uint16_t raw;
    } control;
} attribute_t;

typedef struct {
    const attribute_t *attributes;
} mesh_t;

typedef struct {
    camera_type_t camera_type;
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
    const mesh_t *mesh;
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

#include "clip_types.h"

/* What the cut into pieces (#980) takes that isn't the corners' arithmetic:
 * the face's corners are the ones read, a point's screen place and depth are
 * left out, and each piece's corners are printed as it comes */
static clip_corner_t _face[POLYGON_CORNERS];

static void
_clip_corners_load(pipeline_t *pipeline, uint32_t polygon_index,
    clip_corner_t *corners)
{
    (void)pipeline;
    (void)polygon_index;
    memcpy(corners, _face, sizeof(_face));
}

static inline int32_t
_depth_normalize(fix16_t z)
{
    (void)z;

    return -1;
}

static inline int16_t
_screen_coord_calculate(fix16_t depth_value, fix16_t coord)
{
    (void)depth_value;
    (void)coord;

    return 0;
}

static inline void
__tlist_pieces_columns_check(uint32_t columns)
{
    (void)columns;
}

static void
_corner_print(const clip_corner_t *corner)
{
    printf(" %d %d %d %d %d %d", (int)corner->point.x, (int)corner->point.y,
        (int)corner->point.z, (int)corner->channels[0],
        (int)corner->channels[1], (int)corner->channels[2]);
}

static void
_subdivide_piece_emit(pipeline_t *pipeline, uint32_t polygon_index,
    const subdivide_point_t *upper, const subdivide_point_t *lower)
{
    (void)pipeline;
    (void)polygon_index;

    _corner_print(&upper[0].corner);
    _corner_print(&upper[1].corner);
    _corner_print(&lower[1].corner);
    _corner_print(&lower[0].corner);
}

#include "clip_code.h"

/* A line: mode, three numbers, then each corner's x, y, z and three channels.
 * Mode 0 cuts by the planes, 1 calls the 64-bit cut itself, both with the
 * camera (0 perspective, 1 orthographic), near, and the view distance or the
 * orthographic size (raw fix16); mode 2 cuts into pieces, with columns, rows
 * and 0 */
int
main(void)
{
    int mode;
    int camera;
    int near;
    int distance;

    _pipeline.corners_colored = true;

    static const attribute_t attributes[1];
    static const mesh_t mesh = { attributes };

    _render.mesh = &mesh;

    while (scanf("%d %d %d %d", &mode, &camera, &near, &distance) == 4) {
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

        if (mode == 2) {
            const texture_pieces_t pieces = { 0, 0, 0, (uint8_t)camera,
                (uint8_t)near };

            memcpy(_face, face, sizeof(_face));
            _render.camera_type = CAMERA_TYPE_PERSPECTIVE;

            printf("%d", camera * near * POLYGON_CORNERS);
            _pipeline_subdivide(&_pipeline, 0, &pieces);
            printf("\n");

            continue;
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

        const uint32_t count = (mode == 1)
            ? _clip_corners_cut_far(&_pipeline, corners, made)
            : _clip_corners_cut(&_pipeline, corners, made);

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
