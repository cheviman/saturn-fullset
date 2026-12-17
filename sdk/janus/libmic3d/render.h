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

typedef struct pipeline {
    attribute_t attribute;
    polygon_t polygon;
    int16_vec2_t screen_points[4];
    int16_t z_values[4];
    clip_flags_t clip_flags[4];
    clip_flags_t and_flags;
    clip_flags_t or_flags;
    /* The face is seen from its back (a PLANE_TYPE_DOUBLE face whose corners
     * the back face test would cull), set before its corners are turned and
     * read by one light's level (shade.c, #580): only while a mesh is shaded
     * and that rule is on */
    bool back_seen;
} __aligned(16) pipeline_t;

typedef struct render {
    /* Pools */
    struct {
        int16_vec2_t *screen_points_pool;
        int16_t *z_values_pool;
        fix16_t *depth_values_pool;
        vdp1_cmdt_t *cmdts_pool;
    };

    /* Settings */
    struct {
        camera_type_t camera_type;
        render_cpus_t cpus;
        /* The distance from the eye to the screen in units, which the near
         * and far planes are taken from, and in the dots of the display's
         * finer way, which the projection divides by depth, as the
         * orthographic camera's size is (#111) */
        fix16_t view_distance;
        fix16_t screen_distance;
        fix16_t near;
        fix16_t far;
        fix16_t ortho_size;
        fix16_t subdivide_distance;
        int32_t sort_scale;
        fix16_t depth_scale;
        fix16_t depth_offset;
        /* The depth cue (#574, render_depth_cue_set): the CMDGRDA of level
         * 0's table, how many levels, and the distances in front of the eye
         * of the first level's end and the last's start, in units */
        uint16_t depth_cue_slot;
        uint32_t depth_cue_count;
        fix16_t depth_cue_near;
        fix16_t depth_cue_far;
        /* The levels by a shift (#580, render_depth_cue_shift_set) in place
         * of the even spread: 2^levels_log2 levels over 2^range_log2 lists */
        bool depth_cue_by_shift;
        uint32_t depth_cue_range_log2;
        uint32_t depth_cue_levels_log2;
    };

    /* The display mode (#111), and what the program last set of what depends
     * on it, to work that out again when the mode changes: sort_count is 0
     * until render_sort_depth_set */
    struct {
        display_t display;
        /* Half the screen: a point past it is off the screen, its origin the
         * centre */
        int32_t clip_x;
        int32_t clip_y;
        angle_t fov_angle;
        fix16_t ortho_scale;
        uint32_t near_level;
        uint32_t far_level;
        uint16_t sort_count;
    };

    /* Rendering */
    struct {
        const mesh_t *mesh;
        const fix16_mat43_t *world_matrix;
        pipeline_t *pipeline;
        render_flags_t render_flags;
        vdp1_cmdt_t *cmdts;
        /* One past the last command that fits (#372), worked out at the
         * frame's first command */
        vdp1_cmdt_t *cmdts_end;
        /* The character of the piece being drawn, NULL for a whole face,
         * whose character is its texture slot's (#147) */
        const texture_t *piece_texture;
        /* The commands the last render_end gave the VDP1, which
         * render_cmdt_count_get answers (#417) */
        uint32_t last_cmdt_count;
        /* The depth cue's for the mesh being drawn (shade.c): the sort list
         * of its near distance, and the levels a sort list is, in fix16 */
        int32_t depth_cue_key;
        fix16_t depth_cue_step;
    };

    /* Matrices */
    struct {
        fix16_mat43_t *camera_matrix;
        fix16_mat43_t *view_matrix;
    };

    /* Sorting */
    struct {
        vdp1_cmdt_t *sort_cmdt;
        vdp1_link_t sort_link;
    };
} __aligned(4) render_t;

/* Divides with the DIVU (render_perspective_set): not from an interrupt handler (cpu/divu.h). */
void __render_init(void);
int32_t __render_depth_normalize(fix16_t z);

extern void __render_single(const sort_single_t *single);

#endif /* _MIC3D_RENDER_H_ */
