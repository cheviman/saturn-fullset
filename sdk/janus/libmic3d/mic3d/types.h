/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_TYPES_H_
#define _MIC3D_TYPES_H_

/**
 * @file
 * @brief Declares the core types of libmic3d: camera, mesh, object, texture, palette, lighting, rendering flags, sort
 * and command enumerations, and the associated structures for 3D rendering on the Sega Saturn.
 */

#include <assert.h>

#include <gamemath.h>
#include <vdp1.h>

/** The projection a camera uses to place meshes on screen. */
typedef enum camera_type {
    /** No perspective foreshortening; parallel lines stay parallel on screen. */
    CAMERA_TYPE_ORTHOGRAPHIC,
    /** Perspective projection; distant objects appear smaller. */
    CAMERA_TYPE_PERSPECTIVE
} camera_type_t;

/** Which CPUs work out a mesh (#115, #871): the master alone, or both at the
 * same time, the master the first half of its points and the slave the rest,
 * then the slave the last half of its faces (at most
 * CONFIG_MIC3D_SPLIT_FACES_COUNT, and those cut or in pieces while their quads
 * fit CONFIG_MIC3D_SPLIT_RECORDS_COUNT) and the master the rest. Half is mic3d/config.h's
 * CONFIG_MIC3D_SPLIT_POINTS_SHARE and CONFIG_MIC3D_SPLIT_FACES_SHARE (#883). The command list is
 * the one the master alone makes: the master joins the slave's faces after its
 * own, in face order */
typedef enum render_cpus {
    /** The master SH-2 alone works out every point of the mesh. */
    RENDER_CPUS_MASTER,
    /** The master and the slave SH-2 each work out half the points, then half the faces, at the same time. */
    RENDER_CPUS_SPLIT
} render_cpus_t;

/** RENDER_FLAGS_LIGHTING lights each vertex through a Gouraud table of its
 * own (light_gst_set); RENDER_FLAGS_FLAT_LIGHTING lights each face in one
 * colour, its CMDCOLR, from its normal (mesh_t polygon_normals, #574);
 * RENDER_FLAGS_DEPTH_CUE gives each face the Gouraud table of its depth's
 * level (render_depth_cue_set, #574). A face has one CMDGRDA (VDP1 User's
 * Manual ST-013-R3, §6.8, page 106), so with either of the last two on no
 * vertex is lit: RENDER_FLAGS_LIGHTING does nothing until both are off */
typedef enum render_flags {
    /** No render flags set. */
    RENDER_FLAGS_NONE          = 0,
    /**
     * Lights each vertex through its own Gouraud table set by light_gst_set; does nothing when
     * RENDER_FLAGS_FLAT_LIGHTING or RENDER_FLAGS_DEPTH_CUE is on, because a face has only one CMDGRDA.
     */
    RENDER_FLAGS_LIGHTING      = 1 << 0,
    /** Skips the clear step before drawing. */
    RENDER_FLAGS_NO_CLEAR      = 1 << 1,
    /**
     * Lights each face in one colour from its normal (mesh_t polygon_normals); does nothing when RENDER_FLAGS_DEPTH_CUE
     * is on, because a face has only one CMDGRDA.
     */
    RENDER_FLAGS_FLAT_LIGHTING = 1 << 2,
    /**
     * Gives each face the Gouraud table of its depth level set by render_depth_cue_set, or each untextured face the
     * colour of its level (render_depth_cue_colors_set); the Gouraud form does nothing when
     * RENDER_FLAGS_FLAT_LIGHTING is on, because a face has only one CMDGRDA.
     */
    RENDER_FLAGS_DEPTH_CUE     = 1 << 3,
    /** All render flags combined. */
    RENDER_FLAGS_ALL           = RENDER_FLAGS_LIGHTING |
                                 RENDER_FLAGS_NO_CLEAR |
                                 RENDER_FLAGS_FLAT_LIGHTING |
                                 RENDER_FLAGS_DEPTH_CUE
} render_flags_t;

