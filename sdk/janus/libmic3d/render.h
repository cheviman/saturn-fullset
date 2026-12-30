/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_RENDER_H_
#define _MIC3D_RENDER_H_

#include <sys/cdefs.h>

#include <gamemath/fix16.h>

#include "mic3d/types.h"

#include "display.h"
#include "gst.h"
#include "sort.h"

#define RENDER_FLAG_TEST(x) ((__state.render->render_flags & __CONCAT(RENDER_FLAGS_, x)) == __CONCAT(RENDER_FLAGS_, x))

/* CMDSIZE: the character's width over 8 in bits 13-8, its height in bits 7-0
 * (VDP1 User's Manual ST-013-R3, §6.6, page 104) */
#define SIZE_WIDTH_SHIFT       8
#define SIZE_WIDTH_MASK        0x3F
#define SIZE_WIDTH_UNIT        8
#define SIZE_HEIGHT_MASK       0xFF

/* A Gouraud table's entry: 5 bits a channel, red in bits 4-0, green 9-5,
 * blue 14-10 (VDP1 User's Manual ST-013-R3, Gouraud Shading Processing,
 * page 64, Table 5.3); bit 15 set as light.c sets it */
#define COLOR_CHANNELS     3
#define COLOR_CHANNEL_BITS 5
#define COLOR_CHANNEL_MASK 0x1F
#define COLOR_CHANNEL_MAX  31
#define COLOR_MSB          0x8000

/* CMDPMOD colour calculation bit 2: Gouraud shading on (VDP1 User's Manual
 * ST-013-R3, §6.4 Color Calculation, page 93) */
#define PMOD_GOURAUD       0x0004
/* Bit 0, half of the background: shadow and half-transparency, which work with
 * what the frame buffer has (the same section) */
#define PMOD_HALF_BACKGROUND 0x0001
/* Bit 1, half of the original graphic: half-luminance, and with bit 0
 * half-transparency. Bit 15, MSB ON (the same section, and §6.3 CMDPMOD) */
#define PMOD_HALF_ORIGINAL 0x0002
#define PMOD_MSB_ON        0x8000

/* CMDPMOD bit 11, Pclp: the VDP1 doesn't work out whether the part needs
 * clipping (VDP1 User's Manual ST-013-R3, §6.3 CMDPMOD) */
#define PMOD_PRE_CLIPPING_DISABLE 0x0800
/* CMDPMOD's Clip and Cmod, bits 10 and 9 (ST-013-R3 §6.3, page 84), and the
 * first alone: drawn inside the user clipping coordinates */
#define PMOD_USER_CLIPPING_MASK 0x0600
#define PMOD_USER_CLIPPING_INSIDE 0x0400

/* CMDGRDA holds its Gouraud table's address in VDP1 VRAM over 8 (VDP1 User's
 * Manual ST-013-R3, §8.3, Figure 8.3, page 142: "Gouraud shading table/8H") */
#define CMDT_ADDRESS_UNIT  8

typedef enum clip_bitmap {
    CLIP_BIT_LEFT   = 0,
    CLIP_BIT_RIGHT  = 1,
    CLIP_BIT_TOP    = 2,
    CLIP_BIT_BOTTOM = 3
} clip_bitmap_t;

typedef enum clip_flags {
    CLIP_FLAGS_NONE   = 0,
    CLIP_FLAGS_LEFT   = 1 << CLIP_BIT_LEFT,
    CLIP_FLAGS_RIGHT  = 1 << CLIP_BIT_RIGHT,
    CLIP_FLAGS_TOP    = 1 << CLIP_BIT_TOP,
    CLIP_FLAGS_BOTTOM = 1 << CLIP_BIT_BOTTOM,

    CLIP_FLAGS_LR     = CLIP_FLAGS_LEFT | CLIP_FLAGS_RIGHT,
    CLIP_FLAGS_TB     = CLIP_FLAGS_TOP  | CLIP_FLAGS_BOTTOM
} clip_flags_t;

/* Where a point of a mesh is against what a face is tested for, worked out once
 * with the point (render.c, _point_past) and not again for each face
 * that has it (#928). Bits 0 to 3 are clip_flags_t's */
typedef enum outcode {
    OUTCODE_NONE      = 0,
    /* Past a side of the screen: clip_flags_t's four */
    OUTCODE_SIDES     = CLIP_FLAGS_LR | CLIP_FLAGS_TB,
    /* Past the last sort list */
    OUTCODE_FAR       = 1 << 4,
    /* Its face is cut before anything else: the point is before the first sort
     * list, so it may have no screen point, or past the coordinates the VDP1
     * takes (#112, #142) */
    OUTCODE_CUT       = 1 << 5,
    /* Before the near plane as the cut tells it (_clip_distance), which rounds
     * apart from the sort list */
    OUTCODE_NEAR      = 1 << 6,
    /* On the screen's plane, past the limit the program set (render_guard_set,
     * #1124) */
    OUTCODE_INNER     = 1 << 7,
    /* Far enough past a side of the screen that nothing the cut makes between
     * points past the same side can be on it, a point behind the eye too */
    OUTCODE_OFF_SHIFT = 8,
    OUTCODE_OFF       = OUTCODE_SIDES << OUTCODE_OFF_SHIFT
} outcode_t;

