/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_TYPES_H_
#define _MIC3D_TYPES_H_

#include <assert.h>

#include <gamemath.h>
#include <vdp1.h>

typedef enum camera_type {
    CAMERA_TYPE_ORTHOGRAPHIC,
    CAMERA_TYPE_PERSPECTIVE
} camera_type_t;

/* Which CPUs work out a mesh's points (#115): the master alone, or the master
 * the first half of them and the slave the rest at the same time. The faces
 * stay on the master */
typedef enum render_cpus {
    RENDER_CPUS_MASTER,
    RENDER_CPUS_SPLIT
} render_cpus_t;

/* RENDER_FLAGS_LIGHTING lights each vertex through a Gouraud table of its
 * own (light_gst_set); RENDER_FLAGS_FLAT_LIGHTING lights each face in one
 * colour, its CMDCOLR, from its normal (mesh_t polygon_normals, #574);
 * RENDER_FLAGS_DEPTH_CUE gives each face the Gouraud table of its depth's
 * level (render_depth_cue_set, #574). A face has one CMDGRDA (VDP1 User's
 * Manual ST-013-R3, §6.8, page 106), so with either of the last two on no
 * vertex is lit: RENDER_FLAGS_LIGHTING does nothing until both are off */
typedef enum render_flags {
    RENDER_FLAGS_NONE          = 0,
    RENDER_FLAGS_LIGHTING      = 1 << 0,
    RENDER_FLAGS_NO_CLEAR      = 1 << 1,
    RENDER_FLAGS_FLAT_LIGHTING = 1 << 2,
    RENDER_FLAGS_DEPTH_CUE     = 1 << 3,
    RENDER_FLAGS_ALL           = RENDER_FLAGS_LIGHTING |
                                 RENDER_FLAGS_NO_CLEAR |
                                 RENDER_FLAGS_FLAT_LIGHTING |
                                 RENDER_FLAGS_DEPTH_CUE
} render_flags_t;

typedef uint16_t texture_slot_t;
typedef uint16_t gst_slot_t;

/* The lights libmic3d holds: three, because each is a row of its 3x3 light
 * matrix and a column of its 3x3 colour matrix (light.c) */
#define LIGHT_COUNT (3)

typedef uint8_t light_id_t;

/* The rule RENDER_FLAGS_FLAT_LIGHTING lights a face by (light_flat_rule_set,
 * mic3d.h): LIGHT_FLAT_RULE_SUM, the default, from every light on (#574);
 * LIGHT_FLAT_RULE_ONE_LEVEL from one light's level (#580) */
typedef enum light_flat_rule {
    LIGHT_FLAT_RULE_SUM,
    LIGHT_FLAT_RULE_ONE_LEVEL
} light_flat_rule_t;

typedef struct {
    uint16_t head;
} __aligned(2) sort_list_t;

typedef enum sort_type {
    SORT_TYPE_BFR,
    SORT_TYPE_MIN,
    SORT_TYPE_MAX,
    SORT_TYPE_CENTER
} sort_type_t;

typedef enum read_dir {
    READ_DIR_NORMAL,
    READ_DIR_H,
    READ_DIR_V,
    READ_DIR_HV
} read_dir_t;

typedef enum plane_type {
    PLANE_TYPE_SINGLE,
    PLANE_TYPE_DOUBLE
} plane_type_t;

typedef enum command_type {
    COMMAND_TYPE_SPRITE           = 0,
    COMMAND_TYPE_SCALED_SPRITE    = 1,
    COMMAND_TYPE_DISTORTED_SPRITE = 2,
    COMMAND_TYPE_POLYGON          = 4,
    COMMAND_TYPE_POLYLINE         = 5,
    COMMAND_TYPE_LINE             = 6
} command_type_t;

typedef enum link_type {
    LINK_TYPE_JUMP_NEXT   = 0,
    LINK_TYPE_JUMP_ASSIGN = 1,
    LINK_TYPE_JUMP_CALL   = 2,
    LINK_TYPE_JUMP_RETURN = 3,
    LINK_TYPE_SKIP_NEXT   = 4,
    LINK_TYPE_SKIP_ASSIGN = 5,
    LINK_TYPE_SKIP_CALL   = 6,
    LINK_TYPE_SKIP_RETURN = 7
} link_type_t;