/** The slot index of a texture loaded in VDP1 VRAM. */
typedef uint16_t texture_slot_t;
/** The slot index of a Gouraud shading table. */
typedef uint16_t gst_slot_t;

/** The lights libmic3d holds: three, because each is a row of its 3x3 light
 * matrix and a column of its 3x3 colour matrix (light.c) */
#define LIGHT_COUNT (3)

/** Identifies one of the three lights libmic3d holds. */
typedef uint8_t light_id_t;

/** The rule RENDER_FLAGS_FLAT_LIGHTING lights a face by (light_flat_rule_set,
 * mic3d.h): LIGHT_FLAT_RULE_SUM, the default, from every light on (#574);
 * LIGHT_FLAT_RULE_ONE_LEVEL from one light's level (#580) */
typedef enum light_flat_rule {
    /** The default rule: lights a face from every light on. */
    LIGHT_FLAT_RULE_SUM,
    /** Lights a face from one light's level only. */
    LIGHT_FLAT_RULE_ONE_LEVEL
} light_flat_rule_t;

/** A linked list of faces for the painter's algorithm, with a head index. */
typedef struct {
    /** Index of the first face in the sort list. */
    uint16_t head;
} __aligned(2) sort_list_t;

/** The depth render_mesh_xform sorts a face by, from its corners' sort lists.
 * Of two faces of a mesh in the same list, the one that comes first in the mesh
 * is drawn last, so it is on top. For a face painted on another, as a window on
 * a wall: the painted one before the wall in the mesh with SORT_TYPE_MIN, and
 * the wall with SORT_TYPE_MAX, so it is never in a farther list than the wall
 * (#1273) */
typedef enum sort_type {
    /** No rule of its own: the face is sorted as with SORT_TYPE_CENTER. It
     * isn't the depth of the face before, which is model_draw's
     * MODEL_DEPTH_PREVIOUS (mic3d/model_draw.h). */
    SORT_TYPE_BFR,
    /** Sorts the face by its nearest corner. */
    SORT_TYPE_MIN,
    /** Sorts the face by its farthest corner. */
    SORT_TYPE_MAX,
    /** Sorts the face by the mean of its first and third corners. */
    SORT_TYPE_CENTER
} sort_type_t;

/** The direction VDP1 reads texture data when drawing a face. */
typedef enum read_dir {
    /** Reads texture data in the normal direction. */
    READ_DIR_NORMAL,
    /** Reads texture data horizontally. */
    READ_DIR_H,
    /** Reads texture data vertically. */
    READ_DIR_V,
    /** Reads texture data in both horizontal and vertical directions. */
    READ_DIR_HV
} read_dir_t;

/** Which plane a polygon uses, held as one bit of a polygon's flags_t. */
typedef enum plane_type {
    /** One of plane_type_t's values, held in the plane_type field of a polygon's flags_t. */
    PLANE_TYPE_SINGLE,
    /** One of plane_type_t's values, held in the plane_type field of a polygon's flags_t. */
    PLANE_TYPE_DOUBLE
} plane_type_t;

/** The command a polygon's attribute holds, in attribute_t's control field. */
typedef enum command_type {
    /** A sprite command (value 0). */
    COMMAND_TYPE_SPRITE           = 0,
    /** A scaled sprite command (value 1). */
    COMMAND_TYPE_SCALED_SPRITE    = 1,
    /** A distorted sprite command (value 2). */
    COMMAND_TYPE_DISTORTED_SPRITE = 2,
    /** A polygon command (value 4). */
    COMMAND_TYPE_POLYGON          = 4,
    /** A polyline command (value 5). */
    COMMAND_TYPE_POLYLINE         = 5,
    /** A line command (value 6). */
    COMMAND_TYPE_LINE             = 6
} command_type_t;