/* A point's depth, in the work area's depth_values: the sort list its depth
 * goes to, which orders raw as it orders z, and its outcode_t. The OR of a
 * face's four raws tells whether any corner is past something, and the AND
 * whether all are */
typedef union depth_value {
    struct {
        int16_t z;
        uint16_t outcode;
    };

    uint32_t raw;
} __aligned(4) depth_value_t;

/* A point on the screen, whole: a face moves its corners to the command table
 * without taking x from y */
typedef union screen_point {
    int16_vec2_t point;
    uint32_t raw;
} __aligned(4) screen_point_t;

/* A part of the screen, in dots from its centre, its sides in it */
typedef struct window {
    int16_t left;
    int16_t right;
    int16_t top;
    int16_t bottom;
} window_t;

/* The face that is being cut, or drawn as pieces: what _face_run hands to
 * _pipeline_near_clip and _pipeline_subdivide. The rest of a face goes from the
 * points to its command table in registers (#928) */
typedef struct split_face split_face_t;
struct faces;
struct subdivide_auto;
struct subdivide_auto_ops;

typedef struct pipeline {
    polygon_t polygon;
    /* The face is seen from its back (a PLANE_TYPE_DOUBLE face whose corners
     * the back face test would cull), read by one light's level (shade.c,
     * #580): only while a mesh is shaded and that rule is on */
    bool back_seen;
    /* The corners being cut have a colour each: the lights' or the face's own
     * Gouraud table's */
    bool corners_colored;
    /* The character of the piece being drawn, NULL for a whole face, whose
     * character is its texture slot's (#147) */
    const texture_t *piece_texture;
    /* On the slave (#1014, slave.h), where the next quad of the face goes, and
     * the end of the records its quads may take, one of them kept for each
     * face after it: NULL on the master. And what that end is worked out from:
     * the end of its records and of its faces */
    split_face_t *record;
    split_face_t *records_end;
    split_face_t *records_limit;
    const polygon_t *polygons_end;
    /* The mesh's faces (slave.h) */
    const struct faces *faces;
    /* The pieces libmic3d picked for the face (#959, subdivide.h), and what
     * the master has to do for them, SUBDIVIDE_NOTE_NONE or not */
    uint32_t note;
    texture_pieces_t auto_pieces;
} __aligned(16) pipeline_t;

