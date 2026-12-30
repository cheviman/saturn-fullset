/*
 * Name:         host.c
 * Description:  mic3d_clip.py's program on the PC: libmic3d's cut of a face by its planes (#964) and into pieces
 *               (#980), and its cut on the screen by the program's limit (#1124), render.c's own text in clip_types.h
 *               and clip_code.h, which the script takes from it. It reads a face a line and prints the corners left of
 *               it, or of each of its pieces. With "grid" it cuts every quad of a small grid and prints the most
 *               corners a cut left and made. With "textured" the faces it cuts are textured ones (#1134). Mode 5 gives the
 *               quads a textured face's cut is drawn with (#1227).
 * Version:      0.6.0
 * Created:      22-12-2026
 * Modified:     30-12-2026 (0.6.0: the quads of a cut face, #1227); 29-12-2026 (0.5.0: textured faces, #1134); 28-12-2026 (0.4.0: the limit an axis, and its cut's corners with their tables' entries; 0.3.0: the
 *               limit the program sets, #1124)
 *               24-12-2026 (0.2.1: the face being cut is given, no longer the renderer's, #1014); 23-12-2026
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
typedef int16_t angle_t;
typedef struct {
    fix16_t x;
    fix16_t y;
    fix16_t z;
} fix16_vec3_t;
typedef struct {
    int16_t x;
    int16_t y;
} int16_vec2_t;

#define COLOR_CHANNELS     3
#define COLOR_CHANNEL_BITS 5
#define COLOR_CHANNEL_MASK 0x1F
#define COLOR_MSB          0x8000

#undef __always_inline
#define __noinline
#define __always_inline
#define __cold
#define FIX16(x) ((fix16_t)((x) * 65536.0f))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define clamp(x, low, high) (((x) <= (low)) ? (low) : (((x) >= (high)) ? (high) : (x)))

/* mic3d/types.h's, and render.h's */
#define COMMAND_TYPE_DISTORTED_SPRITE 2
#define COMMAND_TYPE_POLYGON          4
#define PMOD_HALF_BACKGROUND          0x0001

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
    struct {
        struct {
            bool use_texture;
        } flags;
    } polygon;
    bool corners_colored;
    bool cut_both;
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
    fix16_t given_distance;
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
    uint32_t guard_dots;
    int16_vec2_t inner_guard;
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

/* More room than render.c gives the limit's cut, so one that needed more would be
 * seen: the script holds the most used to render.c's own */
#define INNER_CORNERS_MAX 32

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

/* A quad of a cut face as render.c sends it on: its corners, A to D */
static void
_clip_piece_emit(pipeline_t *pipeline, uint32_t polygon_index,
    const clip_corner_t * const *corners, const int16_vec2_t *screen_points,
    const int16_t *z_values, const uint32_t *piece)
{
    (void)pipeline;
    (void)polygon_index;
    (void)screen_points;
    (void)z_values;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        _corner_print(corners[piece[k]]);
    }
}

#include "clip_code.h"

/* Mode 5: a textured face cut, its corners projected as
 * _clip_corners_project does but in 32 bits held to 16, and the quads
 * _clip_fan_emit draws it with */
static void
_fan_line(const clip_corner_t *face)
{
    clip_corner_t made[CLIP_MADE_MAX];
    const clip_corner_t *corners[CLIP_CORNERS_MAX] = {
        &face[0], &face[1], &face[2], &face[3]
    };
    int16_vec2_t screen_points[CLIP_CORNERS_MAX];
    const int16_t z_values[CLIP_CORNERS_MAX] = { 0 };

    const uint32_t count = _clip_corners_cut(&_pipeline, corners, made);

    for (uint32_t i = 0; i < count; i++) {
        const fix16_vec3_t * const point = &corners[i]->point;
        const fix16_t scale = (_render.camera_type == CAMERA_TYPE_PERSPECTIVE)
            ? fix16_div(_render.screen_distance, -point->z)
            : _render.ortho_size;

        screen_points[i].x = (int16_t)clamp(
            ((int64_t)scale * point->x) >> 32, INT16_MIN, INT16_MAX);
        screen_points[i].y = (int16_t)clamp(
            ((int64_t)-scale * point->y) >> 32, INT16_MIN, INT16_MAX);
    }

    printf("%d", _pipeline.cut_both);
    _clip_fan_emit(&_pipeline, 0, corners, screen_points, z_values, count);
    printf("\n");
}