/** What a VDP1 command does after it finishes: jump to another command or skip ahead.
 *
 * libmic3d's order of a frame is in each command's link, which the VDP1 reads in LINK_TYPE_JUMP_ASSIGN and
 * LINK_TYPE_SKIP_ASSIGN only. A mesh's face goes out as one of the two whatever its attribute says
 * (attribute_t's control). */
typedef enum link_type {
    /** Jump to the next command (value 0). */
    LINK_TYPE_JUMP_NEXT   = 0,
    /** Jump to an assigned command (value 1). */
    LINK_TYPE_JUMP_ASSIGN = 1,
    /** Call an assigned command (value 2). */
    LINK_TYPE_JUMP_CALL   = 2,
    /** Return (value 3). */
    LINK_TYPE_JUMP_RETURN = 3,
    /** Skip the next command (value 4). */
    LINK_TYPE_SKIP_NEXT   = 4,
    /** Skip to an assigned command (value 5). */
    LINK_TYPE_SKIP_ASSIGN = 5,
    /** Call an assigned command and skip (value 6). */
    LINK_TYPE_SKIP_CALL   = 6,
    /** Return and skip (value 7). */
    LINK_TYPE_SKIP_RETURN = 7
} link_type_t;

/** The vertex indices of a polygon, up to four points. */
typedef union indices {
    struct {
        /** Index of the first vertex. */
        uint16_t p0;
        /** Index of the second vertex. */
        uint16_t p1;
        /** Index of the third vertex. */
        uint16_t p2;
        /** Index of the fourth vertex. */
        uint16_t p3;
    };

    /** All four vertex indices as an array. */
    uint16_t p[4];
} __aligned(4) indices_t;

static_assert(sizeof(indices_t) == 8);

/** A polygon's flags, packed into 16 bits: its sort type, its plane type and whether it uses a texture. */
typedef struct flags {
    /** @cond */
    unsigned int :11;
    /** @endcond */
    /** The polygon's sort type, a sort_type_t of three bits. */
    sort_type_t sort_type:3;
    /** The polygon's plane type, a plane_type_t of one bit. */
    plane_type_t plane_type:1;
    /** True when the polygon's command carries a texture; false when it does not. */
    bool use_texture:1;
} __packed __aligned(2) flags_t;

static_assert(sizeof(flags_t) == 2);

/** One polygon of a mesh: its flags and the vertex indices that form it. */
typedef struct polygon {
    /** The polygon's draw flags: sort type, plane type, and whether it uses a texture. */
    flags_t flags;
    /** The vertex indices that form the polygon, up to four. */
    indices_t indices;
} __aligned(4) polygon_t;

static_assert(sizeof(polygon_t) == 12);

/**
 * The draw attributes of one polygon: how it is linked, what it draws, its palette data, and its texture and shading
 * slots.
 */
typedef struct attribute {
    union {
        struct {
            unsigned int :1;
            /**
             * How the face's command links to the next one, which is libmic3d's to say: LINK_TYPE_JUMP_ASSIGN. A mesh
             * made in code sets it so, or leaves it 0, and it goes out as that. Of the others only the skip is kept:
             * LINK_TYPE_SKIP_ASSIGN, or any LINK_TYPE_SKIP_ value, leaves the face out of the picture.
             */
            link_type_t link_type:3;
            unsigned int :6;
            /** The direction in which the next attribute is read: normal, horizontal, vertical, or both. */
            read_dir_t read_dir:2;
            /**
             * The type of VDP1 draw command this attribute issues: sprite, scaled sprite, distorted sprite, polygon,
             * polyline, or line.
             */
            command_type_t command:4;
        } __packed;

        /** The control word as a raw 16-bit value, holding link type, read direction, and command type in one read. */
        uint16_t raw;
    } __packed __aligned(2) control; /**<
     * The packed control word holding the link type, read direction, and command type, also readable as a raw 16-bit
     * value.
     */

    /** The VDP1 draw mode for this polygon's command. */
    vdp1_cmdt_draw_mode_t draw_mode;

    union {
        /** The VRAM index held in the palette data union. */
        uint16_t vram_index;
        /** The VDP1 color bank held in the palette data union. */
        vdp1_color_bank_t color_bank;
        /** The palette data as a raw 16-bit value. */
        uint16_t raw;
        /** The base RGB555 color held in the palette data union. */
        rgb1555_t base_color;
    } palette_data; /**<
     * The palette data for this polygon's command: a VRAM index, a color bank, a base color, or a raw 16-bit value.
     */

    /** The texture slot index for this polygon's texture. */
    texture_slot_t texture_slot;
    /** The Gouraud shading table slot index for this polygon's shading. */
    gst_slot_t shading_slot;
} __aligned(4) attribute_t;