typedef union indices {
    struct {
        uint16_t p0;
        uint16_t p1;
        uint16_t p2;
        uint16_t p3;
    };

    uint16_t p[4];
} __aligned(4) indices_t;

static_assert(sizeof(indices_t) == 8);

typedef struct flags {
    unsigned int :11;
    sort_type_t sort_type:3;
    plane_type_t plane_type:1;
    bool use_texture:1;
} __packed __aligned(2) flags_t;

static_assert(sizeof(flags_t) == 2);

typedef struct polygon {
    flags_t flags;
    indices_t indices;
} __aligned(4) polygon_t;

static_assert(sizeof(polygon_t) == 12);

typedef struct attribute {
    union {
        struct {
            unsigned int :1;
            link_type_t link_type:3;
            unsigned int :6;
            read_dir_t read_dir:2;
            command_type_t command:4;
        } __packed;

        uint16_t raw;
    } __packed __aligned(2) control;

    vdp1_cmdt_draw_mode_t draw_mode;

    union {
        uint16_t vram_index;
        vdp1_color_bank_t color_bank;
        uint16_t raw;
        rgb1555_t base_color;
    } palette_data;

    texture_slot_t texture_slot;
    gst_slot_t shading_slot;
} __aligned(4) attribute_t;

static_assert(sizeof(attribute_t) == 12);

typedef struct camera {
    fix16_vec3_t target;
    fix16_vec3_t up;
    fix16_vec3_t position;
} camera_t;

typedef struct mesh {
    const fix16_vec3_t *points;
    uint32_t points_count;
    const fix16_vec3_t *normals;
    const polygon_t *polygons;
    const attribute_t *attributes;
    uint32_t polygons_count;
    /* One normal for each polygon, in the mesh's own axes, a unit vector:
     * read only with RENDER_FLAGS_FLAT_LIGHTING, NULL otherwise (#574) */
    const fix16_vec3_t *polygon_normals;
} __aligned(4) mesh_t;

typedef struct object {
    mesh_t *meshes;
    uint32_t mesh_count;
} __aligned(4) object_t;

typedef struct picture {
    const void *data;
    uint16_t data_size;
    uint16_t width;
    uint16_t height;
    uint16_t palette_index;
} picture_t;

static_assert(sizeof(picture_t) == 12);

typedef struct texture {
    uint16_t vram_index;
    uint16_t size;
} texture_t;

static_assert(sizeof(texture_t) == 4);

/* A piece is drawn with a character of its own, whose width is a multiple of
 * 8 dots (VDP1 User's Manual ST-013-R3, §6.6, page 104), so the widest
 * character, 504 dots, has 63 columns at most: libmic3d holds a row of a
 * face's points on the stack while it draws it, so it takes fewer, and stops
 * on an assert past them, when tlist_pieces_make is asked for more or a face
 * is drawn with more, however its texture_pieces_t was filled (#375). Rows
 * have no limit of their own: two rows of points are held, however many */
#define TEXTURE_PIECES_COLUMNS_MAX 8

/* A texture's character cut in pieces of one size, for a face drawn as
 * columns x rows faces, each with its own piece (#147). They follow one
 * another in VDP1 VRAM down each column, the left column first, stride 8-byte
 * units from one to the next: vram_index and size are the first piece's, as
 * texture_t's. With columns or rows 0 the texture has no pieces */
typedef struct texture_pieces {
    uint16_t vram_index;
    uint16_t size;
    uint16_t stride;
    uint8_t columns;
    uint8_t rows;
} texture_pieces_t;

static_assert(sizeof(texture_pieces_t) == 8);

typedef struct palette {
    const void *data;
    uint16_t data_size;
} palette_t;

static_assert(sizeof(palette_t) == 8);

#endif /* !_MIC3D_TYPES_H_ */