static void
_inner_line(int guard_x, int guard_y, int control, int draw_mode,
    const int (*v)[6])
{
    const int16_vec2_t guard = { (int16_t)guard_x, (int16_t)guard_y };

    int16_vec2_t points[INNER_CORNERS_MAX];
    uint16_t colors[INNER_CORNERS_MAX];

    for (int k = 0; k < POLYGON_CORNERS; k++) {
        points[k].x = (int16_t)v[k][0];
        points[k].y = (int16_t)v[k][1];
        colors[k] = (uint16_t)(COLOR_MSB | v[k][3] |
            (v[k][4] << COLOR_CHANNEL_BITS) |
            (v[k][5] << (2 * COLOR_CHANNEL_BITS)));
    }

    if (!_inner_points_past(guard, points)) {
        printf("-2\n");
        return;
    }

    if (!_inner_quad_test((uint32_t)control, (uint32_t)draw_mode, points)) {
        printf("-1\n");
        return;
    }

    const uint32_t count = _inner_corners_cut(guard, points, colors);

    printf("%u", (unsigned)count);

    for (uint32_t i = 0; i < count; i++) {
        printf(" %d %d %d %d %d %d", points[i].x, points[i].y,
            (colors[i] & COLOR_MSB) ? 0 : 1,
            colors[i] & COLOR_CHANNEL_MASK,
            (colors[i] >> COLOR_CHANNEL_BITS) & COLOR_CHANNEL_MASK,
            (colors[i] >> (2 * COLOR_CHANNEL_BITS)) & COLOR_CHANNEL_MASK);
    }

    printf("\n");
}

/* Every quad with its corners on a grid of 7 by 7 dots round the middle, cut at
 * 1 and at 2 dots, and at 1 by 2 and 2 by 1: the most corners left, how many
 * quads were cut, and how many had a corner left past the limit. The corners'
 * colours are told from their place before the cut, so one left that was not
 * written is seen as past it too */
static int
_inner_grid(void)
{
    enum { SIDE = 7, DOTS = SIDE * SIDE };

    static const int16_vec2_t guards[] = {
        { 1, 1 }, { 2, 2 }, { 1, 2 }, { 2, 1 }
    };

    uint32_t left_most = 0;
    uint32_t cut = 0;
    uint32_t past = 0;

    for (uint32_t g = 0; g < (sizeof(guards) / sizeof(guards[0])); g++) {
        for (uint32_t quad = 0; quad < (DOTS * DOTS * DOTS * DOTS); quad++) {
            int16_vec2_t points[INNER_CORNERS_MAX];
            uint16_t colors[INNER_CORNERS_MAX];

            memset(colors, 0, sizeof(colors));

            for (uint32_t k = 0, rest = quad; k < POLYGON_CORNERS;
                 k++, rest /= DOTS) {
                points[k].x = (int16_t)((rest % SIDE) - (SIDE / 2));
                points[k].y = (int16_t)(((rest % DOTS) / SIDE) - (SIDE / 2));
                colors[k] = COLOR_MSB;
            }

            if (!_inner_quad_test(COMMAND_TYPE_POLYGON, 0, points)) {
                continue;
            }

            const uint32_t count =
                _inner_corners_cut(guards[g], points, colors);

            cut++;
            left_most = max(left_most, count);

            for (uint32_t i = 0; i < count; i++) {
                past += _inner_point_past(guards[g], points[i].x, points[i].y);
                past += (colors[i] != COLOR_MSB);
            }
        }
    }

    printf("%u %u %u\n", (unsigned)left_most, (unsigned)cut, (unsigned)past);

    return 0;
}

/* A line: mode, three numbers, then each corner's x, y, z and three channels.
 * Mode 0 cuts by the planes, 1 calls the 64-bit cut itself, both with the
 * camera (0 perspective, 1 orthographic), near, and the view distance or the
 * orthographic size (raw fix16); mode 5 as 0, with "textured", gives 1 when
 * both the near plane and a guard cut it and then the quads it is drawn with;
 * mode 2 cuts into pieces, with columns, rows
 * and 0; mode 3 cuts by the program's limit, with the limit on x, the limit on
 * y, and CMDCTRL with CMDPMOD over it, x and y the screen point and the channels
 * a Gouraud table's, 0 to 31: -2 when no corner is past it and -1 when the quad
 * goes whole, or the corners left, z 0 for one whose entry has its top bit; mode
 * 4 gives the limit in force on x and on y, with the dots asked for and half the
 * display */
int
main(int argc, char **argv)
{
    if ((argc == 2) && (strcmp(argv[1], "grid") == 0)) {
        return _inner_grid();
    }

    _pipeline.polygon.flags.use_texture =
        (argc == 2) && (strcmp(argv[1], "textured") == 0);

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

        if (mode == 3) {
            int v[POLYGON_CORNERS][6];

            for (int k = 0; k < POLYGON_CORNERS; k++) {
                if (scanf("%d %d %d %d %d %d", &v[k][0], &v[k][1], &v[k][2],
                        &v[k][3], &v[k][4], &v[k][5]) != 6) {
                    return 1;
                }
            }

            _inner_line(camera, near, distance & 0xFFFF, distance >> 16,
                (const int (*)[6])v);

            continue;
        }

        if (mode == 4) {
            _render.guard_dots = (uint32_t)camera;
            _render.clip_x = near;
            _render.clip_y = distance;
            _guard_update();
            printf("%d %d\n", _render.inner_guard.x, _render.inner_guard.y);

            continue;
        }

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
            face[k].sides = CORNER_SIDES(k);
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

        if (mode == 5) {
            _fan_line(face);

            continue;
        }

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