static_assert(sizeof(attribute_t) == 12);

/** A camera: a target, an up vector, and a position, each a fixed-point 16.16 vector. */
typedef struct camera {
    /** The camera's target vector, in fixed-point 16.16 coordinates. */
    fix16_vec3_t target;
    /** The camera's up vector, in fixed-point 16.16 coordinates. */
    fix16_vec3_t up;
    /** The camera's position in space, in fixed-point 16.16 coordinates. */
    fix16_vec3_t position;
} camera_t;

/** A sphere's radius for a mesh that has none: it is never left out whole. */
#define MESH_BOUND_NONE ((fix16_t)INT32_C(0))

/** The sphere round every point of a mesh, in the mesh's own axes (#870).
 * render_mesh_xform tests it against the view before it transforms a point
 * (render_cull_set). satasset's mesh format writes it, mesh_bound_make works it
 * out for a mesh a program makes, and one of radius MESH_BOUND_NONE, as a
 * mesh_t that doesn't name it has, is none. A point outside it can be missing
 * from the screen: a program that moves a mesh's points gives it a sphere that
 * holds them wherever they go, or none */
typedef struct mesh_bound {
    /** The sphere's centre. */
    fix16_vec3_t center;
    /** Its radius, or MESH_BOUND_NONE for no sphere. */
    fix16_t radius;
} __aligned(4) mesh_bound_t;

static_assert(sizeof(mesh_bound_t) == 16);

/** The tests that leave a whole mesh out before its points are transformed,
 * by its bounding sphere (mesh_t's bound), for render_cull_set. */
typedef enum render_cull {
    /** No test: every mesh's points are transformed. */
    RENDER_CULL_NONE    = 0,
    /**
     * The view: a mesh wholly before the near plane, past the far plane or off
     * one side of the screen is left out.
     */
    RENDER_CULL_FRUSTUM = 1 << 0,
    /**
     * The occluders (render_occluder_add): a mesh wholly behind one of them, as
     * the camera sees it, is left out.
     */
    RENDER_CULL_OCCLUDERS = 1 << 1,
    /**
     * The portals (render_portal_enter): a mesh drawn inside one that shows
     * nothing in the part of the screen the portal takes is left out.
     */
    RENDER_CULL_PORTALS = 1 << 2,
    /**
     * The portals' faces (#1016), with RENDER_CULL_PORTALS: of a mesh that is
     * drawn inside a portal, a face that shows nothing in the part of the screen
     * the portal takes is left out, and one that crosses its sides is drawn in it
     * alone, by the VDP1's user clipping.
     */
    RENDER_CULL_PORTAL_FACES = 1 << 3,
    /** All of them. */
    RENDER_CULL_ALL     = RENDER_CULL_FRUSTUM | RENDER_CULL_OCCLUDERS |
                          RENDER_CULL_PORTALS | RENDER_CULL_PORTAL_FACES
} render_cull_t;

/** What a frame's render_mesh_xform calls did with their meshes. */
typedef struct render_mesh_stats {
    /** The meshes render_mesh_xform was given. */
    uint32_t meshes;
    /** Of them, the ones RENDER_CULL_FRUSTUM left out. */
    uint32_t frustum;
    /** The ones RENDER_CULL_OCCLUDERS left out. */
    uint32_t occluders;
    /** The ones RENDER_CULL_PORTALS left out. */
    uint32_t portals;
    /** The points transformed: those of the meshes not left out. */
    uint32_t points;
} render_mesh_stats_t;