typedef struct render {
    /* In the order they are read (#1018), a cache line's 16 bytes each group: a
     * trace of the benchmark's cpu and mixed scenes (#703) counted the reads */
    /* Each face's */
    struct {
        const mesh_t *mesh;
        vdp1_cmdt_t *cmdts;
        /* One past the last command that fits (#372), worked out at the
         * frame's first command */
        vdp1_cmdt_t *cmdts_end;
        render_flags_t render_flags;
    };

    /* Each mesh's */
    struct {
        screen_point_t *screen_points_pool;
        depth_value_t *depth_values_pool;
        render_cpus_t cpus;
        fix16_mat43_t *view_matrix;
    };

    /* The depth cue's faces' (#574, render_depth_cue_set): the CMDGRDA of level
     * 0's table, whether the levels go by a shift (#580,
     * render_depth_cue_shift_set) in place of the even spread, how many levels,
     * and for the mesh being drawn (shade.c) the sort list of its near distance
     * and the levels a sort list is, in fix16 */
    struct {
        uint16_t depth_cue_slot;
        bool depth_cue_by_shift;
        uint32_t depth_cue_count;
        int32_t depth_cue_key;
        fix16_t depth_cue_step;
    };

    /* What a mesh's points are worked out with. The distance from the eye to
     * the screen in the dots of the display's finer way, which the projection
     * divides by depth, as the orthographic camera's size is (#111) */
    struct {
        camera_type_t camera_type;
        fix16_t screen_distance;
        fix16_t near;
        fix16_t ortho_size;

        int32_t sort_scale;
        fix16_t depth_scale;
        fix16_t depth_offset;
        /* Half the screen: a point past it is off the screen, its origin the
         * centre */
        int32_t clip_x;

        int32_t clip_y;
        /* How far from the eye's axis a point is off a side of the screen for
         * OUTCODE_OFF, a unit in front of the eye: x's and y's (#928) */
        fix16_t off_slope_x;
        fix16_t off_slope_y;
        fix16_mat43_t *camera_matrix;
    };

    struct {
        pipeline_t *pipeline;
        const fix16_mat43_t *world_matrix;
        fix16_t subdivide_distance;
        vdp1_cmdt_t *cmdts_pool;
    };

    /* The display mode (#111) */
    display_t display;

    /* A frame's or a setting's from here on. The depth cue's distances in front
     * of the eye of the first level's end and the last's start, in units, and
     * its levels by a shift: 2^levels_log2 levels over 2^range_log2 lists */
    struct {
        fix16_t depth_cue_near;
        fix16_t depth_cue_far;
        uint32_t depth_cue_range_log2;
        uint32_t depth_cue_levels_log2;
    };

    struct {
        /* The distance from the eye to the screen in units, which the near and
         * far planes are taken from */
        fix16_t view_distance;
        fix16_t far;
        /* The guard planes a cut face is cut by (render.c, CLIP_GUARD): the
         * perspective camera's slope, and how far from the eye's axis the
         * orthographic camera's are, CLIP_GUARD_NONE without them */
        fix16_t guard_slope;
        fix16_t guard_reach;
        /* The distance from the origin, on each axis, up to which a face's
         * corners are cut in 32 bits (#964, render.c CLIP_SPAN_MAX), a power of
         * two, or 0 for none: each camera's */
        uint32_t guard_slope_limit;
        uint32_t guard_reach_limit;
    };

    /* What the program last set of what depends on the display mode, to work
     * that out again when the mode changes: sort_count is 0 until
     * render_sort_depth_set */
    struct {
        angle_t fov_angle;
        /* render_view_distance_set's, in the mode's dots, or 0 when fov_angle
         * gives the distance */
        fix16_t given_distance;
        fix16_t ortho_scale;
        uint32_t near_level;
        uint32_t far_level;
        uint16_t sort_count;
    };

    /* The commands the last render_end gave the VDP1, which
     * render_cmdt_count_get answers (#417) */
    uint32_t last_cmdt_count;

    /* Sorting */
    struct {
        vdp1_cmdt_t *sort_cmdt;
        vdp1_link_t sort_link;
    };

    /* render_two_lists_set's (#1142), and the half of the region the next
     * frame's list goes to, 0 or 1 */
    bool two_lists;
    uint8_t list_place;

    /* A list sent with render_list_send and not called yet, which
     * render_list_call, in an interrupt maybe, clears; the change's mode for
     * it; and the pool's transfer not waited for yet */
    volatile bool list_pending;
    vdp_sync_mode_t list_mode;
    bool pool_sending;

    /* render_subdivide_auto_set's (#959), or NULL, and what is asked of it */
    struct subdivide_auto *subdivide_auto;
    const struct subdivide_auto_ops *subdivide_ops;

    /* What the frame's list goes through in place of __sort_iterate when some of
     * it was drawn in a portal (occlude.c, #1016), or NULL: it returns how many
     * of the frame's commands it left out. A program without portals links none
     * of it (#1021) */
    uint32_t (*windows_iterate)(void);

    /* What render_end does to the tables render_cmdts_take gave the program
     * before it links them, or NULL (#1145): a program that takes none links
     * none of it */
    void (*taken_fix)(void);

    /* How far from the middle of the screen a corner may be: what the program
     * set (render_guard_set, #1124), and what is in force on each axis in this
     * display mode, INNER_GUARD_NONE (render.c) for no limit but the command's
     * own */
    uint32_t guard_dots;
    int16_vec2_t inner_guard;

    /* The row the clear polygon ends at, not painted (render_clear_end_set,
     * #1177): the display's height unless the program set another in this
     * display mode */
    uint16_t clear_end;

    /* The depth cue's table of colours (#1141, render_depth_cue_colors_set),
     * depth_cue_count entries a row, or NULL for the Gouraud tables. Last, so
     * that no member a program that doesn't set it reads moves */
    const rgb1555_t *depth_cue_colors;
} __aligned(16) render_t;

/* Divides with the DIVU (render_perspective_set): not from an interrupt handler (cpu/divu.h). */
void __render_init(void);
int32_t __render_depth_normalize(fix16_t z);
/* The projection worked out again if the program changed the display mode, for
 * what reads it outside render.c (#705). With the DIVU then, as every call
 * that draws */
void __render_display_check(void);
/* Waits for render_list_send's transfer of the pool (#1142): called before
 * anything writes the pool */
void __render_list_pool_wait(void);
/* How many commands the frame has */
uint32_t __render_cmdts_count_get(void);
/* The screen point of one in view space (cull.h's __cull_view_place), in front
 * of the eye: the one a mesh's point there gets. With the DIVU */
int16_vec2_t __render_view_point_project(const fix16_vec3_t *view);
/* What render_mesh_xform does of a mesh that is seen (cull.h's __cull_mesh_seen):
 * frames.c asks by itself, before it works out the points (#1047) */
void __render_mesh_draw(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
/* What render_fixed_xform does of one that is seen (fixed.c, #1048) */
void __render_fixed_draw(const mesh_t *mesh, const mesh_fixed_list_t *list,
    const fix16_mat43_t *world_matrix);
/* The four corners of what a command draws: its own vertices, or box */
const int16_vec2_t *__render_cmdt_corners_get(const vdp1_cmdt_t *cmdt,
    int16_vec2_t *box);
/* A new command that sets the VDP1's user clipping coordinates to a window */
vdp1_cmdt_t *__render_window_cmdt_make(const window_t *window);

#endif /* _MIC3D_RENDER_H_ */