/** A 3D mesh: its points, normals, polygons, and per-polygon attributes, ready for rendering. */
typedef struct mesh {
    /** The mesh's vertices, in fixed-point 16.16 coordinates. */
    const fix16_vec3_t *points;
    /** The number of vertices in the mesh. */
    uint32_t points_count;
    /** The mesh's normals, in fixed-point 16.16 coordinates. */
    const fix16_vec3_t *normals;
    /** The mesh's polygons, each giving the vertex indices and draw flags for one face. */
    const polygon_t *polygons;
    /** The mesh's draw attributes. */
    const attribute_t *attributes;
    /** The number of polygons in the mesh. */
    uint32_t polygons_count;
    /** One normal for each polygon, in the mesh's own axes, a unit vector:
     * read only with RENDER_FLAGS_FLAT_LIGHTING, NULL otherwise (#574). satasset's
     * mesh format writes them (#618) */
    const fix16_vec3_t *polygon_normals;
    /** The sphere round the mesh's points, by which a mesh out of view is left
     * out whole (render_cull_set, #870) */
    mesh_bound_t bound;
} __aligned(4) mesh_t;

/** A model animated by its points (#1047): the same faces in every frame, and
 * for each frame where its points are. satasset's mesh format writes it from a
 * file a frame or a glTF's animation (FRAMES, ANIMATION), and render_frame_xform
 * and render_between_xform draw it. A frame's numbers are signed, of 1 or 2
 * bytes, three a vector:
 *
 *   a point is offset + step * number, an axis at a time
 *   a normal is number * 4 with 2 bytes and number * 1024 with 1 (16384 and
 *   64 to one)
 *
 * They are worked out into the program's memory for each draw, so the numbers
 * may be in either work RAM, or on a cartridge */
typedef struct mesh_frames {
    /** What every frame has: points_count, polygons, attributes and polygons_count. The rest is a frame's own: NULL. */
    mesh_t mesh;
    /** The points of the frames, a frame after another. */
    const void *points;
    /** The points' normals, as points, or NULL: RENDER_FLAGS_LIGHTING reads them. */
    const void *normals;
    /** The faces' normals, polygons_count a frame, or NULL: RENDER_FLAGS_FLAT_LIGHTING reads them. */
    const void *polygon_normals;
    /** The sphere round each frame, by which a model out of view is left out before its points are worked out. */
    const mesh_bound_t *bounds;
    /** Where a number 0 is, an axis. */
    fix16_t offset[3];
    /** How far a number goes, an axis. */
    fix16_t step[3];
    /** How many frames there are, 1 or more. */
    uint16_t count;
    /** The bytes of a number: 1 or 2. */
    uint16_t bytes;
} __aligned(4) mesh_frames_t;

/** A face of a list worked out by the converter (mesh_fixed_t): which of the
 * mesh's faces, and the colour of one with no texture, its light in it. */
typedef struct mesh_fixed_face {
    /** The face, under the mesh's polygons_count. */
    uint16_t polygon;
    /** What goes in CMDCOLR for a face with no texture; one with it takes its attribute's. */
    uint16_t color;
} __aligned(4) mesh_fixed_face_t;

/** The faces of a frame that are seen, the first drawn first (mesh_fixed_t). */
typedef struct mesh_fixed_list {
    /** The faces, back to front. */
    const mesh_fixed_face_t *faces;
    /** How many. */
    uint32_t count;
} mesh_fixed_list_t;

/** A model as it is seen from one side (#1048): for each of its frames the
 * faces that are seen, in the order they are drawn in and lit. satasset's mesh
 * format writes it (VIEW and FIXED) and render_fixed_xform and
 * render_frame_fixed_xform draw it. The lists are right while the camera is, in
 * the model's own axes, within the range they were made for, which is told
 * here: how far it is from the Y axis, how high, and how much it has turned
 * round that axis, from +Z to +X. */
typedef struct mesh_fixed {
    /** A list a frame: one for a still model. */
    const mesh_fixed_list_t *lists;
    /** How many lists. */
    uint32_t count;
    /** The camera's distance from the model's Y axis: the least and the most. */
    fix16_t distance[2];
    /** The camera's Y: the least and the most. */
    fix16_t height[2];
    /** The sine and the cosine of the turn it starts at, and of the one it ends at. */
    fix16_t turn[2][2];
    /** The turn from the first to the second is half of one or more. */
    bool wide;
} mesh_fixed_t;

/** The vectors a program gives the calls that work out a frame of a model of
 * its own making: satasset writes the number as `<SYMBOL>_VECTORS`. */
#define MESH_FRAMES_VECTORS(points, polygons) (((points) * 2) + (polygons))

/** The unit of a model's margin between two levels (mesh_levels_t): 256ths of a
 * threshold. */
#define LEVEL_MARGIN_ONE 256

/** The most point lights a light_mesh_t takes */
#define LIGHT_POINTS_MAX 8

/** The least reach of a point light, one unit in fix16: under it its distances
 * have too few bits */
#define LIGHT_POINT_REACH_MIN ((fix16_t)INT32_C(0x10000))

/** A light with a place and a reach (#958): a torch, a lamp, a fireball.
 * light_mesh_update adds it to a mesh's Gouraud tables */
typedef struct light_point {
    /** Where it is, in the world. */
    fix16_vec3_t position;
    /** How far it reaches, LIGHT_POINT_REACH_MIN or more: at that distance there is none of it left. */
    fix16_t reach;
    /** What it adds to a face it falls straight on from near, 0 to 31 a channel; black is off. */
    rgb1555_t color;
} __aligned(4) light_point_t;

/** The words of a light_mesh_t's weights: four bytes a face and a light. */
#define LIGHT_MESH_WEIGHTS(faces, lights) ((faces) * (lights))

/** A mesh in one place with point lights on it (#958): the tables of its faces
 * and what each light gives them, kept from a frame to the next. light_mesh_init
 * fills it, and the fields are libmic3d's */
typedef struct light_mesh {
    /** The mesh with the tables of its own, as light_mesh_xform draws it while a light is on it. */
    mesh_t mesh;
    /** The program's mesh. */
    const mesh_t *source;
    /** The tables without point lights, or NULL. */
    const vdp1_gouraud_table_t *gourauds;
    /** The program's memory: an attribute a face. */
    attribute_t *attributes;
    /** The program's memory: a word a face and a light, a byte a corner. */
    uint32_t *weights;
    /** Each light as it was last worked out, in the mesh's axes. */
    light_point_t points[LIGHT_POINTS_MAX];
    /** How many lights there are. */
    uint32_t points_count;
    /** A bit a light: it was on the mesh when last worked out. */
    uint32_t touched;
    /** The faces' tables, in VDP1 VRAM. */
    vdp1_vram_t vram_base;
    /** gourauds has a table a face, light_mesh_base_lights_set's. */
    bool own_tables;
} __aligned(4) light_mesh_t;

/** One of a model's levels of detail (#705): the mesh, and how small the model
 * gets on the screen before the next one takes its place */
typedef struct mesh_level {
    /** The mesh drawn at this level. */
    const mesh_t *mesh;
    /** The fewest dots the model is across for this level: under them the next
     * one is drawn, and under the last's nothing is. 0 for a last level that is
     * drawn however far. */
    uint16_t dots;
} mesh_level_t;

/** A model's levels of detail (#705), the finest first, for
 * render_levels_xform. */
typedef struct mesh_levels {
    /** The levels, the finest first, each with fewer dots than the one before. */
    const mesh_level_t *levels;
    /** How many there are, 1 to 254. */
    uint8_t count;
    /**
     * How far over a level's dots the model must grow before it goes back to
     * that level from a coarser one, in LEVEL_MARGIN_ONE-ths of them, so that a
     * model at a threshold doesn't change every frame: 32 is an eighth.
     */
    uint8_t margin;
} mesh_levels_t;

/** An object: its meshes and the number of them. */
typedef struct object {
    /** The array of meshes that make up the object. */
    mesh_t *meshes;
    /** The number of meshes in the object. */
    uint32_t mesh_count;
} __aligned(4) object_t;

/** A picture: image data with its dimensions and palette reference. */
typedef struct picture {
    /** Pointer to the picture's image data. */
    const void *data;
    /** The size of the picture data. */
    uint16_t data_size;
    /** The width of the picture. */
    uint16_t width;
    /** The height of the picture. */
    uint16_t height;
    /** The picture's palette index. */
    uint16_t palette_index;
} picture_t;

static_assert(sizeof(picture_t) == 12);

/** A texture: its location and size in VDP1 VRAM. */
typedef struct texture {
    /** The VRAM index of the texture. */
    uint16_t vram_index;
    /** The size of the texture. */
    uint16_t size;
} texture_t;

static_assert(sizeof(texture_t) == 4);

/** A piece is drawn with a character of its own, whose width is a multiple of
 * 8 dots (VDP1 User's Manual ST-013-R3, §6.6, page 104), so the widest
 * character, 504 dots, has 63 columns at most: libmic3d holds a row of a
 * face's points on the stack while it draws it, so it takes fewer, and stops
 * on an assert past them, when tlist_pieces_make is asked for more or a face
 * is drawn with more, however its texture_pieces_t was filled (#375). Rows
 * have no limit of their own: two rows of points are held, however many */
#define TEXTURE_PIECES_COLUMNS_MAX 8

/** A lookup table of a group of lamps (#1010), as satasset writes them in
 * `<symbol>_lamps_<group>`: where it is, what the group's light gives the faces
 * drawn with it, and its colours with the group at its most. lamp_group_set
 * (mic3d.h) writes it for a level */
typedef struct lamp_table {
    /** Its place in VDP1 VRAM, in CMDCOLR's 8 bytes, counted from the start of `<symbol>_characters`. */
    uint16_t vram_index;
    /** The part of the colours that is the group's, a channel, 0 to 31. */
    rgb1555_t light;
    /** The 16 colours; one of 0 is the transparent code. */
    rgb1555_t colors[16];
} lamp_table_t;

static_assert(sizeof(lamp_table_t) == 36);

/** The most of a group's level: its lamps lit as satasset baked them */
#define LAMP_LEVEL_MAX 256

/** A texture's character cut in pieces of one size, for a face drawn as
 * columns x rows faces, each with its own piece (#147). They follow one
 * another in VDP1 VRAM down each column, the left column first, stride 8-byte
 * units from one to the next: vram_index and size are the first piece's, as
 * texture_t's. With columns or rows 0 the texture has no pieces */
typedef struct texture_pieces {
    /** The VRAM index of the first texture piece. */
    uint16_t vram_index;
    /** The size of the first texture piece. */
    uint16_t size;
    /** The distance in 8-byte units from one piece to the next in the same column. */
    uint16_t stride;
    /** The number of columns of pieces; 0 means no pieces. */
    uint8_t columns;
    /** The number of rows of pieces; 0 means no pieces. */
    uint8_t rows;
} texture_pieces_t;

static_assert(sizeof(texture_pieces_t) == 8);

/** A palette: its data and size. */
typedef struct palette {
    /** Pointer to the palette's data. */
    const void *data;
    /** The size of the palette data. */
    uint16_t data_size;
} palette_t;

static_assert(sizeof(palette_t) == 8);

#endif /* !_MIC3D_TYPES_H_ */
