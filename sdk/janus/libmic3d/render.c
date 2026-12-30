/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include <cpu/cache.h>
#include <cpu/divu.h>
#include <cpu/intc.h>
#include <cpu/registers.h>

#include <gamemath/fix16.h>

#include "internal.h"
#include "subdivide.h"

#define NEAR_LEVEL_MIN 1U
#define NEAR_LEVEL_MAX 8U
#define FAR_LEVEL_MIN  1U
#define FAR_LEVEL_MAX  3U

#define ORDER_SYSTEM_CLIP_COORDS_INDEX 0
#define ORDER_LOCAL_COORDS_INDEX       1
#define ORDER_CLEAR_POLYGON_INDEX      2
#define ORDER_SUBR_INDEX               2
#define ORDER_DRAW_END_INDEX           3
#define ORDER_INDEX                    4
/* render_two_lists_set's (#1142): the command region's tables after those, cut
 * in two halves, a list each */
#define RENDER_LISTS                   2

/* The command table limit's assert's message (#372): the longest of its three,
 * "vdp1_vram_partitions_set's N command tables hold N commands, N asked", is
 * 62 characters and three counts of up to 10 digits (a uint32_t), and the
 * terminator */
#define CMDTS_LIMIT_MESSAGE_SIZE 96

#define MATRIX_INDEX_CAMERA 0
#define MATRIX_INDEX_VIEW   1

/* With RENDER_CPUS_SPLIT a mesh's points are the master's first half
 * (CONFIG_MIC3D_SPLIT_POINTS_SHARE), rounded up, and the slave's the rest (#115): both work out their part at
 * the same time. Then the faces (#871): the slave takes the last half of
 * them (CONFIG_MIC3D_SPLIT_FACES_SHARE), rounded down and at most CONFIG_MIC3D_SPLIT_FACES_COUNT, the master
 * the rest, and the master joins the slave's after its own, in face order,
 * so the command list is the one the master alone makes. A mesh of one point,
 * or one face, has no second half, so it is the master's alone. No bigger
 * bound is guessed: on the native the hand-off costs about the work of 9 lit
 * points or 16 unlit ones (docs/decisions.md), and a program that splits only
 * its big meshes sets render_cpus_set mesh by mesh */
/*? Where the hand-off starts to pay is not measured on the console. The
 *? native emulates the data cache since 29-11 (#116), which a point's work
 *? and the hand-off's purges both lean on */
#define SPLIT_POINTS_MIN   2
#define SPLIT_FACES_MIN    2
/* The slave's part of so many points or faces, share in 256ths (config.h,
 * #883): what the slave has left over is the master's */
#define SPLIT_SHARE(count, share) (((count) * (uint32_t)(share)) / 256)
static_assert((CONFIG_MIC3D_SPLIT_POINTS_SHARE > 0) &&
    (CONFIG_MIC3D_SPLIT_POINTS_SHARE < 256));
static_assert((CONFIG_MIC3D_SPLIT_FACES_SHARE >= 0) &&
    (CONFIG_MIC3D_SPLIT_FACES_SHARE < 256));
static_assert(CONFIG_MIC3D_SPLIT_RECORDS_COUNT >=
    CONFIG_MIC3D_SPLIT_FACES_COUNT);

/* The near clip (#112). A face with a corner before the near plane is cut
 * in view space, where z is negative in front and w = -z is the distance in
 * front of the eye, by the near plane w >= near and by four guard planes
 * that keep every corner it projects inside the coordinates the VDP1 takes:
 * a corner on the near plane projects at d / near = 2^(level + 1) times its
 * x and y (render_near_level_set), 256 at the default level, or twice that
 * where the mode's dots are half as wide or as tall (#111), so a floor four
 * units from the eye's axis would already be past them. What is left, three
 * to nine corners of a flat face, goes out as a fan of quads from its first. A face
 * entirely in front with a corner past those coordinates, close to the eye
 * and off to the side, is cut the same way, the near plane leaving it whole
 * (#142) */

/* The orthographic camera (#145) cuts by the same near plane, w >= near, but
 * its projection does not divide by depth: a point goes to s x and -s y,
 * s = render->ortho_size (__points_xform), so a corner before the near plane,
 * or behind the eye, has a screen point all the same, and the guard planes
 * are not k w but the planes x = +-G / s and y = +-G / s, parallel to the
 * eye's axis. A face is cut by them as the perspective camera's is, in the
 * same order, the near plane first */

/* A vertex coordinate is 11 bits of two's complement, -1024..1023 (VDP1
 * User's Manual ST-013-R3, §6.7 CMDXA~CMDYD, page 105, the note under Table
 * 6.6). The guard planes keep |d x / w| and |d y / w| within one pixel of
 * it: the corner's coordinate is floored from fix16 */
/*? Whether the VDP1 reads more bits than the manual's 11 is not measured on
 *? the console */
#define VDP1_VERTEX_MAX    1023
#define CLIP_GUARD         (VDP1_VERTEX_MAX - 1)
/* The same range moved to 0..2047, the eleven low bits: a coordinate plus
 * VDP1_VERTEX_BIAS is inside when, unsigned, it is no more than
 * VDP1_VERTEX_MASK (#142) */
#define VDP1_VERTEX_BIAS   (VDP1_VERTEX_MAX + 1)
#define VDP1_VERTEX_MASK   ((2 * VDP1_VERTEX_BIAS) - 1)

/* OUTCODE_OFF's dots past a side of the screen (render.h, #928). A face whose
 * corners are all that far past the same side is dropped before the cut, whose
 * quads would all be: the cut makes a corner between two others, so past the
 * side as they are but for its rounding, one of fix16's steps a coordinate a
 * plane (under a tenth of a dot at the near plane, 512 dots a unit at most),
 * and the projection's, a quotient's step times the coordinate (half a dot at
 * 32768 units), and a screen point is floored to a whole dot. That is under two
 * dots, so the list is the same with the test and without it */
#define OFF_MARGIN         3

/* Under this distance to the screen, in raw fix16, its slopes can be past
 * fix16's 32768: no point before the near plane is told off then */
#define OFF_DISTANCE_MIN   (VDP1_VERTEX_MAX + 1)

/* The orthographic guard planes' G / s is the fix16 quotient (G << 32) / s
 * of the CPU's divider, past int32_t when s, as its raw fix16, is 2 G or
 * less: there no point fix16 holds projects past G (|s x| < 2 G / 65536 *
 * 32768 = G), so the face is cut by the near plane alone (#145) */
#define ORTHO_SIZE_UNGUARDED (2 * CLIP_GUARD)

/* The planes in the order the face is cut by them; the projection of the
 * test (sdk/tests/projection.py, view_planes) cuts in the same order, so its
 * corners come out in the same order */
#define CLIP_GUARD_X_MAX   (1U << 3) /* x <= k w */
#define CLIP_GUARD_X_MIN   (1U << 2) /* x >= -k w */
#define CLIP_GUARD_Y_MAX   (1U << 1) /* y <= k w */
#define CLIP_GUARD_Y_MIN   (1U << 0) /* y >= -k w */

/* render->guard_reach when no point fix16 holds reaches the guard planes: a
 * guard of theirs is never 0, G over 32768 at least */
#define CLIP_GUARD_NONE    0

/* The planes a face is cut by, the near one and the guard ones */
#define CLIP_PLANES        5

/* A face is cut in 32 bits while every distance it works out fits: the reach
 * of a guard plane less a coordinate, and, for an edge's cut, the difference
 * of two of them, under 2^31 when each is under this, 2^30 (#964) */
#define CLIP_SPAN_MAX      (1U << 30)
/* The most the limit of a face cut in 32 bits is: half of CLIP_SPAN_MAX, so
 * the near plane's distances are under it too */
#define CLIP_LIMIT_MAX     (CLIP_SPAN_MAX / 2)

/* The inner guard, the limit the program sets (render_guard_set, #1124), an
 * axis: the screen's own side is the least on each. The frame's commands are
 * worked out and written as without it, and one with a corner past it is noted
 * (_inner_note) and becomes what is left of it within the limit when its mesh's
 * faces are done (_inner_notes_cut): cut on the screen, in whole dots, after its
 * culls and with its depth, so which faces are drawn and which is on top stay
 * the same. Moving the guard planes in instead, which cut in view
 * space before the culls, does change them: a face of which a corner is past
 * the far level is left out whole and its pieces aren't, each piece has a
 * depth of its own, and the depth cue's level with it, and
 * render_fixed_xform leaves out a face that has to be cut (docs/decisions.md) */

/* No limit but the command's: no corner that gets here is past it, the
 * coordinates it takes being -1024..1023 */
#define INNER_GUARD_NONE   VDP1_VERTEX_BIAS
static_assert(RENDER_GUARD_MAX == CLIP_GUARD);

/* The corners the limit leaves of a quad, at most: each of its four sides
 * leaves out one corner or more of what it cuts and makes two, one more at most
 * (sdk/tests/mic3d_clip.py has every quad of a small grid) */
#define INNER_SIDES        4
#define INNER_CORNERS_MAX  (POLYGON_CORNERS + INNER_SIDES)
/* The quads they make, a fan from the first: the command's own, and the ones
 * its cut adds */
#define INNER_QUADS_MAX    ((INNER_CORNERS_MAX - 1) / 2)
#define INNER_SPARES       (INNER_QUADS_MAX - 1)

/* The commands a CPU has noted for the cut and not cut yet (_inner_note): a
 * command more waits for no more than these to be cut */
#define INNER_NOTES_MAX    15
typedef struct inner_notes {
    uint32_t count;
    uintptr_t notes[INNER_NOTES_MAX];
} __aligned(16) inner_notes_t;

static_assert(sizeof(inner_notes_t) == 64);

/* A face drawn as pieces (#147) lerps between its corners, and a difference of
 * two of them fits 32 bits when every coordinate is within -2^30..2^30 - 1
 * (#980): a coordinate plus this, unsigned, is then under 2^31 */
#define PIECES_SPAN_BIAS   (1U << 30)

#define POLYGON_CORNERS    4
/* The sides of a face corner k of it lies on: side k, from it to the next, and
 * the one before */
#define CORNER_SIDES(k)    ((1U << (k)) | (1U << (((k) + 3) & 3)))
#define SIDE_AB            0
#define SIDE_BC            1
#define SIDE_CD            2
#define SIDE_DA            3
/* The corners a cut can make. A flat face crosses each of the five planes
 * twice at most, 10; one whose corners aren't in one plane, more: 20 at most
 * in 120 million faces at random (#962) */
#define CLIP_MADE_MAX      24
/* Two corners made leave out one or more, so a plane adds half of what it makes
 * at most */
#define CLIP_CORNERS_MAX   (POLYGON_CORNERS + (CLIP_MADE_MAX / 2))

/* CMDCTRL bits 11-8, a scaled sprite's zoom point, 0 when it is given by two
 * vertices: the number of the column it is at (1 left, 2 centre, 3 right)
 * plus the row's (4 upper, 8 centre, 12 lower), so bits 9-8 hold the column
 * and bits 11-10 the row, 1 to 3 each (VDP1 User's Manual ST-013-R3, §6.1
 * Zoom Point, page 73, Figure 6.1) */
#define CTRL_ZOOM_COLUMN_SHIFT 8
#define CTRL_ZOOM_ROW_SHIFT    10
#define CTRL_ZOOM_MASK         0x3
#define ZOOM_NEAR_END          1
#define ZOOM_CENTER            2

/* What _face_turn does to a face, as the corner each vertex it sends holds:
 * vertex k is corner k ^ turn. A-B and D-C swapped is k ^ 1, A-D
 * and B-C k ^ 3, and both, one after the other, k ^ 2 (#143) */
#define ORIENT_TURN_NONE   0
#define ORIENT_TURN_LR     1
#define ORIENT_TURN_TB     3

/* A corner of a face being cut: its point in view space and its colour,
 * each channel 0..31 in fix16, carried to the corners the cut makes, and the
 * sides of the face it lies on (#1227) */
typedef struct {
    fix16_vec3_t point;
    fix16_t channels[COLOR_CHANNELS];
    /* A bit a side, A-B, B-C, C-D and D-A from bit 0: a corner of the face
     * lies on the two it joins (CORNER_SIDES), one the cut makes on those
     * both its ends do, none when it is on an edge a plane made. Read only
     * of a textured face's corners */
    uint32_t sides;
} clip_corner_t;

/* A textured face near the eye drawn as pieces (#147). The VDP1 steps a
 * character evenly along a quad's sides, and perspective does not, the more
 * so the more times farther one corner is than another; on a piece of the
 * face that ratio is nearer 1. The face is cut evenly in view space, where
 * its character lies evenly on it, before anything divides by depth, so each
 * piece covers the part of the face its own character is of, and only then
 * does each go through the near plane and the rest. A corner two pieces share
 * is worked out once, so their sides meet. Which way the face looks
 * is told once, from the whole of it as when it is drawn whole: a piece a few
 * dots across can come out turned around, or with no area, once its corners
 * are whole dots, and culling it would leave a hole. The figures are in
 * docs/decisions.md */
/*? A face drawn whole, or cut in other pieces, beside this one doesn't have
 *? the points this one has inside the side they share, and two pieces that
 *? are cut each work out the corner the cut makes on their own side: each is
 *? on it but for fix16 and the floor to whole dots, so a dot could be left out
 *? there. None is in the test's frames (sdk/tests/mic3d/subdivide.py), which
 *? is not a proof */

/* The ends of a side of a face, as the share of it a point is along it */
#define SUBDIVIDE_START FIX16(0.0f)
#define SUBDIVIDE_END   FIX16(1.0f)

/* A point two rows of pieces share: its corner, and, when it is not before
 * the near plane (z_value 0 or more), its screen point */
typedef struct {
    clip_corner_t corner;
    int16_vec2_t screen_point;
    int16_t z_value;
} subdivide_point_t;

static void _render_reset(void);

static inline void _display_check(void);
static void _display_update(void) __noinline;
static void _display_set(void);
static void _perspective_update(void);
static void _orthographic_update(void);
static void _near_update(void);
static void _far_update(void);
static void _sort_depth_update(void);

static void _vdp1_init(void);
static void _two_lists_check(void);
static uint32_t _two_lists_index_get(void);
static void _textures_frame_end(void);
static void _render_end(bool send_only);

static inline void _points_job_mesh_fill(points_job_t *job, uint32_t modes,
    uint32_t first, uint32_t count);
static void _points_job_settings_fill(points_job_t *job);
static void _mesh_xform(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
static void _view_matrix_calculate(const fix16_mat43_t *world_matrix,
    fix16_mat43_t *view_matrix);
static void _view_matrix_halve(fix16_mat43_t *view_matrix,
    display_halved_t halved);

static uint32_t _faces_modes_get(void);
static uint32_t _points_xform(const faces_t *faces);
static inline split_face_t *_face_run(pipeline_t *pipeline,
    const faces_t *faces, uint32_t modes, const polygon_t *polygon,
    const attribute_t *attribute, split_face_t *record);
static inline uint32_t _words_read(const void *words);
static inline void _words_write(void *words, uint32_t pair);
static inline split_face_t *_face_defer(const faces_t *faces,
    const polygon_t *polygon, split_face_t *record);
static split_face_t *_face_split(pipeline_t *pipeline, const faces_t *faces,
    const polygon_t *polygon, const attribute_t *attribute,
    const texture_pieces_t *pieces, split_face_t *record) __noinline;
static void _faces_master(pipeline_t *pipeline, const faces_t *faces,
    uint32_t first, uint32_t end) __noinline;
static void _faces_join(pipeline_t *pipeline, const faces_t *faces);
static inline void _points_project(const points_job_t *job, bool perspective);
static void _point_past(const points_job_t *job, const fix16_vec3_t *p,
    int32_t x, int32_t y, int32_t list, screen_point_t *screen_point,
    depth_value_t *depth_value) __noinline;
static inline uint32_t _outcode_sides(int32_t x, int32_t y, int32_t clip_x,
    int32_t clip_y);
static inline fix16_t _off_reach_calculate(fix16_t slope, fix16_t w);
static inline int32_t _job_depth_normalize(const points_job_t *job,
    fix16_t z);
static inline int16_t _screen_coord_calculate(fix16_t depth_value,
    fix16_t coord);
static inline int32_t _screen_coord_clamp(int32_t coord);

static inline int32_t _depth_normalize(fix16_t z);
static inline int32_t _sprite_coord_hold(int32_t coord);
static inline int32_t _sort_last_list(void);
static int16_t _depth_min_calculate(const int16_t *z_values);

static inline bool _face_backface_cull_test(uint32_t a, uint32_t b, uint32_t c,
    uint32_t d);
static inline uint32_t _face_depth_calculate(sort_type_t sort_type,
    uint32_t a, uint32_t b, uint32_t c, uint32_t d);
static bool _vertex_range_test(const int16_vec2_t *screen_points);

static void _pipeline_note_give(pipeline_t *pipeline,
    const attribute_t *attribute);
static inline void _subdivide_note_give(uint32_t texture, uint32_t draw_mode,
    uint32_t note);
static const texture_pieces_t *_pipeline_pieces_get(
    pipeline_t *pipeline, uint32_t polygon_index, bool cut);
static void _pipeline_subdivide(pipeline_t *pipeline,
    uint32_t polygon_index,
    const texture_pieces_t *pieces);
static inline void _subdivide_row(const pipeline_t *pipeline,
    const clip_corner_t *corners,
    uint32_t columns, fix16_t v, subdivide_point_t *points, bool far);
static void _subdivide_row_calculate(const pipeline_t *pipeline,
    const clip_corner_t *corners,
    uint32_t columns, fix16_t v, subdivide_point_t *points);
static void _subdivide_row_calculate_far(const pipeline_t *pipeline,
    const clip_corner_t *corners,
    uint32_t columns, fix16_t v, subdivide_point_t *points) __noinline
    __attribute__((cold));
static void _subdivide_piece_emit(pipeline_t *pipeline,
    uint32_t polygon_index,
    subdivide_point_t *upper, subdivide_point_t *lower);

static void _guard_update(void);
static inline bool _inner_point_past(int16_vec2_t guard, int32_t x, int32_t y);
static bool _inner_points_past(int16_vec2_t guard, const int16_vec2_t *points);
static bool _inner_quad_test(uint32_t control, uint32_t draw_mode,
    const int16_vec2_t *points);
static uint32_t _inner_corners_cut(int16_vec2_t guard, int16_vec2_t *points,
    uint16_t *colors) __noinline;
static void _inner_command_cut(vdp1_cmdt_t *cmdt, split_face_t *record,
    split_face_t *spare) __noinline;
static void _inner_notes_cut(inner_notes_t *notes, bool on_slave) __noinline;
static void _inner_note(inner_notes_t *notes, bool on_slave, uintptr_t note);
static void _inner_notes_drop(const split_face_t *first);
static vdp1_cmdt_t *_inner_piece_note(pipeline_t *pipeline, int32_t depth,
    split_face_t **record_at) __noinline;
static vdp1_cmdt_t *_inner_face_note(pipeline_t *pipeline,
    const faces_t *faces, const polygon_t *polygon,
    const attribute_t *attribute, split_face_t **record_at) __noinline;
static const volatile uint16_t *_gouraud_table_at(vdp1_vram_t address);

static void _pipeline_near_clip(pipeline_t *pipeline, uint32_t polygon_index);
static uint32_t _clip_corners_project(const pipeline_t *pipeline,
    const clip_corner_t **corners,
    clip_corner_t *made, int16_vec2_t *screen_points, int16_t *z_values);
static bool _clip_backface_cull_test(const int16_vec2_t *screen_points,
    uint32_t count);
static void _clip_fan_emit(pipeline_t *pipeline,
    uint32_t polygon_index,
    const clip_corner_t * const *corners, const int16_vec2_t *screen_points,
    const int16_t *z_values, uint32_t count);
static bool _clip_quad_choose(const clip_corner_t * const *corners,
    const int16_vec2_t *screen_points, uint32_t count, uint32_t *quad);
static void _clip_quad_emit(pipeline_t *pipeline, uint32_t polygon_index,
    const clip_corner_t * const *corners, const int16_vec2_t *screen_points,
    const int16_t *z_values, uint32_t count, const uint32_t *quad) __noinline;
static void _clip_corners_load(pipeline_t *pipeline,
    uint32_t polygon_index,
    clip_corner_t *corners);
static uint32_t _clip_corners_cut(const pipeline_t *pipeline,
    const clip_corner_t **corners,
    clip_corner_t *made);
static uint32_t _clip_corners_cut_far(const pipeline_t *pipeline,
    const clip_corner_t **corners,
    clip_corner_t *made) __noinline __attribute__((cold));
static uint32_t _clip_plane_cut_far(const clip_corner_t * const *in,
    uint32_t count, const int64_t *distances, const clip_corner_t **out,
    clip_corner_t **made, const clip_corner_t *made_end, bool colored,
    bool textured) __attribute__((cold));
static inline fix16_t _clip_lerp_wide(fix16_t a, fix16_t b, fix16_t t);
static uint32_t _clip_limit_calculate(uint32_t bound);
static uint32_t _clip_plane_cut(const clip_corner_t * const *in,
    uint32_t count, const fix16_t *distances, const clip_corner_t **out,
    clip_corner_t **made, const clip_corner_t *made_end, bool colored,
    bool textured);
static inline uint32_t _clip_corners_place(const clip_corner_t **corners,
    uint32_t count, bool c_inside, bool d_inside);
static inline uint32_t _clip_guards_past(const clip_corner_t * const *corners,
    uint32_t count, bool perspective, fix16_t guard, fix16_t *reaches);
static void _clip_corner_lerp(const clip_corner_t *a, const clip_corner_t *b,
    fix16_t t, clip_corner_t *out, bool colored);
static void _clip_corner_lerp_far(const clip_corner_t *a,
    const clip_corner_t *b, fix16_t t, clip_corner_t *out, bool colored)
    __noinline __attribute__((cold));
static inline void _clip_corner_colors_lerp(const clip_corner_t *a,
    const clip_corner_t *b, fix16_t t, clip_corner_t *out);
static inline uint16_t _clip_corner_entry(const clip_corner_t *corner);
static void _clip_piece_emit(pipeline_t *pipeline,
    uint32_t polygon_index,
    const clip_corner_t * const *corners, const int16_vec2_t *screen_points,
    const int16_t *z_values, const uint32_t *piece);

static const int16_vec2_t *_cmdt_corners_get(const vdp1_cmdt_t *cmdt,
    int16_vec2_t *box);
static int16_t _zoom_side_calculate(uint32_t zoom, int16_t at, int16_t size);

static uint32_t _clip_flags_calculate(const int16_vec2_t *screen_points,
    uint32_t *and_flags, uint32_t *or_flags);

static inline uint32_t _face_turn(uint32_t clip_flags);
static inline uint32_t _face_turn_flips(uint32_t clip_flags);
static inline bool _face_gouraud(const faces_t *faces, bool textured,
    const attribute_t *attribute);
static inline bool _face_cue_takes(uint32_t draw_mode, uint32_t color,
    bool textured);
static void _cmdt_gouraud_turn(vdp1_cmdt_t *cmdt, uint32_t turn);
static uint16_t _gouraud_table_turn(const volatile uint16_t *table,
    uint32_t turn);
static const volatile uint16_t *_gouraud_table_read(gst_slot_t shading_slot);
static const volatile uint16_t *_gouraud_table_at(vdp1_vram_t address);

static uint32_t _cmdts_count_get(void);
static uint32_t _region_cmdts_get(const vdp1_vram_partitions_t *partitions);
static uint32_t _cmdts_limit_get(void);
static void _cmdts_end_update(void) __noinline;
#ifdef DEBUG
static void _cmdts_limit_overrun(uint32_t count) __noreturn;
#endif /* DEBUG */
static inline vdp1_cmdt_t *_cmdts_alloc(void);
static void _cmdts_reset(void);
static inline void _byte_dots_check(uint32_t control, uint32_t draw_mode,
    uint32_t color);
static void _cmdts_insert(vdp1_cmdt_t *cmdt);
static inline uint32_t _face_control_link(uint32_t control);
static vdp1_cmdt_t *_cmdts_run_alloc(uint32_t count);
static void _taken_mark(uint32_t first, uint32_t count);
static void _taken_fix(void);

static void _cpu_divu_ovfi_handler(void);

/* The commands render_cmdts_take gave in this frame, a bit an index of the
 * command tables' pool, and one past the last of them (#1145) */
#define TAKEN_WORD_BITS 32
static uint32_t _taken[(CONFIG_MIC3D_CMDT_COUNT + TAKEN_WORD_BITS - 1) /
    TAKEN_WORD_BITS];
static uint32_t _taken_end;

/* CMDCTRL's END and jump bits, 15 to 12 (VDP1 User's Manual ST-013-R3) */
#define CTRL_END_JUMP_BITS 0xF000
/* Of them, END and the two of the jump mode that say where the VDP1 goes next:
 * 01, to CMDLINK, is jump assign and skip assign. The bit left out, 14, only
 * says whether the command is drawn (same manual, CMDCTRL's JP) */
#define CTRL_END_NEXT_BITS 0xB000

/* CMDPMOD's bit 11, pre-clipping off (ST-013-R3, 6.4) */
#define PMOD_PRE_CLIPPING_DISABLE 0x0800

/* The master's points job, kept filled but for what each mesh sets */
static points_job_t _master_job;
/* And what its faces share */
static faces_t _master_faces;

/* With two lists (#1142) the command table that clears the screen and calls the
 * frame's list is kept here, and goes to VDP1 VRAM with a put, which waits for
 * the list being drawn to end: that list's call is in the table until then. In
 * work RAM-H, which the SCU's DMA reads */
static vdp1_cmdt_t _jump_cmdt;

/* Each CPU's notes for the inner guard's cut (#1124) */
static inner_notes_t _inner_master_notes;
static inner_notes_t _inner_slave_notes;

void
__render_init(void)
{
    workarea_mic3d_t * const workarea = __state.workarea;
    render_t * const render = __state.render;

    render->screen_points_pool = (void *)workarea->screen_points;
    render->depth_values_pool = (void *)workarea->depth_values;
    render->cmdts_pool = (void *)workarea->cmdts;

    render->mesh = NULL;
    render->world_matrix = NULL;

    fix16_mat43_t * const render_matrices = (void *)workarea->render_matrices;

    render->camera_matrix = &render_matrices[MATRIX_INDEX_CAMERA];
    render->view_matrix = &render_matrices[MATRIX_INDEX_VIEW];
    render->pipeline = (void *)workarea->work;
    /* The master's faces go to the command tables, never to records */
    render->pipeline->record = NULL;
    render->pipeline->piece_texture = NULL;
    render->pipeline->note = SUBDIVIDE_NOTE_NONE;
    render->subdivide_auto = NULL;
    render->windows_iterate = NULL;
    render->taken_fix = NULL;

    render->render_flags = RENDER_FLAGS_NONE;
    render->two_lists = false;
    render->list_place = 0;
    render->list_pending = false;
    render->pool_sending = false;
    render->cpus = RENDER_CPUS_MASTER;

    __cull_init();

    render_subdivide_set(RENDER_SUBDIVIDE_NEVER);

    fix16_mat43_identity(render->view_matrix);
    fix16_mat43_identity(render->camera_matrix);

    /* Only where the program raised the DIVU's level (#1198): at 0, as a
     * reset leaves it, the handler would never run, and OVFIE alone would
     * leave an overflowed quotient unsaturated (SH7604 hardware manual 10.3.3,
     * p. 293). A handler of the program's stays then */
    if (cpu_divu_interrupt_priority_get() != 0) {
        cpu_divu_ovfi_set(_cpu_divu_ovfi_handler);
    }

    render->sort_count = 0;
    render->last_cmdt_count = 0;

    render->depth_cue_slot = 0;
    render->depth_cue_count = 0;
    render->depth_cue_near = 0;
    render->depth_cue_far = 0;
    render->depth_cue_by_shift = false;
    render->depth_cue_range_log2 = 0;
    render->depth_cue_levels_log2 = 0;
    render->depth_cue_colors = NULL;

    _display_set();

    render->guard_dots = RENDER_GUARD_MAX;
    _guard_update();

    render_perspective_set(DEG2ANGLE(90.0f));
    render_orthographic_set(FIX16(10.0f));
    render_near_level_set(7);
    render_far_level_set(0);
    camera_type_set(CAMERA_TYPE_PERSPECTIVE);

    _render_reset();

    _vdp1_init();
}

void
render_enable(render_flags_t flags)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    render->render_flags |= flags;
}

void
render_disable(render_flags_t flags)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    render->render_flags &= ~flags;
}

void
render_flags_set(render_flags_t flags)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    render->render_flags = flags;
}

void
render_perspective_set(angle_t fov_angle)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    _display_check();

    render->fov_angle = fov_angle;
    render->given_distance = 0;

    _perspective_update();
    __cull_sides_update(OFF_MARGIN);
}

void
render_view_distance_set(fix16_t distance)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    _display_check();

    /* 0 says that the angle gives the distance. Any other value under the
     * angle's least one is brought up to it (_perspective_update) */
    render->given_distance = max(distance, (fix16_t)1);

    _perspective_update();
    __cull_sides_update(OFF_MARGIN);
}

void
render_orthographic_set(fix16_t scale)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    _display_check();

    render->ortho_scale = scale;

    _orthographic_update();
    __cull_sides_update(OFF_MARGIN);
}

void
render_guard_set(uint32_t dots)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    _display_check();

    render->guard_dots = dots;

    _guard_update();
    /* The points of both CPUs are told by it */
    __points_settings_update();
}

void
render_clear_end_set(uint32_t row)
{
    /* No POSTED_CHECK: only the frame's end reads it, on this CPU, so a program
     * can work the row out while the slave draws its posted meshes (#1140) */
    render_t * const render = __state.render;

    _display_check();

    render->clear_end = (uint16_t)min(row, (uint32_t)render->display.height);
}

void
render_near_level_set(uint32_t level)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    _display_check();

    render->near_level = level;

    _near_update();
}

void
render_far_level_set(uint32_t level)
{
    POSTED_CHECK();

    /*
     * 0: Origin
     * V: View distance, in units (#111): half the screen's width in them
     *    over the tangent of half the field of view
     *
     * Near values via levels:
     *  a: V/(1<<4)
     *  b: V/(1<<3)
     *  c: V/(1<<2)
     *  d: V/(1<<1)
     *
     * Far values via levels:
     *  f: V*(1<<1)
     *  g: V*(1<<2)
     *  h: V*(1<<3)
     *
     *  +------------------------------------------------------------------------> -Z
     *  ||| |  |   |     |                    |            |                  |
     *  ||| |  |   |     |                    |            |                  |
     *  0 a b  c   d     V                    f            g                  h
     */

    render_t * const render = __state.render;

    _display_check();

    render->far_level = level;

    _far_update();
}

void
render_subdivide_set(fix16_t distance)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    render->subdivide_distance = distance;
}

void
render_sort_depth_set(sort_list_t *sort_list_buffer, uint16_t count)
{
    POSTED_CHECK();

    assert(sort_list_buffer != NULL);
    assert((count & (count - 1)) == 0);

    render_t * const render = __state.render;
    sort_t * const sort = __state.sort;

    _display_check();

    sort->sort_lists_pool = sort_list_buffer;

    render->sort_count = count;

    _sort_depth_update();
}

/* A program's point as __points_xform projects a mesh's (#396): with the
 * perspective camera x = (d / z) * x and y = -(d / z) * y, with the
 * orthographic one x = s * x and y = -s * y, each held at int16_t's end past
 * it (_screen_coord_calculate, #142). gamemath's
 * math3d_point_perspective_xform gives y without the sign and both wrap past
 * int16_t, so a mark placed on a mesh's point with them was mirrored about the
 * screen's middle row. depth_value is the perspective's d / z, or the
 * orthographic camera's z, as gamemath's */
static void
_point_xform(const fix16_mat43_t *view_matrix, const fix16_vec3_t *point,
    xform_t *xform)
{
    const render_t * const render = __state.render;

    fix16_vec3_t p;

    if (render->camera_type == CAMERA_TYPE_PERSPECTIVE) {
        const fix16_vec3_t * const m0 = &view_matrix->rotation.row[0];
        const fix16_vec3_t * const m1 = &view_matrix->rotation.row[1];
        const fix16_vec3_t * const m2 = &view_matrix->rotation.row[2];

        p.z = fix16_vec3_dot(m2, point) + view_matrix->translation.z;

        cpu_divu_fix16_set(render->screen_distance, p.z);

        p.x = fix16_vec3_dot(m0, point) + view_matrix->translation.x;
        p.y = fix16_vec3_dot(m1, point) + view_matrix->translation.y;

        const fix16_t depth_value = cpu_divu_quotient_get();

        xform->screen_point.x = _screen_coord_calculate( depth_value, p.x);
        xform->screen_point.y = _screen_coord_calculate(-depth_value, p.y);
        xform->depth_value = depth_value;
    } else {
        fix16_mat43_pos3_mul(view_matrix, point, &p);

        xform->screen_point.x = _screen_coord_calculate( render->ortho_size, p.x);
        xform->screen_point.y = _screen_coord_calculate(-render->ortho_size, p.y);
        xform->depth_value = p.z;
    }
}

void
__render_display_check(void)
{
    _display_check();
}

void
render_point_xform(const fix16_mat43_t *world_matrix, const fix16_vec3_t *point,
    xform_t *xform)
{
    POSTED_CHECK();

    assert(world_matrix != NULL);
    assert(point != NULL);
    assert(xform != NULL);

    _display_check();

    fix16_mat43_t view_matrix;

    _view_matrix_calculate(world_matrix, &view_matrix);

    _point_xform(&view_matrix, point, xform);
}

void
render_points_xform(const fix16_mat43_t *world_matrix, const fix16_vec3_t *points,
    xform_t *xforms, uint32_t count)
{
    POSTED_CHECK();

    assert(world_matrix != NULL);
    assert(points != NULL);
    assert(xforms != NULL);

    _display_check();

    fix16_mat43_t view_matrix;

    _view_matrix_calculate(world_matrix, &view_matrix);

    if (__state.render->camera_type != CAMERA_TYPE_PERSPECTIVE) {
        for (uint32_t i = 0; i < count; i++) {
            _point_xform(&view_matrix, &points[i], &xforms[i]);
        }

        return;
    }

    /* _point_xform's, walked as _points_project walks a mesh's (#1176): the
     * products in line, and x and y worked out while the divider divides */
    const fix16_t *row = &view_matrix.rotation.row[2].x;
    const fix16_t *point = &points->x;

    uint32_t distance_high;
    uint32_t distance_low;

    cpu_divu_fix16_split(__state.render->screen_distance, &distance_high,
        &distance_low);

    for (uint32_t left = count; left != 0; left--) {
        const fix16_t z = __row_point_transform(&row, &point, 2, 0, true);

        cpu_divu_64_32_set(distance_high, distance_low, z);

        const fix16_t x = __row_point_transform(&row, &point, 0, 1, true);
        const fix16_t y = __row_point_transform(&row, &point, 1, 2, false);

        const fix16_t depth_value = cpu_divu_quotient_get();

        xforms->screen_point.x = _screen_coord_calculate( depth_value, x);
        xforms->screen_point.y = _screen_coord_calculate(-depth_value, y);
        xforms->depth_value = depth_value;

        xforms++;
    }
}

uint32_t
render_cmdt_count_get(void)
{
    POSTED_CHECK();

    return __state.render->last_cmdt_count;
}

void
render_mesh_xform(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
    POSTED_CHECK();

    assert(mesh != NULL);
    assert(world_matrix != NULL);

    /* A mesh wholly out of view leaves nothing in the list (#870), and pays for
     * none of what one that is drawn sets up (#698). The display mode is asked
     * for there, before the projection is read */
    if (__cull_mesh_seen(mesh, world_matrix)) {
        _mesh_xform(mesh, world_matrix);
    }
}

static void __noinline
_mesh_xform(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
    render_t * const render = __state.render;
    pipeline_t * const pipeline = render->pipeline;

    faces_t * const faces = &_master_faces;

    /* A face goes to the sort without this test of its own (sort.h) */
    assert(__state.sort->sort_lists_pool != NULL);

    render->mesh = mesh;
    render->world_matrix = world_matrix;

    _view_matrix_calculate(world_matrix, render->view_matrix);

    const uint32_t modes = _faces_modes_get();

    if ((modes & (FACES_LIT | FACES_FLAT)) != 0) {
        __light_transform();
    }

    /* The flat lit faces' normals: a mesh drawn lit flat must have them */
    assert(!RENDER_FLAG_TEST(FLAT_LIGHTING) || (mesh->polygon_normals != NULL));

    /* render_depth_cue_set must come first: with no tables there is no CMDGRDA
     * to give */
    assert(((modes & FACES_CUED) == 0) || (render->depth_cue_count != 0));

    /* The pools are __points_settings_update's */
    faces->modes = modes;
    faces->mesh = mesh;
    faces->view_matrix = render->view_matrix;
    faces->light_matrix = __state.light->world_light_matrix;
    faces->polygons = mesh->polygons;
    faces->attributes = mesh->attributes;
    faces->textures = tlist_get();
    faces->gst_slot_base = __state.gst->slot_base;
    faces->normals_offset =
        (uintptr_t)mesh->polygon_normals - (uintptr_t)mesh->polygons;
    faces->flat_row =
        &__state.light->world_light_matrix->row[__state.light->flat_id];

    if ((modes & FACES_CUE_COLORS) != 0) {
        __shade_faces_cue_fill(faces);
    }

    /* The slave's part of the faces, if any, is the mesh's last faces: the
     * master works out the first ones meanwhile and then joins the slave's
     * after its own, in face order (#871) */
    const uint32_t master_end = _points_xform(faces);

    _faces_master(pipeline, faces, 0, master_end);

    if (master_end < mesh->polygons_count) {
        _faces_join(pipeline, faces);
    }
}

/* What a mesh's faces go through besides the mesh's own attributes (slave.h) */
static uint32_t
_faces_modes_get(void)
{
    const render_t * const render = __state.render;

    uint32_t modes;
    modes = 0;

    if (__light_enabled()) {
        modes |= FACES_LIT;
    }

    if (__light_flat_enabled()) {
        modes |= FACES_FLAT;
    }

    if (__shade_side_wanted()) {
        modes |= FACES_SIDED;
    }

    if (RENDER_FLAG_TEST(DEPTH_CUE)) {
        if (render->depth_cue_colors == NULL) {
            modes |= FACES_CUED;
        } else {
            /* The table's colour replaces the face's, lit or not, and only
             * untextured faces are cued (#1141) */
            modes = (modes & ~(FACES_FLAT | FACES_SIDED)) | FACES_CUE_COLORS;
        }
    }

    if (render->subdivide_distance != RENDER_SUBDIVIDE_NEVER) {
        /* Without this a mesh whose textures slide too little, or have no
         * pieces of the program's, would be asked face by face (#959) */
        if ((render->subdivide_auto != NULL) &&
            render->subdivide_ops->mesh_test(render->subdivide_auto,
                render->mesh, render->world_matrix)) {
            modes |= FACES_SUBDIVIDE | FACES_SUBDIVIDE_AUTO;
        }

        if (__state.tlist->pieces_count != 0) {
            modes |= FACES_SUBDIVIDE;
        }
    }

#ifdef DEBUG
    if (render->display.byte_dots) {
        modes |= FACES_BYTE_DOTS;
    }
#endif /* DEBUG */

    return modes;
}

void
render_cmdt_nocheck_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z)
{
    POSTED_CHECK();

    assert(cmdt != NULL);

    _display_check();

    const vdp1_cmdt_command_t command = vdp1_cmdt_command_get(cmdt);

    if (command >= VDP1_CMDT_USER_CLIP_COORD) {
        return;
    }

    const int32_t normalized_z = _depth_normalize(depth_z);

    if (normalized_z < 0) {
        return;
    }

    if (normalized_z > _sort_last_list()) {
        return;
    }

    vdp1_cmdt_t * const to_cmdt = _cmdts_alloc();

    _byte_dots_check(cmdt->cmd_ctrl, cmdt->cmd_pmod, cmdt->cmd_colr);

    /* Copy command table. Compiler will probably stick a memcpy() here */
    *to_cmdt = *cmdt;

    _cmdts_insert(to_cmdt);
    __sort_insert(normalized_z);
}

void
render_cmdt_insert(const vdp1_cmdt_t *cmdt, fix16_t depth_z)
{
    POSTED_CHECK();

    assert(cmdt != NULL);

    _display_check();

    const vdp1_cmdt_command_t command = vdp1_cmdt_command_get(cmdt);

    if (command >= VDP1_CMDT_USER_CLIP_COORD) {
        return;
    }

    const int32_t normalized_z = _depth_normalize(depth_z);

    if (normalized_z < 0) {
        return;
    }

    if (normalized_z > _sort_last_list()) {
        return;
    }

    /* Calculate clip flags to either cull or orient vertices, from what the
     * command draws: only some commands have four vertices (#335) */
    int16_vec2_t box[POLYGON_CORNERS];
    const int16_vec2_t * const corners = _cmdt_corners_get(cmdt, box);

    uint32_t and_flags;
    uint32_t or_flags;

    const uint32_t clip_flags =
        _clip_flags_calculate(corners, &and_flags, &or_flags);

    /* Cull if what the command draws is entirely off screen */
    if (and_flags != CLIP_FLAGS_NONE) {
        return;
    }

    vdp1_cmdt_t * const to_cmdt = _cmdts_alloc();

    _byte_dots_check(cmdt->cmd_ctrl, cmdt->cmd_pmod, cmdt->cmd_colr);

    /* Copy command table. Compiler will probably stick a memcpy() here */
    *to_cmdt = *cmdt;

    _cmdts_insert(to_cmdt);

    if (or_flags == CLIP_FLAGS_NONE) {
        /* If no clip flags are set, disable pre-clipping. This should help with
         * performance */
        to_cmdt->cmd_draw_mode.pre_clipping_disable = true;
    } else if (corners == cmdt->cmd_vertices) {
        /* A normal sprite, a scaled sprite and a line are not turned: they
         * have no four vertices to swap, and the words of the ones they don't
         * have are whatever the program left there (#335).
         *
         * Vertex k goes out as the program's corner k ^ turn, as a face's */
        const uint32_t turn = _face_turn(clip_flags);

        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            to_cmdt->cmd_vertices[k] = cmdt->cmd_vertices[k ^ turn];
        }

        to_cmdt->cmd_ctrl ^= _face_turn_flips(clip_flags);

        _cmdt_gouraud_turn(to_cmdt, turn);
    }

    __sort_insert(normalized_z);
}

void
render_two_lists_set(bool two_lists)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    if (two_lists == render->two_lists) {
        return;
    }

    assert(!render->list_pending);

    /* The list being drawn is where the other arrangement writes its first */
    vdp1_sync_wait();

    render->two_lists = two_lists;
    render->list_place = 0;
}

vdp1_cmdt_t *
render_cmdts_take(uint32_t count, fix16_t depth_z)
{
    POSTED_CHECK();

    _display_check();

    const int32_t normalized_z = _depth_normalize(depth_z);

    if ((count == 0) || (normalized_z < 0) ||
        (normalized_z > _sort_last_list())) {
        return NULL;
    }

    render_t * const render = __state.render;

    vdp1_cmdt_t * const cmdts = _cmdts_run_alloc(count);

    _taken_mark(cmdts - render->cmdts_pool, count);
    render->taken_fix = _taken_fix;

    __sort_run_insert(normalized_z, count);

    return cmdts;
}

uint32_t
render_cmdts_depths_take(const fix16_t *depths, uint32_t count,
    vdp1_cmdt_t **cmdts)
{
    POSTED_CHECK();

    assert((depths != NULL) || (count == 0));
    assert((cmdts != NULL) || (count == 0));
    assert(__state.sort->sort_lists_pool != NULL);

    _display_check();

    const int32_t sort_last = _sort_last_list();

    vdp1_cmdt_t *first = NULL;
    uint32_t taken = 0;

    for (uint32_t i = 0; i < count; i++) {
        const int32_t list = _depth_normalize(depths[i]);

        if ((uint32_t)list > (uint32_t)sort_last) {
            cmdts[i] = NULL;

            continue;
        }

        vdp1_cmdt_t * const cmdt = _cmdts_alloc();

        if (taken == 0) {
            first = cmdt;
        }

        taken++;
        cmdts[i] = cmdt;

        __sort_face_insert(list);
    }

    /* The tables are one after another whatever their depths */
    if (taken != 0) {
        render_t * const render = __state.render;

        _taken_mark(first - render->cmdts_pool, taken);
        render->taken_fix = _taken_fix;
    }

    return taken;
}

/* A sprite's corner is a point of the plane through its own that faces the
 * camera, so all four have the point's depth: one division and four products
 * for the whole of it, as a mesh's point costs and not as four of them do.
 *
 * With the perspective camera a view space x grows to the screen's left and a
 * y down it, with the orthographic one x to the right and y up (_point_xform):
 * the offsets, which are the screen's way, go with the sign that has them come
 * out so. A row halved for the display (_view_matrix_calculate) halves the
 * offsets of its way too */
void
render_sprites_xform(const render_sprite_t *sprites, uint32_t count,
    const fix16_mat43_t *world_matrix)
{
    POSTED_CHECK();

    assert((sprites != NULL) || (count == 0));
    assert(world_matrix != NULL);
    assert(__state.sort->sort_lists_pool != NULL);

    _display_check();

    const render_t * const render = __state.render;

    fix16_mat43_t view_matrix;

    _view_matrix_calculate(world_matrix, &view_matrix);

    const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);
    const display_halved_t halved = render->display.halved;
    const fix16_t ortho_size = render->ortho_size;
    const uint32_t clip_x = render->clip_x;
    const uint32_t clip_y = render->clip_y;
    const uint32_t clip_width = 2 * clip_x;
    const uint32_t clip_height = 2 * clip_y;
    const uint32_t sort_last = _sort_last_list();

    const fix16_t *row = &view_matrix.rotation.row[2].x;

    uint32_t distance_high;
    uint32_t distance_low;

    cpu_divu_fix16_split(render->screen_distance, &distance_high,
        &distance_low);

    for (uint32_t i = count; i != 0; i--, sprites++) {
        const fix16_t *point = &sprites->point.x;

        const fix16_t z = __row_point_transform(&row, &point, 2, 0, true);

        if (perspective) {
            cpu_divu_64_32_set(distance_high, distance_low, z);
        }

        const fix16_t x = __row_point_transform(&row, &point, 0, 1, true);
        const fix16_t y = __row_point_transform(&row, &point, 1, 2, true);

        const uint32_t list = _depth_normalize(z);

        /* The one before the first list, as a number with no sign */
        if (list > sort_last) {
            continue;
        }

        fix16_t left = sprites->left;
        fix16_t right = sprites->right;
        fix16_t top = sprites->top;
        fix16_t bottom = sprites->bottom;

        if (halved != DISPLAY_HALVED_NONE) {
            if (halved == DISPLAY_HALVED_X) {
                left >>= 1;
                right >>= 1;
            } else {
                top >>= 1;
                bottom >>= 1;
            }
        }

        fix16_t scale;

        if (perspective) {
            scale = cpu_divu_quotient_get();
        } else {
            scale = ortho_size;
            left = -left;
            right = -right;
            top = -top;
            bottom = -bottom;
        }

        int32_t x_left = fix16_high_mul(scale, x - left);
        int32_t x_right = fix16_high_mul(scale, x - right);
        int32_t y_top = fix16_high_mul(-scale, y + top);
        int32_t y_bottom = fix16_high_mul(-scale, y + bottom);

        const vdp1_cmdt_t * const from = sprites->cmdt;

        assert(from != NULL);

        uint32_t draw_mode = from->cmd_pmod;

        if ((((uint32_t)x_left + clip_x) <= clip_width) &&
            (((uint32_t)x_right + clip_x) <= clip_width) &&
            (((uint32_t)y_top + clip_y) <= clip_height) &&
            (((uint32_t)y_bottom + clip_y) <= clip_height)) {
            /* Whole on the screen: the VDP1 needn't look for its sides */
            draw_mode |= PMOD_PRE_CLIPPING_DISABLE;
        } else {
            const uint32_t sides_a =
                _outcode_sides(x_left, y_top, clip_x, clip_y);
            const uint32_t sides_c =
                _outcode_sides(x_right, y_bottom, clip_x, clip_y);

            /* Both corners past the same side */
            if ((sides_a & sides_c) != CLIP_FLAGS_NONE) {
                continue;
            }

            x_left = _sprite_coord_hold(x_left);
            x_right = _sprite_coord_hold(x_right);
            y_top = _sprite_coord_hold(y_top);
            y_bottom = _sprite_coord_hold(y_bottom);
        }

        vdp1_cmdt_t * const to = _cmdts_alloc();

        _byte_dots_check(VDP1_CMDT_SCALED_SPRITE, draw_mode, from->cmd_colr);

        to->cmd_ctrl = VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN |
            VDP1_CMDT_SCALED_SPRITE |
            (from->cmd_ctrl & VDP1_CMDT_CHAR_FLIP_HV);

        _words_write(&to->cmd_pmod, (draw_mode << 16) | from->cmd_colr);
        /* Two members at once, so by the table's address and not cmd_srca's,
         * which the compiler takes as 2 bytes long */
        _words_write((uint8_t *)to + offsetof(vdp1_cmdt_t, cmd_srca),
            _words_read(&from->cmd_srca));
        _words_write(&to->cmd_vertices[0],
            ((uint32_t)x_left << 16) | (uint16_t)y_top);
        _words_write(&to->cmd_vertices[2],
            ((uint32_t)x_right << 16) | (uint16_t)y_bottom);

        to->cmd_grda = from->cmd_grda;

        __sort_face_insert(list);
    }
}

/* A coordinate the VDP1 takes (VDP1_VERTEX_BIAS): one past them is held at the
 * end it is past */
static inline int32_t __always_inline
_sprite_coord_hold(int32_t coord)
{
    if ((uint32_t)(coord + VDP1_VERTEX_BIAS) > VDP1_VERTEX_MASK) {
        return ((coord < 0) ? -VDP1_VERTEX_BIAS : VDP1_VERTEX_MAX);
    }

    return coord;
}

void
render_cmdts_insert(const vdp1_cmdt_t *cmdts, uint32_t count, fix16_t depth_z)
{
    POSTED_CHECK();

    assert(cmdts != NULL);

    _display_check();

    const int32_t normalized_z = _depth_normalize(depth_z);

    if ((normalized_z < 0) || (normalized_z > _sort_last_list())) {
        return;
    }

    /* The tables taken are one after another, the left out ones' places
     * taken by the next: the run is spliced once, with how many there were */
    uint32_t taken = 0;

    for (uint32_t i = 0; i < count; i++) {
        const vdp1_cmdt_t * const cmdt = &cmdts[i];

        if (vdp1_cmdt_command_get(cmdt) >= VDP1_CMDT_USER_CLIP_COORD) {
            continue;
        }

        vdp1_cmdt_t * const to_cmdt = _cmdts_alloc();

        _byte_dots_check(cmdt->cmd_ctrl, cmdt->cmd_pmod, cmdt->cmd_colr);

        *to_cmdt = *cmdt;

        _cmdts_insert(to_cmdt);
        taken++;
    }

    __sort_run_insert(normalized_z, taken);
}

/* count tables one after another, once they are known to fit, as _cmdts_alloc
 * does one */
static vdp1_cmdt_t *
_cmdts_run_alloc(uint32_t count)
{
    render_t * const render = __state.render;

    if ((uint32_t)(render->cmdts_end - render->cmdts) < count) {
        _cmdts_end_update();

#ifdef DEBUG
        if ((uint32_t)(render->cmdts_end - render->cmdts) < count) {
            _cmdts_limit_overrun(_cmdts_count_get() + count);
        }
#endif /* DEBUG */
    }

    vdp1_cmdt_t * const cmdts = render->cmdts;

    render->cmdts = cmdts + count;

    return cmdts;
}

/* count is not 0 */
static void
_taken_mark(uint32_t first, uint32_t count)
{
    const uint32_t last = first + count - 1;
    const uint32_t last_word = last / TAKEN_WORD_BITS;

    uint32_t mask = UINT32_MAX << (first % TAKEN_WORD_BITS);

    for (uint32_t word = first / TAKEN_WORD_BITS; word < last_word; word++) {
        _taken[word] |= mask;
        mask = UINT32_MAX;
    }

    _taken[last_word] |=
        mask & (UINT32_MAX >> (TAKEN_WORD_BITS - 1 - (last % TAKEN_WORD_BITS)));

    /* The pool only grows in a frame */
    _taken_end = last + 1;
}

/* The tables the program wrote whole get the jump mode the sort's links need,
 * with no END, as _cmdts_insert gives a copied one. Run by render_end, before
 * the walk that sets their CMDLINK */
static void
_taken_fix(void)
{
    vdp1_cmdt_t * const cmdts = __state.render->cmdts_pool;

    const uint32_t words =
        (_taken_end + TAKEN_WORD_BITS - 1) / TAKEN_WORD_BITS;

    for (uint32_t word = 0; word < words; word++) {
        uint32_t bits = _taken[word];

        _taken[word] = 0;

        for (uint32_t i = word * TAKEN_WORD_BITS; bits != 0; i++, bits >>= 1) {
            if ((bits & 1) == 0) {
                continue;
            }

            vdp1_cmdt_t * const cmdt = &cmdts[i];

            cmdt->cmd_ctrl = (cmdt->cmd_ctrl & ~CTRL_END_JUMP_BITS) |
                VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN;

            _byte_dots_check(cmdt->cmd_ctrl, cmdt->cmd_pmod, cmdt->cmd_colr);
        }
    }

    _taken_end = 0;
}

void
render_end(void)
{
    POSTED_CHECK();

    _render_end(false);
}

/* #1142. render_end up to the list's transfer, with no wait for a drawing:
 * render_list_call does the rest */
void
render_list_send(void)
{
    POSTED_CHECK();

    render_t * const render = __state.render;

    assert(render->two_lists);

    /* The list sent before isn't called yet: the half this one goes to is the
     * one the VDP1 may be drawing, and the call's copy is that list's */
    while (render->list_pending) {
    }

    _render_end(true);
}

/* #1142. The command that calls the list last sent, written by this CPU, so
 * that it can go from the VBLANK-OUT handler. The VDP1 reads table 2 once in
 * each drawing, from command 0 on (ST-013-R3), so it is written only when no
 * drawing is in progress: the list before has been shown.
 *
 * #1209. The mask is the caller's all the way: the looks don't unmask, and no wait here needs an interrupt (the list's
 * own transfer is polled by vdp1_sync_force_put). A put of the program's whose end interrupt is still to be taken
 * would be waited for by that interrupt, so the list is left pending then */
void
render_list_call(void)
{
    /* No POSTED_CHECK: an interrupt's handler calls it at any time, a list
     * posted or not (#1140), and the slave touches nothing of what it reads */
    render_t * const render = __state.render;

    assert(render->two_lists);

    if (!render->list_pending || __vdp1_sync_pending() || __vdp1_sync_put_pending()) {
        return;
    }

    volatile uint16_t * const table =
        (volatile uint16_t *)VDP1_CMD_TABLE(ORDER_SUBR_INDEX, 0);
    const uint16_t * const words = (const uint16_t *)&_jump_cmdt;

    for (uint32_t i = 0; i < (sizeof(vdp1_cmdt_t) / sizeof(uint16_t)); i++) {
        table[i] = words[i];
    }

    vdp1_sync_mode_set(render->list_mode);

    /* A list for vdp1_sync_render to start: the one sent is in VRAM */
    vdp1_sync_force_put();

    render->list_pending = false;
}

/* The pool is the list's until its transfer ends (#1142): whatever writes it
 * first after a render_list_send waits here */
void
__render_list_pool_wait(void)
{
    render_t * const render = __state.render;

    if (render->pool_sending) {
        vdp1_sync_put_wait();

        render->pool_sending = false;
    }
}

static void
_render_end(bool send_only)
{
    render_t * const render = __state.render;

    _display_check();

    const bool two_lists = render->two_lists;

    if (two_lists) {
        _two_lists_check();

        /* A list sent and not called would be lost */
        assert(!render->list_pending);

        /* What a split frame has no place for: the lights' tables and the
         * textures' copies are written into VRAM both lists read */
        assert(!send_only || ((__state.light->gst_count == 0) &&
            (render->subdivide_auto == NULL)));

        /* A frame never rendered can still have the copy on its way */
        vdp1_sync_put_wait();
    }

    vdp1_cmdt_t * const subr_cmdt = two_lists
        ? &_jump_cmdt
        : (vdp1_cmdt_t *)VDP1_CMD_TABLE(ORDER_SUBR_INDEX, 0);

    /* Every mesh's points are worked out by now, the slave's part too */
    __slave_frame_end();
    __cull_frame_end();

    /* With two lists these go once the list before is drawn, further down */
    if (!two_lists) {
        _textures_frame_end();
    }

    uint32_t cmdt_count;
    cmdt_count = _cmdts_count_get();

    render->last_cmdt_count = cmdt_count;

    /* From here on VDP1 VRAM is written: the subroutine's link, the list, the
     * lights' tables. In double-density interlace the VDP1 draws them again
     * every field, so they go once it has drawn this one (#890); in the other
     * modes a program whose list changes takes a variable interval */
    if (render->display.double_density) {
        /* A window's command goes before each of the frame's at most (#1016) */
        (void)vdp1_sync_draw_wait((render->windows_iterate == NULL)
            ? cmdt_count : min(2 * cmdt_count, _cmdts_limit_get()));
    }

    /* Where the erase reaches every row the clear polygon has none to paint
     * (#111), or the frame's own faces cover what is left (#1177), so it is
     * skipped as RENDER_FLAGS_NO_CLEAR's is; the V blank erases all the same */
    const bool clear = (render->display.erased_rows < render->clear_end);

    if (clear) {
        /* vdp1_sync_erase_cover_set's last two corners, the bottom ones, which
         * it leaves at the screen's last row */
        const int16_t last =
            (int16_t)((int32_t)render->clear_end - 1 - render->clip_y);

        subr_cmdt->cmd_yc = last;
        subr_cmdt->cmd_yd = last;
    }

    if (cmdt_count == 0) {
        vdp1_cmdt_link_type_set(subr_cmdt, clear
            ? VDP1_CMDT_LINK_TYPE_JUMP_NEXT
            : VDP1_CMDT_LINK_TYPE_SKIP_NEXT);

        if (send_only) {
            render->list_mode = vdp1_sync_mode_get();

            __asm__ volatile ("" : : : "memory");

            render->list_pending = true;
        } else if (two_lists) {
            /* A list to render, and the call of the last one out of VRAM */
            vdp1_sync_cmdt_put(subr_cmdt, 1, ORDER_SUBR_INDEX);

            _textures_frame_end();
        } else {
            /* Force a render to invoke a put callback */
            vdp1_sync_force_put();
        }

        return;
    }

    /* The region the list is about to go to: the program can have set
     * another one since the frame's first command (#372) */
#ifdef DEBUG
    if (cmdt_count > _cmdts_limit_get()) {
        _cmdts_limit_overrun(cmdt_count);
    }
#endif /* DEBUG */

    render->sort_cmdt = subr_cmdt;
    render->sort_link = two_lists ? _two_lists_index_get() : ORDER_INDEX;

    /* Set as a subroutine call. If RENDER_FLAGS_NO_CLEAR is set, skip the clear
     * polygon (ORDER_SUBR_INDEX), but start the call */
    vdp_sync_mode_t sync_mode;

    if (RENDER_FLAG_TEST(NO_CLEAR)) {
        vdp1_cmdt_link_type_set(subr_cmdt, VDP1_CMDT_LINK_TYPE_SKIP_CALL);

        sync_mode = VDP1_SYNC_MODE_CHANGE_ONLY;
    } else {
        vdp1_cmdt_link_type_set(subr_cmdt, clear
            ? VDP1_CMDT_LINK_TYPE_JUMP_CALL
            : VDP1_CMDT_LINK_TYPE_SKIP_CALL);

        sync_mode = VDP1_SYNC_MODE_ERASE_CHANGE;
    }

    /* With two lists the change still to come is the last list's */
    if (!two_lists) {
        vdp1_sync_mode_set(sync_mode);
    }

    /* The tables the program wrote (#1145), before the walk links them */
    if (render->taken_fix != NULL) {
        render->taken_fix();
        render->taken_fix = NULL;
    }

    if (__builtin_expect(render->windows_iterate == NULL, 1)) {
        __sort_iterate();
    } else {
        const uint32_t left_out = render->windows_iterate();

        render->windows_iterate = NULL;

        cmdt_count = _cmdts_count_get();

        render->last_cmdt_count = cmdt_count - left_out;
    }

    vdp1_cmdt_t * const last_cmdt = render->sort_cmdt;

    /* Set to return from subroutine */
    vdp1_cmdt_link_type_set(last_cmdt, VDP1_CMDT_LINK_TYPE_JUMP_RETURN);

    if (two_lists) {
        /* #1142. The list goes where the VDP1 isn't reading, while it draws the
         * one before. The put of the call to it then waits for that drawing to
         * end (vdp1.h), and for this transfer, so the pool is the program's
         * again when render_end returns. It returns at the change's V blank at
         * the latest, with no list being drawn: the lights' tables and the
         * textures' copies, which both lists would share, are written then */
        vdp1_sync_cmdt_unread_put(render->cmdts_pool, cmdt_count,
            render->sort_link);

        render->list_place ^= 1;

        if (send_only) {
            render->pool_sending = true;
            render->list_mode = sync_mode;

            /* The call's copy is written before render_list_call, in an
             * interrupt, sees it pending */
            __asm__ volatile ("" : : : "memory");

            render->list_pending = true;
        } else {
            vdp1_sync_cmdt_put(subr_cmdt, 1, ORDER_SUBR_INDEX);

            if (vdp1_sync_mode_get() != sync_mode) {
                vdp1_sync_wait();
                vdp1_sync_mode_set(sync_mode);
            }

            _textures_frame_end();
        }
    } else {
        vdp1_sync_cmdt_put(render->cmdts_pool, cmdt_count, render->sort_link);
    }

    __light_gst_put();

    _render_reset();
}

/* The modes two lists don't go with (#1142): in the automatic interval the VDP1
 * draws from command 0 again every field, the list the last put named too, and
 * double-density interlace takes that interval (#890) */
static void
_two_lists_check(void)
{
    const render_t * const render __unused = __state.render;

    assert(!render->display.double_density);
    assert(vdp1_sync_interval_get() != 0);
}

/* The command table the frame's list starts at with two of them: the first half
 * of the region after libmic3d's preamble, or the second */
static uint32_t
_two_lists_index_get(void)
{
    const render_t * const render = __state.render;

    vdp1_vram_partitions_t partitions;

    vdp1_vram_partitions_get(&partitions);

    return (ORDER_INDEX +
        (render->list_place * (_region_cmdts_get(&partitions) / RENDER_LISTS)));
}

/* The textures the frame's faces asked to be cut (#959) */
static void
_textures_frame_end(void)
{
    render_t * const render = __state.render;

    if (render->subdivide_auto != NULL) {
        render->subdivide_ops->frame_end(render->subdivide_auto);
    }
}

static void
_render_reset(void)
{
    _cmdts_reset();
    __sort_reset();
}

/* The display mode libmic3d was last told is still the VDP2's, or what depends
 * on it is worked out again (#111). What the program sets of the projection,
 * a point, a mesh, a command and a frame's end each start here, so a mode set
 * between frames, or after mic3d_init, is the next one's */
static inline void __always_inline
_display_check(void)
{
    const render_t * const render = __state.render;

    if (__display_tvmd_get() != render->display.tvmd) {
        _display_update();
    }
}

/* What the program has set of the projection stays, worked out in the order it
 * depends on itself: the view distance, the near and far planes, and the depth
 * of the sort lists */
static void
_display_update(void)
{
    const render_t * const render = __state.render;

    _display_set();
    _guard_update();
    _perspective_update();
    _orthographic_update();
    __cull_sides_update(OFF_MARGIN);
    _near_update();
    _far_update();

    if (render->sort_count != 0) {
        _sort_depth_update();
    }

    _vdp1_init();
}

static void
_display_set(void)
{
    render_t * const render = __state.render;

    __display_fill(&render->display);

    render->clip_x = render->display.width / 2;
    render->clip_y = render->display.height / 2;

    /* The rows are another screen's now (#1177) */
    render->clear_end = render->display.height;
}

/* The program's limit in this display mode, on each axis: not under half the
 * display's side, where the screen ends, and none from RENDER_GUARD_MAX on,
 * where the guard planes are (#1124). Half the side is the first dot past the
 * screen at the right and the bottom, and the screen's own last at the left
 * and the top (_outcode_sides) */
static void
_guard_update(void)
{
    render_t * const render = __state.render;

    const bool none = (render->guard_dots >= RENDER_GUARD_MAX);

    render->inner_guard.x = none
        ? INNER_GUARD_NONE
        : max((int32_t)render->guard_dots, render->clip_x);
    render->inner_guard.y = none
        ? INNER_GUARD_NONE
        : max((int32_t)render->guard_dots, render->clip_y);
}

uint32_t
__render_cmdts_count_get(void)
{
    return _cmdts_count_get();
}

const int16_vec2_t *
__render_cmdt_corners_get(const vdp1_cmdt_t *cmdt, int16_vec2_t *box)
{
    return _cmdt_corners_get(cmdt, box);
}

vdp1_cmdt_t *
__render_window_cmdt_make(const window_t *window)
{
    const render_t * const render = __state.render;

    /* From the frame buffer's corner, whatever the local coordinates, and no
     * further than the system clipping area (ST-013-R3 §7.2, page 113) */
    const int16_vec2_t upper_left = INT16_VEC2_INITIALIZER(
        window->left + render->clip_x, window->top + render->clip_y);
    const int16_vec2_t lower_right = INT16_VEC2_INITIALIZER(
        min(window->right + render->clip_x, render->display.width - 1),
        min(window->bottom + render->clip_y, render->display.height - 1));

    vdp1_cmdt_t * const cmdt = _cmdts_alloc();

    cmdt->cmd_ctrl = 0;
    vdp1_cmdt_user_clip_coord_set(cmdt);
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
    vdp1_cmdt_vtx_user_clip_coord_set(cmdt, upper_left, lower_right);

    return cmdt;
}

int16_vec2_t
__render_view_point_project(const fix16_vec3_t *view)
{
    const render_t * const render = __state.render;

    fix16_t scale;
    scale = render->ortho_size;

    if (render->camera_type == CAMERA_TYPE_PERSPECTIVE) {
        cpu_divu_fix16_set(render->screen_distance, view->z);

        scale = cpu_divu_quotient_get();
    }

    const int16_vec2_t point = INT16_VEC2_INITIALIZER(
        _screen_coord_calculate(scale, view->x),
        _screen_coord_calculate(-scale, view->y));

    return point;
}

static void
_perspective_update(void)
{
    render_t * const render = __state.render;

    if (render->given_distance == 0) {
        render->view_distance = math3d_view_distance_calc(
            render->display.unit_width, render->fov_angle);
        render->screen_distance = render->view_distance;

        if (render->display.dots_shift != 0) {
            render->screen_distance *= 2;
        }
    } else {
        /* #1210. The program's distance, in the mode's dots, held to what an
         * angle can give (math3d_view_distance_calc clamps the angle: the
         * least angle it takes is the farthest), which the planes, the guard
         * and the culling are worked out for */
        const fix16_t nearest = math3d_view_distance_calc(
            render->display.unit_width, (angle_t)INT16_MAX);
        const fix16_t farthest = math3d_view_distance_calc(
            render->display.unit_width, 0);
        const uint32_t shift = (render->display.dots_shift != 0) ? 1 : 0;

        render->screen_distance = clamp(render->given_distance,
            nearest << shift, farthest << shift);
        render->view_distance = render->screen_distance >> shift;
    }

    /* A point at w projects at d x / w, inside the guard while
     * |x| <= (G / d) w: the slope G / d. Both ways have the same one, the
     * points in view space having the mode's halved way halved
     * (_view_matrix_calculate, #111) */
    render->guard_slope = fix16_div(fix16_int32_from(CLIP_GUARD),
        render->screen_distance);
    /* A corner within the limit L of the origin on each axis has a reach of
     * slope * L at most, and a distance of (slope + 1) L: this over the slope's
     * whole part plus 2, a bound of slope + 1 (#964) */
    render->guard_slope_limit = _clip_limit_calculate(
        CLIP_SPAN_MAX / (((uint32_t)render->guard_slope >> 16) + 2));

    if (render->screen_distance < OFF_DISTANCE_MIN) {
        render->off_slope_x = 0;
        render->off_slope_y = 0;

        return;
    }

    render->off_slope_x = fix16_div(
        fix16_int32_from(render->clip_x + OFF_MARGIN), render->screen_distance);
    render->off_slope_y = fix16_div(
        fix16_int32_from(render->clip_y + OFF_MARGIN), render->screen_distance);
}

static void
_orthographic_update(void)
{
    render_t * const render = __state.render;

    render->ortho_size = fix16_div(render->display.ortho_dividend,
        render->ortho_scale);

    /* A point projects at s x, inside the guard while |x| <= G / s: the
     * distance G / s from the eye's axis (#145) */
    render->guard_reach = (render->ortho_size > ORTHO_SIZE_UNGUARDED)
        ? fix16_div(fix16_int32_from(CLIP_GUARD), render->ortho_size)
        : CLIP_GUARD_NONE;
    /* A guard plane here is at G / s from the axis, its distance from a
     * corner within L, L more (#964) */
    render->guard_reach_limit =
        _clip_limit_calculate(((uint32_t)render->guard_reach < CLIP_SPAN_MAX)
            ? (CLIP_SPAN_MAX - render->guard_reach)
            : 0);
}

static void
_near_update(void)
{
    render_t * const render = __state.render;

    const uint32_t clamped_level = clamp(render->near_level + 1,
        NEAR_LEVEL_MIN, NEAR_LEVEL_MAX);

    uint32_t near_value;
    near_value = render->view_distance;

    for (int32_t i = clamped_level; i > 0; i--) {
        /* Prevent GCC from doing an arithmetic shift (results in a
         * function call) */
        near_value >>= 1;
    }

    render->near = near_value;

    __points_settings_update();
}

static void
_far_update(void)
{
    render_t * const render = __state.render;

    const uint32_t clamped_level =
        clamp(render->far_level, FAR_LEVEL_MIN - 1, FAR_LEVEL_MAX);

    uint32_t far_value;
    far_value = render->view_distance;

    for (int32_t i = clamped_level; i > 0; i--) {
        /* Prevent GCC from doing an arithmetic shift (results in a function
         * call) */
        far_value <<= 1;
    }

    render->far = far_value;
}

static void
_sort_depth_update(void)
{
    render_t * const render = __state.render;

    /* To normalize Z [0,1]:            a=-1/(f-n)    The - is to negate the Z-axis
     *                                  b=a*n
     *                       normalized_z=(a*z)+b
     *
     * We also at the same time need to normalize to the sort scale */
    render->sort_scale = fix16_int32_from(render->sort_count - 1);
    render->depth_scale = fix16_div(FIX16(-1.0f), render->far - render->near);
    render->depth_offset = fix16_mul(render->depth_scale, render->near);

    __cull_depth_update();
}

/* The camera's matrix times the world's. Where a unit has more dots one way
 * than the other (#111), every projection multiplies by the finer way's and
 * the other way's row is halved here: so the points, the cut's planes, the
 * pieces and the program's own points all allow for it, and none of them pays
 * for it. Halving a way, and not doubling the other, takes nothing from the
 * reach of a point's coordinates */
static void
_view_matrix_calculate(const fix16_mat43_t *world_matrix,
    fix16_mat43_t *view_matrix)
{
    const render_t * const render = __state.render;

    fix16_mat43_mul(render->camera_matrix, world_matrix, view_matrix);

    if (render->display.halved != DISPLAY_HALVED_NONE) {
        _view_matrix_halve(view_matrix, render->display.halved);
    }
}

static void
_view_matrix_halve(fix16_mat43_t *view_matrix, display_halved_t halved)
{
    fix16_vec3_t *row;

    if (halved == DISPLAY_HALVED_X) {
        row = &view_matrix->rotation.row[0];
        view_matrix->translation.x >>= 1;
    } else {
        row = &view_matrix->rotation.row[1];
        view_matrix->translation.y >>= 1;
    }

    row->x >>= 1;
    row->y >>= 1;
    row->z >>= 1;
}

/* libmic3d's first command tables, at mic3d_init and when the display mode
 * changes (#111) */
static void
_vdp1_init(void)
{
    const render_t * const render = __state.render;
    const display_t * const display = &render->display;

    const int16_vec2_t system_clip_coord =
        INT16_VEC2_INITIALIZER(display->width - 1, display->height - 1);

    const int16_vec2_t local_coord_center =
        INT16_VEC2_INITIALIZER(render->clip_x, render->clip_y);

    vdp1_cmdt_t * const cmdts = (vdp1_cmdt_t *)VDP1_CMD_TABLE(0, 0);

    vdp1_cmdt_system_clip_coord_set(&cmdts[ORDER_SYSTEM_CLIP_COORDS_INDEX]);
    vdp1_cmdt_vtx_system_clip_coord_set(&cmdts[ORDER_SYSTEM_CLIP_COORDS_INDEX],
        system_clip_coord);

    vdp1_cmdt_local_coord_set(&cmdts[ORDER_LOCAL_COORDS_INDEX]);
    vdp1_cmdt_vtx_local_coord_set(&cmdts[ORDER_LOCAL_COORDS_INDEX],
        local_coord_center);

    /* The clear polygon paints the rows the VDP1's erase isn't sure to reach
     * (__display_fill), from the first of them to the screen's bottom, in the
     * erase's colour, 0000H unless the program set another: Janus's polygon
     * (#924), its corners from the local coordinates above. Where there is
     * none render_end skips it, and it is the last row. Its link is
     * render_end's: the call that starts the sorted list */
    (void)vdp1_sync_erase_cover_set(&cmdts[ORDER_CLEAR_POLYGON_INDEX],
        local_coord_center);

    vdp1_cmdt_end_set(&cmdts[ORDER_DRAW_END_INDEX]);

    /* The clear polygon's copy, which render_end sends with two lists (#1142) */
    (void)vdp1_sync_erase_cover_set(&_jump_cmdt, local_coord_center);
}

/* A mesh's points, on one CPU or split (#115): the slave's part goes out
 * first, so both work at the same time, and the master's faces wait only for
 * the slave's part. Split, the slave's job goes on to the mesh's last faces
 * once the master's points are done too (#871). Returns the master's faces'
 * end: the mesh's faces count when they are all the master's */
static uint32_t
_points_xform(const faces_t *faces)
{
    render_t * const render = __state.render;

    const uint32_t count = render->mesh->points_count;
    const uint32_t faces_count = render->mesh->polygons_count;

    uint32_t master_count;
    master_count = count;

    uint32_t slave_faces;
    slave_faces = 0;

    const uint32_t slave_points =
        SPLIT_SHARE(count, CONFIG_MIC3D_SPLIT_POINTS_SHARE);

    if ((render->cpus == RENDER_CPUS_SPLIT) && (count >= SPLIT_POINTS_MIN) &&
        (slave_points != 0)) {
        master_count = count - slave_points;

        if (faces_count >= SPLIT_FACES_MIN) {
            slave_faces = min(
                SPLIT_SHARE(faces_count, CONFIG_MIC3D_SPLIT_FACES_SHARE),
                (uint32_t)CONFIG_MIC3D_SPLIT_FACES_COUNT);
        }

        slave_job_t * const slave_job = __slave_job_get();

        __points_job_fill(&slave_job->points, faces->modes, master_count,
            count - master_count);
        __points_job_own(&slave_job->points);

        slave_job->faces = *faces;
        slave_job->faces_first = faces_count - slave_faces;
        slave_job->faces_count = slave_faces;

        __slave_job_post();
    }

    _points_job_mesh_fill(&_master_job, faces->modes, 0, master_count);
    __points_xform(&_master_job);

    if (master_count == count) {
        return faces_count;
    }

    /* The slave's faces read every point, the master's part too: its part
     * is written to memory as it is worked out, the cache writing through
     * (SH7604 hardware manual 8.4.2, p.219) */
    if (slave_faces != 0) {
        __slave_faces_go();
        __slave_points_wait();
    } else {
        __slave_job_wait();
    }

    /* This CPU's cache can hold lines of the slave's part from an earlier
     * mesh or frame, so they are purged before the faces read them: the SH-2's
     * cache has no snoop function (SH7604 hardware manual 8.5.2 and 8.5.3,
     * p.227). An area purge takes every line the range touches, its first and
     * last shared with the master's part (#237) */
    const uint32_t slave_count = count - master_count;

    cpu_cache_area_purge(&render->screen_points_pool[master_count],
        slave_count * sizeof(screen_point_t));
    cpu_cache_area_purge(&render->depth_values_pool[master_count],
        slave_count * sizeof(depth_value_t));

    if (_master_job.lit) {
        cpu_cache_area_purge(&__state.light->colors_pool[master_count],
            slave_count * sizeof(rgb1555_t));
    }

    return (faces_count - slave_faces);
}

/* A face of the mesh, polygon and attribute, from its corners to its command
 * table (#871): what render_mesh_xform did for each face, on whichever CPU
 * runs it. On the master (record NULL) it goes to the sort and the command
 * tables as it is worked out. On the slave nothing it writes is libmic3d's: the
 * face goes to record, for the master to join in face order, a cut face and one
 * in pieces to as many as its quads (_face_split, #1014), and a face whose way
 * reads or writes what only the master may (an unlit Gouraud face's table, when
 * it is turned, cut or in pieces) is left to the master whole
 * (SPLIT_FACE_DEFER), as it was before it was looked at. Returns the record
 * after the last one written, the one given when none was.
 *
 * What a corner is past is its point's outcode, so a face is tested for all of
 * it by the OR of four words and their AND (#928): before, each face compared
 * its corners' depths, then their coordinates with the VDP1's and then with
 * each side of the screen, and went through the pipeline's memory in between.
 *
 * modes is faces', in line: a loop over a plain mesh's faces gives the bits it
 * has already told aren't there, and the compiler leaves out what they ask */
static inline split_face_t * __always_inline
_face_run(pipeline_t *pipeline, const faces_t *faces, uint32_t modes,
    const polygon_t *polygon, const attribute_t *attribute,
    split_face_t *record)
{
    const bool on_slave = (record != NULL);

    const depth_value_t * const depth_values = faces->depth_values;
    const screen_point_t * const screen_points = faces->screen_points;

    const uint32_t index_a = polygon->indices.p0;
    const uint32_t index_b = polygon->indices.p1;
    const uint32_t index_c = polygon->indices.p2;
    const uint32_t index_d = polygon->indices.p3;

    const uint32_t depth_a = depth_values[index_a].raw;
    const uint32_t depth_b = depth_values[index_b].raw;
    const uint32_t depth_c = depth_values[index_c].raw;
    const uint32_t depth_d = depth_values[index_d].raw;

    /* What any corner is past. None, as for most faces, answers every test
     * there is of where the corners are */
    const uint32_t any_past =
        (uint16_t)(depth_a | depth_b | depth_c | depth_d);

    if (__builtin_expect(any_past != OUTCODE_NONE, 0)) {
        const uint32_t all_past = depth_a & depth_b & depth_c & depth_d;

        /* A face with a corner before the near plane is cut there, before
         * its back face test: a corner behind the eye has no screen point
         * (#112). A face entirely in front with a corner past the coordinates
         * the VDP1 takes is cut by the guard planes, as one across the near
         * plane is: a corner held at the end of int16_t (_screen_coord_clamp)
         * is not where the face puts it (#142). The orthographic camera's by
         * its own guard planes (#145). The cut leaves nothing of a face wholly
         * before the near plane, and nothing on the screen of one wholly off a
         * side (OUTCODE_OFF) */
        if ((any_past & OUTCODE_CUT) != 0) {
            if ((all_past & (OUTCODE_NEAR | OUTCODE_OFF)) != 0) {
                return record;
            }

            pipeline->polygon = *polygon;

            if (on_slave) {
                return _face_split(pipeline, faces, polygon, attribute, NULL,
                    record);
            }

            _pipeline_near_clip(pipeline, polygon - faces->polygons);

            if ((modes & FACES_SUBDIVIDE) != 0) {
                _pipeline_note_give(pipeline, attribute);
            }

            return NULL;
        }

        /* Cull if the polygon is entirely off screen, which culls every piece
         * of it too */
        if ((all_past & OUTCODE_SIDES) != 0) {
            return record;
        }

        /* Cull polygons past the far level. A face drawn as pieces (#147)
         * isn't: the far level culls each on its own */
        if (((any_past & OUTCODE_FAR) != 0) &&
            ((modes & FACES_SUBDIVIDE) == 0)) {
            return record;
        }
    }

    const uint32_t point_a = screen_points[index_a].raw;
    const uint32_t point_b = screen_points[index_b].raw;
    const uint32_t point_c = screen_points[index_c].raw;
    const uint32_t point_d = screen_points[index_d].raw;

    /* The side seen, for one light's level (#580), by the corners as the face
     * has them, not as they are turned to go out */
    bool back_seen;
    back_seen = false;

    if (polygon->flags.plane_type != PLANE_TYPE_DOUBLE) {
        if (_face_backface_cull_test(point_a, point_b, point_c, point_d)) {
            return record;
        }
    } else if ((modes & FACES_SIDED) != 0) {
        back_seen =
            _face_backface_cull_test(point_a, point_b, point_c, point_d);
    }

    if ((modes & FACES_SUBDIVIDE) != 0) {
        const uint32_t i = polygon - faces->polygons;

        pipeline->polygon = *polygon;
        pipeline->back_seen = back_seen;

        const texture_pieces_t * const pieces =
            _pipeline_pieces_get(pipeline, i, false);

        if (pieces != NULL) {
            if (on_slave) {
                return _face_split(pipeline, faces, polygon, attribute, pieces,
                    record);
            }

            _pipeline_subdivide(pipeline, i, pieces);
            _pipeline_note_give(pipeline, attribute);

            return NULL;
        }

        if ((any_past & OUTCODE_FAR) != 0) {
            return record;
        }

        if (!on_slave) {
            _pipeline_note_give(pipeline, attribute);
        }
    }

    const uint32_t depth = _face_depth_calculate(polygon->flags.sort_type,
        depth_a, depth_b, depth_c, depth_d);

    /* The command tables' room and the sort are the master's: the join
     * takes them for the slave's faces, in the same order */
    vdp1_cmdt_t *cmdt;

    /* The attribute's words two at a time: CMDCTRL over CMDPMOD, and CMDCOLR
     * over the texture's slot */
    uint32_t control_mode = _face_control_link(_words_read(&attribute->control));

    uint32_t shading_slot = faces->gst_slot_base + attribute->shading_slot;
    uint32_t turn = ORIENT_TURN_NONE;

    /* The depth cue's colour of an untextured face (#1141), its row its
     * texture_slot, which nothing else reads of one. Told before anything of
     * the face is taken, for an entry of 0000H leaves it out; no Gouraud
     * shading */
    uint32_t cue_color;
    cue_color = 0;

    if (((modes & FACES_CUE_COLORS) != 0) && !polygon->flags.use_texture) {
        cue_color =
            __shade_face_cue_color(faces, depth, attribute->texture_slot);

        if (cue_color == 0) {
            return record;
        }

        control_mode &= ~PMOD_GOURAUD;
    }

    /* The corners before the sort, which leaves their registers to it */
    if (__builtin_expect((any_past & OUTCODE_SIDES) == 0, 1)) {
        /* If no clip flags are set, disable pre-clipping. This
         * should help with performance */
        control_mode |= PMOD_PRE_CLIPPING_DISABLE;

        cmdt = on_slave ? &record->cmdt : _cmdts_alloc();

        cmdt->cmd_vertices[0] = ((screen_point_t){ .raw = point_a }).point;
        cmdt->cmd_vertices[1] = ((screen_point_t){ .raw = point_b }).point;
        cmdt->cmd_vertices[2] = ((screen_point_t){ .raw = point_c }).point;
        cmdt->cmd_vertices[3] = ((screen_point_t){ .raw = point_d }).point;
    } else {
        /* A face with a corner past the inner guard is noted for its cut
         * (#1124), and written as any other. Asked here, where a face wholly
         * on the screen, as most are, doesn't pay for it */
        if (__builtin_expect((any_past & OUTCODE_INNER) != 0, 0)) {
            split_face_t *noted;
            noted = record;

            cmdt = _inner_face_note(pipeline, faces, polygon, attribute,
                &noted);

            if (cmdt == NULL) {
                return noted;
            }

            record = noted;
        } else {
            cmdt = on_slave ? &record->cmdt : _cmdts_alloc();
        }

        /* Vertex k is corner k ^ turn, so corner k is vertex k ^ turn */
        turn = _face_turn(depth_a);
        control_mode ^= _face_turn_flips(depth_a) << 16;

        cmdt->cmd_vertices[turn] = ((screen_point_t){ .raw = point_a }).point;
        cmdt->cmd_vertices[1 ^ turn] = ((screen_point_t){ .raw = point_b }).point;
        cmdt->cmd_vertices[2 ^ turn] = ((screen_point_t){ .raw = point_c }).point;
        cmdt->cmd_vertices[3 ^ turn] = ((screen_point_t){ .raw = point_d }).point;

        /* The VDP1 gives a Gouraud table's entry N to the vertex it is handed
         * as N (VDP1 User's Manual ST-013-R3, §8.2, page 141, Table 8.2): the
         * flip bits a turn turns turn a sprite's character, not its table, and
         * a polygon has none. An unlit Gouraud face's table is the program's,
         * which other faces share, so a turned one gets a table of libmic3d's
         * own, light_gst_set's, with the program's entries in the order its
         * corners go out, as a cut face's quad does (#112). Without it each
         * colour lands on another corner (#143). The depth cue gives a face it
         * takes its level's table instead (_face_cue_takes). The pool is the
         * master's */
        if ((turn != ORIENT_TURN_NONE) &&
            ((control_mode & PMOD_GOURAUD) != 0) &&
            ((modes & FACES_LIT) == 0) &&
            (((modes & FACES_CUED) == 0) ||
                !_face_cue_takes(control_mode, attribute->palette_data.raw,
                    polygon->flags.use_texture))) {
            if (on_slave) {
                return _face_defer(faces, polygon, record);
            }

            shading_slot = _gouraud_table_turn(
                _gouraud_table_read(attribute->shading_slot), turn);
        }
    }

    if (!on_slave) {
        __sort_face_insert(depth);
    }

    uint32_t color_slot = _words_read(&attribute->palette_data);

    if ((modes & (FACES_LIT | FACES_FLAT | FACES_CUED | FACES_CUE_COLORS |
             FACES_BYTE_DOTS)) != 0) {
        if ((modes & FACES_LIT) != 0) {
            /* A lit face's table is of light_gst_set's pool: the slave keeps
             * its entries, and the join takes the table */
            rgb1555_t *colors;

            if (on_slave) {
                colors = record->colors;
            } else {
                const gst_slot_t gst_slot = __light_gst_alloc();

                shading_slot = __light_shading_slot_calculate(gst_slot);
                colors = __light_gst_get(gst_slot)->colors;
            }

            const rgb1555_t * const point_colors = faces->colors;

            colors[turn] = point_colors[polygon->indices.p0];
            colors[1 ^ turn] = point_colors[polygon->indices.p1];
            colors[2 ^ turn] = point_colors[polygon->indices.p2];
            colors[3 ^ turn] = point_colors[polygon->indices.p3];
        }

        if (((modes & FACES_FLAT) != 0) && !polygon->flags.use_texture &&
            __shade_color_lit(color_slot >> 16)) {
            const fix16_vec3_t * const normal =
                (const void *)((uintptr_t)polygon + faces->normals_offset);

            /* A face with no texture has no slot of one to keep */
            color_slot = (((modes & FACES_SIDED) != 0)
                ? __shade_face_level(color_slot >> 16, normal, faces->flat_row,
                    back_seen)
                : __shade_face_color(color_slot >> 16, normal,
                    faces->light_matrix)) << 16;
        }

        if (((modes & FACES_CUED) != 0) &&
            _face_cue_takes(control_mode, color_slot >> 16,
                polygon->flags.use_texture)) {
            control_mode |= PMOD_GOURAUD;
            shading_slot = __shade_face_slot(depth);
        }

        /* 0 on a textured face, which the cue leaves as it is */
        if (((modes & FACES_CUE_COLORS) != 0) && (cue_color != 0)) {
            color_slot = cue_color << 16;
        }

#ifdef DEBUG
        if ((modes & FACES_BYTE_DOTS) != 0) {
            __display_byte_dots_check(control_mode, color_slot >> 16);
        }
#endif /* DEBUG */
    }

    /* The words a command doesn't have stay as they were */
    cmdt->cmd_ctrl = control_mode >> 16;
    _words_write(&cmdt->cmd_pmod, (control_mode << 16) | (color_slot >> 16));

    if (polygon->flags.use_texture) {
        const texture_t * const texture =
            &faces->textures[(uint16_t)color_slot];

        cmdt->cmd_srca = texture->vram_index;
        cmdt->cmd_size = texture->size;
    }

    cmdt->cmd_grda = shading_slot;

    if (on_slave) {
        record->depth = depth;
        record->flags =
            (((modes & FACES_LIT) != 0) ? SPLIT_FACE_LIT : 0) |
            (polygon->flags.use_texture ? SPLIT_FACE_TEXTURED : 0);

        if ((modes & FACES_SUBDIVIDE) != 0) {
            record->flags |= pipeline->note << SPLIT_FACE_NOTE_SHIFT;
        }

        return (record + 1);
    }

    return NULL;
}

/* Two 16-bit words of a structure at once, the first in the upper half (the
 * SH-2 is big-endian): words is on a 4-byte boundary, which the compiler can't
 * tell from the word's own type */
static inline uint32_t __always_inline
_words_read(const void *words)
{
    uint32_t pair;

    __builtin_memcpy(&pair, __builtin_assume_aligned(words, sizeof(pair)),
        sizeof(pair));

    return pair;
}

static inline void __always_inline
_words_write(void *words, uint32_t pair)
{
    __builtin_memcpy(__builtin_assume_aligned(words, sizeof(pair)), &pair,
        sizeof(pair));
}

/* The slave leaves a face to the master (#871) */
static inline split_face_t * __always_inline
_face_defer(const faces_t *faces, const polygon_t *polygon,
    split_face_t *record)
{
    record->face = polygon - faces->polygons;
    record->flags = SPLIT_FACE_DEFER;

    return (record + 1);
}

/* A face of the slave's that is drawn as pieces, or, with pieces NULL, cut by
 * the near and guard planes, and its pieces with it: the same functions as the
 * master's, each quad that would be a command to the next record
 * (_clip_piece_emit), in the same order (#1014). It is left to the master when
 * its quads don't leave a record for each face after it, and when its corners'
 * colours are the program's Gouraud table's, which is read from VDP1 VRAM after
 * waiting for the master's transfer (_gouraud_table_at). The face is in the
 * pipeline */
static split_face_t * __noinline
_face_split(pipeline_t *pipeline, const faces_t *faces,
    const polygon_t *polygon, const attribute_t *attribute,
    const texture_pieces_t *pieces, split_face_t *record)
{
    if (((faces->modes & FACES_LIT) == 0) &&
        _face_gouraud(faces, polygon->flags.use_texture, attribute)) {
        return _face_defer(faces, polygon, record);
    }

    const uint32_t polygon_index = polygon - faces->polygons;

    split_face_t * const records_end =
        pipeline->records_limit - (pipeline->polygons_end - (polygon + 1));

    /* Asked before the work, so the faces after the last that fits don't each
     * begin it: some of the pieces can be off the screen, and the face have
     * fitted */
    if ((pieces != NULL) &&
        ((pieces->columns * pieces->rows) > (records_end - record))) {
        return _face_defer(faces, polygon, record);
    }

    pipeline->record = record;
    pipeline->records_end = records_end;

    if (pieces != NULL) {
        _pipeline_subdivide(pipeline, polygon_index, pieces);
    } else {
        _pipeline_near_clip(pipeline, polygon_index);
    }

    if (pipeline->record > pipeline->records_end) {
        /* Its quads' records are given up, and the cuts noted of them */
        _inner_notes_drop(record);

        return _face_defer(faces, polygon, record);
    }

    if (((faces->modes & FACES_SUBDIVIDE_AUTO) != 0) &&
        (pipeline->note != SUBDIVIDE_NOTE_NONE)) {
        /* A face always has a record for it, so a note with no quad does */
        if (pipeline->record == record) {
            const texture_t * const texture =
                &faces->textures[attribute->texture_slot];

            record->cmdt.cmd_pmod = attribute->draw_mode.raw;
            record->cmdt.cmd_srca = texture->vram_index;
            record->cmdt.cmd_size = texture->size;
            record->flags = SPLIT_FACE_SKIP;

            pipeline->record++;
        }

        /* The face's first record with a command, or with none of its own
         * (SPLIT_FACE_SKIP): not one kept for a cut's quad (#1124) */
        split_face_t *first;
        first = record;

        while ((first->flags & SPLIT_FACE_EMPTY) != 0) {
            first++;
        }

        first->flags |= pipeline->note << SPLIT_FACE_NOTE_SHIFT;
    }

    return pipeline->record;
}

/* A mesh lit flat by one light's level and nothing more. It has a loop of its
 * own, as a plain one has: 17 cycles a face less, for 850 bytes of code on
 * each CPU's side (#1030). The rule of all the lights has the long way
 * anyway, and goes with the rest of the modes */
#define FACES_FLAT_LOOP (FACES_FLAT | FACES_SIDED)
#define FACES_CUE_LOOP (FACES_CUE_COLORS)

/* The faces of a mesh cued from a table of colours (#1141) that go through
 * something else too, pieces or an 8-bit frame buffer's checks, on either CPU:
 * apart, so the general loop has nothing of the table's and a program that
 * doesn't set it pays nothing for it. Returns the record after the last one
 * written */
static split_face_t * __noinline
_faces_cue_mixed(pipeline_t *pipeline, const faces_t *faces,
    const polygon_t *polygon, const polygon_t *polygons_end,
    const attribute_t *attribute, split_face_t *record)
{
    const uint32_t modes = faces->modes | FACES_CUE_COLORS;

    for (; polygon != polygons_end; polygon++, attribute++) {
        record = _face_run(pipeline, faces, modes, polygon, attribute, record);
    }

    return record;
}

/* Faces first to end - 1 of the mesh, on the master. What a face reads of
 * libmic3d's state is in faces, once a mesh: a loop that read it face by face
 * cost the master alone 3% more a frame on the native (#871) */
static void __noinline
_faces_master(pipeline_t *pipeline, const faces_t *faces, uint32_t first,
    uint32_t end)
{
    const polygon_t * const polygons_end = &faces->polygons[end];

    const polygon_t *polygon = &faces->polygons[first];
    const attribute_t *attribute = &faces->attributes[first];

    const uint32_t modes = faces->modes;

    pipeline->faces = faces;

    if ((modes & ~FACES_BYTE_DOTS) == 0) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            (void)_face_run(pipeline, faces, modes & FACES_BYTE_DOTS, polygon,
                attribute, NULL);
        }
    } else if (modes == FACES_FLAT_LOOP) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            (void)_face_run(pipeline, faces, FACES_FLAT_LOOP, polygon,
                attribute, NULL);
        }
    } else if (modes == FACES_CUE_LOOP) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            (void)_face_run(pipeline, faces, FACES_CUE_LOOP, polygon,
                attribute, NULL);
        }
    } else if ((modes & FACES_CUE_COLORS) != 0) {
        (void)_faces_cue_mixed(pipeline, faces, polygon, polygons_end,
            attribute, NULL);
    } else {
        for (; polygon != polygons_end; polygon++, attribute++) {
            (void)_face_run(pipeline, faces, modes & ~FACES_CUE_COLORS,
                polygon, attribute, NULL);
        }
    }

    if (_inner_master_notes.count != 0) {
        _inner_notes_cut(&_inner_master_notes, false);
    }
}

/* The slave's part of a mesh's faces, in its own pipeline, each to the next
 * of records but the culled ones: what slave.c's job runs once both CPUs'
 * points are done. Returns how many records it wrote (#871) */
uint32_t
__faces_split_xform(const slave_job_t *job, pipeline_t *pipeline,
    split_face_t *records, uint32_t records_count)
{
    const faces_t * const faces = &job->faces;

    const polygon_t *polygon = &faces->polygons[job->faces_first];
    const attribute_t *attribute = &faces->attributes[job->faces_first];

    const polygon_t * const polygons_end = &polygon[job->faces_count];

    split_face_t *record;
    record = records;

    pipeline->faces = faces;
    pipeline->polygons_end = polygons_end;
    pipeline->records_limit = &records[records_count];

    const uint32_t modes = faces->modes;

    if ((modes & ~FACES_BYTE_DOTS) == 0) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            record = _face_run(pipeline, faces, modes & FACES_BYTE_DOTS,
                polygon, attribute, record);
        }
    } else if (modes == FACES_FLAT_LOOP) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            record = _face_run(pipeline, faces, FACES_FLAT_LOOP, polygon,
                attribute, record);
        }
    } else if (modes == FACES_CUE_LOOP) {
        for (; polygon != polygons_end; polygon++, attribute++) {
            record = _face_run(pipeline, faces, FACES_CUE_LOOP, polygon,
                attribute, record);
        }
    } else if ((modes & FACES_CUE_COLORS) != 0) {
        record = _faces_cue_mixed(pipeline, faces, polygon, polygons_end,
            attribute, record);
    } else {
        for (; polygon != polygons_end; polygon++, attribute++) {
            record = _face_run(pipeline, faces, modes & ~FACES_CUE_COLORS,
                polygon, attribute, record);
        }
    }

    if (_inner_slave_notes.count != 0) {
        _inner_notes_cut(&_inner_slave_notes, true);
    }

    return (record - records);
}

/* The slave's faces after the master's, in face order (#871): each goes
 * through what the master does with a face it works out itself, the room
 * check, the sort and the command table, and, lit, the table of the pool,
 * so the sort's lists, the command tables and the pool's tables are the ones
 * the master alone would have left. A command table takes the words
 * _face_run writes and no others, so each of the pool's keeps what the
 * master alone would have kept in the rest. A face the slave left is worked
 * out here, in its place */
static void
_faces_join(pipeline_t *pipeline, const faces_t *faces)
{
    __slave_job_wait();

    uint32_t count;
    const split_face_t * const records = __slave_faces_get(&count);

    __faces_records_join(pipeline, faces, records, count);
}

/* The records of a mesh's faces, or of its last ones, into the command tables
 * and the sort, after what the master has put there */
void
__faces_records_join(pipeline_t *pipeline, const faces_t *faces,
    const split_face_t *records, uint32_t count)
{
    for (uint32_t r = 0; r < count; r++) {
        const split_face_t * const record = &records[r];

        if ((record->flags & (SPLIT_FACE_DEFER | SPLIT_FACE_EMPTY)) != 0) {
            if ((record->flags & SPLIT_FACE_DEFER) != 0) {
                _faces_master(pipeline, faces, record->face, record->face + 1);
            }

            continue;
        }

        const uint32_t note = record->flags >> SPLIT_FACE_NOTE_SHIFT;

        if (note != SUBDIVIDE_NOTE_NONE) {
            /* A face that asks for a copy is drawn whole: its command has its
             * texture */
            _subdivide_note_give(((uint32_t)record->cmdt.cmd_srca << 16) |
                record->cmdt.cmd_size, record->cmdt.cmd_pmod, note);

            if ((record->flags & SPLIT_FACE_SKIP) != 0) {
                continue;
            }
        }

        vdp1_cmdt_t * const cmdt = _cmdts_alloc();

        __sort_face_insert(record->depth);

        /* Two words at a time where the table has two next to each other, a
         * load and a store for each (#1125): CMDPMOD and CMDCOLR, CMDSRCA
         * and CMDSIZE, and each vertex */
        cmdt->cmd_ctrl = record->cmdt.cmd_ctrl;
        _words_write(&cmdt->cmd_pmod, _words_read(&record->cmdt.cmd_pmod));

        if ((record->flags & SPLIT_FACE_TEXTURED) != 0) {
            /* From the table's start: the compiler takes a write of two words
             * through CMDSRCA's own address for one past its end */
            _words_write((uint8_t *)cmdt + offsetof(vdp1_cmdt_t, cmd_srca),
                _words_read(&record->cmdt.cmd_srca));
        }

        _words_write(&cmdt->cmd_vertices[0],
            _words_read(&record->cmdt.cmd_vertices[0]));
        _words_write(&cmdt->cmd_vertices[1],
            _words_read(&record->cmdt.cmd_vertices[1]));
        _words_write(&cmdt->cmd_vertices[2],
            _words_read(&record->cmdt.cmd_vertices[2]));
        _words_write(&cmdt->cmd_vertices[3],
            _words_read(&record->cmdt.cmd_vertices[3]));

        cmdt->cmd_grda = record->cmdt.cmd_grda;

        if ((record->flags & SPLIT_FACE_LIT) != 0) {
            /* __light_gst_alloc stops on the pool's assert past its count
             * (#144), as a face's own does */
            const gst_slot_t gst_slot = __light_gst_alloc();
            vdp1_gouraud_table_t * const gst = __light_gst_get(gst_slot);

            for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
                gst->colors[k] = record->colors[k];
            }

            cmdt->cmd_grda = __light_shading_slot_calculate(gst_slot);
        }
    }
}

void
__points_job_fill(points_job_t *job, uint32_t modes, uint32_t first,
    uint32_t count)
{
    /* Its settings are __points_settings_update's */
    _points_job_mesh_fill(job, modes, first, count);
}

/* What the projection, the depths and the camera's type say of every mesh,
 * worked out when one of them changes: a mesh pays for none of it (#698) */
void
__points_settings_update(void)
{
    const render_t * const render = __state.render;

    _points_job_settings_fill(&_master_job);
    _points_job_settings_fill(&__slave_job_get()->points);

    _master_faces.depth_values = render->depth_values_pool;
    _master_faces.screen_points = render->screen_points_pool;
    _master_faces.colors = __state.light->colors_pool;

    __shade_cue_update();
    __cull_quick_update();
}

/* What a mesh sets in its job, over what _points_job_settings_fill did */
static inline void __always_inline
_points_job_mesh_fill(points_job_t *job, uint32_t modes, uint32_t first,
    uint32_t count)
{
    const render_t * const render = __state.render;
    const mesh_t * const mesh = render->mesh;

    job->points = mesh->points;
    job->first = first;
    job->count = count;
    job->lit = ((modes & FACES_LIT) != 0);

    if (job->lit) {
        job->normals = mesh->normals;
        job->lights_enabled_mask = __state.light->enabled_mask;
    }
}

static void
_points_job_settings_fill(points_job_t *job)
{
    const render_t * const render = __state.render;
    const light_t * const light = __state.light;

    job->view_matrix = render->view_matrix;
    job->world_light_matrix = light->world_light_matrix;
    job->color_matrix = light->color_matrix;
    job->screen_points = render->screen_points_pool;
    job->depth_values = render->depth_values_pool;
    job->colors = light->colors_pool;
    job->screen_distance = render->screen_distance;
    job->ortho_size = render->ortho_size;
    job->depth_scale = render->depth_scale;
    job->depth_offset = render->depth_offset;
    job->sort_scale = render->sort_scale;
    job->clip_x = render->clip_x;
    job->clip_y = render->clip_y;
    job->sort_last = _sort_last_list();
    job->near = render->near;
    job->off_slope_x = render->off_slope_x;
    job->off_slope_y = render->off_slope_y;
    job->inner_guard = render->inner_guard;
    job->camera_type = render->camera_type;
}

/* The job's matrices become copies of its own: the slave's job, which must
 * read none of libmic3d's state */
void
__points_job_own(points_job_t *job)
{
    job->view_matrix_copy = *__state.render->view_matrix;
    job->view_matrix = &job->view_matrix_copy;

    if (job->lit) {
        job->world_light_matrix_copy = *__state.light->world_light_matrix;
        job->color_matrix_copy = *__state.light->color_matrix;
        job->world_light_matrix = &job->world_light_matrix_copy;
        job->color_matrix = &job->color_matrix_copy;
    }
}

/* A range of a mesh's points, on whichever CPU runs it: reads only the job,
 * the mesh's points and normals, and its own CPU's DIVU */
void
__points_xform(const points_job_t *job)
{
    if (job->camera_type == CAMERA_TYPE_PERSPECTIVE) {
        _points_project(job, true);
    } else if (job->camera_type == CAMERA_TYPE_ORTHOGRAPHIC) {
        _points_project(job, false);
    }

    if (job->lit) {
        const fix16_vec3_t *normal = &job->normals[job->first];

        rgb1555_t *color = &job->colors[job->first];

        for (uint32_t left = job->count; left != 0; left--) {
            color->raw = __light_vertex_color(job->world_light_matrix,
                job->color_matrix, job->lights_enabled_mask, normal);

            normal++;
            color++;
        }
    }
}

/* The points' screen points and depths, with one camera or the other: with
 * the perspective one x = (d / z) * x and y = -(d / z) * y, with the
 * orthographic one x = s * x and y = -s * y (_point_xform).
 *
 * The matrix's rows and the point are walked by their dot products
 * (__row_point_transform): the last row, the first and the second, so three of
 * them leave the point at the next one and the row at the last again. The depth
 * goes first, and the divider works out d / z while the CPU does x, y and the
 * sort list: its 39 cycles (SH7604 hardware manual, section 10.3, p. 293) */
static inline void __always_inline
_points_project(const points_job_t *job, bool perspective)
{
    const fix16_t *row = &job->view_matrix->rotation.row[2].x;
    const fix16_t *point = &job->points[job->first].x;

    screen_point_t *screen_point = &job->screen_points[job->first];
    depth_value_t *depth_value = &job->depth_values[job->first];

    /* On the screen, a coordinate plus half the screen is no more than the
     * whole of it as an unsigned number, one past int32_t's half too */
    const uint32_t clip_x = job->clip_x;
    const uint32_t clip_y = job->clip_y;
    const uint32_t clip_width = 2 * clip_x;
    const uint32_t clip_height = 2 * clip_y;
    const uint32_t sort_last = job->sort_last;

    uint32_t distance_high;
    uint32_t distance_low;

    cpu_divu_fix16_split(job->screen_distance, &distance_high, &distance_low);

    for (uint32_t left = job->count; left != 0; left--) {
        const fix16_t z = __row_point_transform(&row, &point, 2, 0, true);

        if (perspective) {
            cpu_divu_64_32_set(distance_high, distance_low, z);
        }

        const fix16_t x = __row_point_transform(&row, &point, 0, 1, true);
        const fix16_t y = __row_point_transform(&row, &point, 1, 2, false);

        const int32_t list = (int16_t)_job_depth_normalize(job, z);

        const fix16_t scale =
            perspective ? (fix16_t)cpu_divu_quotient_get() : job->ortho_size;

        /* All 32 bits of MACH (_screen_coord_clamp) */
        const int32_t screen_x = fix16_high_mul(scale, x);
        const int32_t screen_y = fix16_high_mul(-scale, y);

        /* On the screen and in a sort list, as most points are */
        if (__builtin_expect((((uint32_t)screen_x + clip_x) <= clip_width) &&
                             (((uint32_t)screen_y + clip_y) <= clip_height) &&
                             ((uint32_t)list <= sort_last), 1)) {
            screen_point->raw =
                ((uint32_t)screen_x << 16) | (uint16_t)screen_y;
            depth_value->raw = (uint32_t)list << 16;
        } else {
            const fix16_vec3_t view_point = { x, y, z };

            _point_past(job, &view_point, _screen_coord_clamp(screen_x),
                _screen_coord_clamp(screen_y), list, screen_point,
                depth_value);
        }

        screen_point++;
        depth_value++;
    }
}

/* A point that is past something, and its outcode (render.h, #928): p is its
 * view space point, x and y its screen point, held in int16_t, and list its
 * sort list. A point before the first sort list with the perspective camera may
 * be behind the eye, where its screen point says nothing: whether it is off a
 * side is told in view space, by the plane through the eye and that side, which
 * a point behind the eye can be past too, past two opposite ones even. The
 * camera's x grows to the screen's left: d / z is negative in front of the eye.
 * Out of the loop's way, which most points stay in */
static void __noinline
_point_past(const points_job_t *job, const fix16_vec3_t *p, int32_t x,
    int32_t y, int32_t list, screen_point_t *screen_point,
    depth_value_t *depth_value)
{
    uint32_t outcode = OUTCODE_NONE;

    screen_point->raw = ((uint32_t)x << 16) | (uint16_t)y;

    if (list < 0) {
        const fix16_t w = -p->z;

        outcode = OUTCODE_CUT;

        /* _clip_distance's, exactly */
        if ((w - job->near) < 0) {
            outcode |= OUTCODE_NEAR;
        }

        if (job->camera_type == CAMERA_TYPE_PERSPECTIVE) {
            if (job->off_slope_x != 0) {
                const fix16_t reach_x =
                    _off_reach_calculate(job->off_slope_x, w);
                const fix16_t reach_y =
                    _off_reach_calculate(job->off_slope_y, w);

                uint32_t off = CLIP_FLAGS_NONE;

                off |= (p->x > reach_x) ? CLIP_FLAGS_LEFT : 0;
                off |= (p->x < -reach_x) ? CLIP_FLAGS_RIGHT : 0;
                off |= (p->y < -reach_y) ? CLIP_FLAGS_TOP : 0;
                off |= (p->y > reach_y) ? CLIP_FLAGS_BOTTOM : 0;

                outcode |= off << OUTCODE_OFF_SHIFT;
            }

            depth_value->raw = ((uint32_t)list << 16) | outcode;

            return;
        }
    } else if (list > job->sort_last) {
        outcode = OUTCODE_FAR;
    }

    const uint32_t sides = _outcode_sides(x, y, job->clip_x, job->clip_y);

    if (sides != CLIP_FLAGS_NONE) {
        outcode |= sides;

        outcode |= _outcode_sides(x, y, job->clip_x + OFF_MARGIN,
            job->clip_y + OFF_MARGIN) << OUTCODE_OFF_SHIFT;

        /* Past the coordinates the VDP1 takes, -1024..1023 (#142): each plus
         * VDP1_VERTEX_BIAS is then past VDP1_VERTEX_MASK as an unsigned
         * number, a negative one too, and so is the OR of both, the mask being
         * all eleven low bits. The screen is inside them */
        if (((uint32_t)(x + VDP1_VERTEX_BIAS) |
             (uint32_t)(y + VDP1_VERTEX_BIAS)) > VDP1_VERTEX_MASK) {
            outcode |= OUTCODE_CUT;
        }

        if (_inner_point_past(job->inner_guard, x, y)) {
            outcode |= OUTCODE_INNER;
        }
    }

    depth_value->raw = ((uint32_t)list << 16) | outcode;
}

/* The sides of the screen, or of a wider one, a screen point is past: a point
 * on the side isn't. Remember, -Y up so this is why the top is the least y */
static inline uint32_t __always_inline
_outcode_sides(int32_t x, int32_t y, int32_t clip_x, int32_t clip_y)
{
    uint32_t sides = CLIP_FLAGS_NONE;

    if (x < -clip_x) {
        sides = CLIP_FLAGS_LEFT;
    } else if (x > clip_x) {
        sides = CLIP_FLAGS_RIGHT;
    }

    if (y < -clip_y) {
        sides |= CLIP_FLAGS_TOP;
    } else if (y > clip_y) {
        sides |= CLIP_FLAGS_BOTTOM;
    }

    return sides;
}

/* How far from the eye's axis a point w in front of the eye is off a side, w
 * negative behind it: slope * w, held at fix16's ends past them, where every
 * coordinate is past the lower one and none past the upper one */
static inline fix16_t __always_inline
_off_reach_calculate(fix16_t slope, fix16_t w)
{
    const int64_t product = (int64_t)slope * w;
    const int32_t whole = product >> 32;

    if (whole != (int16_t)whole) {
        return ((whole < 0) ? -INT32_MAX : INT32_MAX);
    }

    return (((uint32_t)whole << 16) | ((uint32_t)product >> 16));
}

/* _depth_normalize's, from the job's copy of the depth settings */
static inline int32_t
_job_depth_normalize(const points_job_t *job, fix16_t z)
{
    const fix16_t scaled_z =
      fix16_mul(job->depth_scale, z) + job->depth_offset;

    return fix16_high_mul(job->sort_scale, scaled_z);
}

/* A point's screen coordinate, the integer part of depth_value * coord, held
 * in int16_t (_screen_coord_clamp) */
static inline int16_t __always_inline
_screen_coord_calculate(fix16_t depth_value, fix16_t coord)
{
    return _screen_coord_clamp(fix16_high_mul(depth_value, coord));
}

/* All 32 bits of MACH: a coordinate past int16_t's -32768..32767 is held at the
 * end it is past, where the low 16 bits alone could wrap it back inside the
 * VDP1's -1024..1023 and hide that it is past them (#142). A coordinate inside
 * it is stored as before, so every face inside the VDP1's coordinates comes out
 * as before */
static inline int32_t __always_inline
_screen_coord_clamp(int32_t coord)
{
    if (coord != (int16_t)coord) {
        return ((coord < 0) ? INT16_MIN : INT16_MAX);
    }

    return coord;
}

static inline int32_t
_depth_normalize(fix16_t z)
{
    render_t * const render = __state.render;

    const fix16_t scaled_z =
      fix16_mul(render->depth_scale, z) + render->depth_offset;

    return fix16_high_mul(render->sort_scale, scaled_z);
}

/* _depth_normalize for the rest of libmic3d: the sort list a point at view
 * space depth z goes to, as a corner's does (shade.c, #574) */
int32_t
__render_depth_normalize(fix16_t z)
{
    return _depth_normalize(z);
}

/* The last sort list, a whole index: sort_scale holds it as fix16, and a depth
 * (a sort list index) compared against the fix16 itself is never past it, so
 * nothing was culled past the far level (#135) */
static inline int32_t
_sort_last_list(void)
{
    render_t * const render = __state.render;

    return fix16_int32_to(render->sort_scale);
}

static int16_t
_depth_min_calculate(const int16_t *z_values)
{
    return min(min(z_values[0], z_values[1]),
               min(z_values[2], z_values[3]));
}

/* The side the whole quad shows, by twice its signed area on the screen: the
 * sum of x_i y_(i+1) - x_(i+1) y_i over its four corners, which is the cross
 * product of its diagonals, (p2 - p0) x (p3 - p1), culled when it is >= 0 as
 * _clip_backface_cull_test culls a cut face. The test used to take the
 * triangle p0 p1 p2 alone, z = (p2 - p0) x (p1 - p0) culled when <= 0: a quad
 * whose corners are not in one plane (demo3d's ground, a height at each
 * corner) seen near edge-on had that half turn away while the quad the VDP1
 * draws from all four corners still faced the camera, so the face went
 * missing for a frame (#889: on the native, ground faces of demo3d's flight
 * gone for one frame, the face behind showing). A triangle, p3 on p2 or on
 * p0, gives -z, the same test as before. The diagonals are at most 2 x 1023
 * dots long here (a corner past +-1023 goes to _pipeline_near_clip), so the
 * products fit in 32 bits, and each side of a diagonal in 16: y is a screen
 * point's low half and x the low half of its halves swapped, so neither is
 * taken out of the word before the subtraction (#928) */
static inline bool __always_inline
_face_backface_cull_test(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    const int16_t ac_x = cpu_instr_swapw(c) - cpu_instr_swapw(a);
    const int16_t ac_y = c - a;
    const int16_t bd_x = cpu_instr_swapw(d) - cpu_instr_swapw(b);
    const int16_t bd_y = d - b;

    return ((ac_x * bd_y) >= (ac_y * bd_x));
}

/* True when a screen point is further from the middle of the screen than the
 * limit, on either axis (#1124) */
static inline bool __always_inline
_inner_point_past(int16_vec2_t guard, int32_t x, int32_t y)
{
    const uint32_t guard_x = guard.x;
    const uint32_t guard_y = guard.y;

    return (((uint32_t)(x + guard_x) > (2 * guard_x)) ||
            ((uint32_t)(y + guard_y) > (2 * guard_y)));
}

static bool
_inner_points_past(int16_vec2_t guard, const int16_vec2_t *points)
{
    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        if (_inner_point_past(guard, points[k].x, points[k].y)) {
            return true;
        }
    }

    return false;
}

/* True when what is left of a quad within the inner guard covers the dots the
 * whole of it does. Not a line or a polyline, whose pieces have sides of their
 * own; nor shadow or half-transparency, which would be done twice on the dots
 * two pieces share (VDP1 User's Manual ST-013-R3, §6.4 Color Calculation,
 * pages 93 to 95); nor a quad with a corner turned in, one crossed over itself or
 * one with no area, which the VDP1's lines cover in a way of their own. Each
 * corner of the others turns the same way, the ones two points share turning
 * none. They go out whole, as with no limit */
static bool
_inner_quad_test(uint32_t control, uint32_t draw_mode,
    const int16_vec2_t *points)
{
    const uint32_t command = control & CTRL_COMMAND_MASK;

    if ((command != COMMAND_TYPE_DISTORTED_SPRITE) &&
        (command != COMMAND_TYPE_POLYGON)) {
        return false;
    }

    if ((draw_mode & PMOD_HALF_BACKGROUND) != 0) {
        return false;
    }

    /* The four sides, each 2047 dots at most on an axis: 16 bits, and the
     * SH-2 multiplies two of them in a cycle or two (muls.w) */
    const int16_t ab_x = points[1].x - points[0].x;
    const int16_t ab_y = points[1].y - points[0].y;
    const int16_t bc_x = points[2].x - points[1].x;
    const int16_t bc_y = points[2].y - points[1].y;
    const int16_t cd_x = points[3].x - points[2].x;
    const int16_t cd_y = points[3].y - points[2].y;
    const int16_t da_x = points[0].x - points[3].x;
    const int16_t da_y = points[0].y - points[3].y;

    /* The way each corner turns, from the side that gets to it to the one that
     * leaves it */
    const int32_t turn_a = (da_x * ab_y) - (da_y * ab_x);
    const int32_t turn_b = (ab_x * bc_y) - (ab_y * bc_x);
    const int32_t turn_c = (bc_x * cd_y) - (bc_y * cd_x);
    const int32_t turn_d = (cd_x * da_y) - (cd_y * da_x);

    /* Negative when a corner turns one way, and when one turns the other */
    const int32_t any_left = turn_a | turn_b | turn_c | turn_d;
    const int32_t any_right = -turn_a | -turn_b | -turn_c | -turn_d;

    return ((any_left ^ any_right) < 0);
}

/* A dot's coordinate on an axis, 0 for x and 1 for y, counted towards the end
 * of the axis a side of the limit is at: past that side when over the limit */
static inline int32_t __always_inline
_inner_coord(const int16_vec2_t *point, uint32_t axis, bool positive)
{
    const int32_t coord = ((const int16_t *)point)[axis];

    return (positive ? coord : -coord);
}

/* The Gouraud table's entry t of the way from entry a to entry b, t under 1:
 * each channel where the entry has it, to the nearest level. A channel's
 * difference is under 2^15 where the last one is, so its product by t is under
 * 2^31, and half a level more still is */
static inline uint16_t __always_inline
_inner_color_lerp(uint32_t a, uint32_t b, fix16_t t)
{
    uint32_t color = COLOR_MSB;

    for (uint32_t channel = 0; channel < COLOR_CHANNELS; channel++) {
        const uint32_t shift = channel * COLOR_CHANNEL_BITS;
        const uint32_t mask = COLOR_CHANNEL_MASK << shift;

        const int32_t from = a & mask;
        const int32_t to = b & mask;
        const int32_t half = FIX16(0.5f) << shift;

        color |= (uint32_t)(from + (((t * (to - from)) + half) >> 16)) & mask;
    }

    return color;
}

/* The corner the limit's cut makes on a side of what it cuts: where the side
 * from the corner in, inside the limit, to the corner out, past it, crosses the
 * limit on axis, at its positive end or its negative one. in_at and out_at are
 * the two corners' _inner_coord. The side is cut from its end inside, so two
 * faces that share it cut it at the same dot whichever way each goes along it,
 * and the corner's other coordinate is the nearest dot. Returns how far along
 * the side it is, for the colour */
static inline fix16_t __always_inline
_inner_side_cross(const int16_vec2_t *points, uint32_t in, uint32_t out,
    int32_t in_at, int32_t out_at, uint32_t axis, bool positive, int32_t limit,
    int16_vec2_t *made)
{
    cpu_divu_fix16_set(limit - in_at, out_at - in_at);

    const int32_t from = ((const int16_t *)&points[in])[axis ^ 1];
    const int32_t to = ((const int16_t *)&points[out])[axis ^ 1];

    const fix16_t t = cpu_divu_quotient_get();

    /* t is under 1 and the difference 2047 at most: 27 bits */
    const int32_t at = from + (((t * (to - from)) + FIX16(0.5f)) >> 16);

    ((int16_t *)made)[axis] = positive ? limit : -limit;
    ((int16_t *)made)[axis ^ 1] = at;

    return t;
}

static inline void __always_inline
_inner_corner_set(int16_vec2_t *points, uint16_t *colors, uint32_t to,
    int16_vec2_t point, uint32_t color)
{
    points[to] = point;

    if (colors != NULL) {
        colors[to] = color;
    }
}

static inline void __always_inline
_inner_corner_move(int16_vec2_t *points, uint16_t *colors, uint32_t to,
    uint32_t from)
{
    points[to] = points[from];

    if (colors != NULL) {
        colors[to] = colors[from];
    }
}

/* What is left of count corners within one side of the limit: axis no further
 * than limit dots from the middle, at its positive end or its negative one.
 * The corners are cut where they are, and how many are left is returned.
 *
 * What is cut has no corner turned in, so the corners past a side are together:
 * the two sides that cross the limit are cut there, and the corners between
 * them go. A corner on the limit stays, and its side is not cut. The corners
 * left keep their places: one corner past the side becomes two, and the corners
 * after it move up; two become two, and nothing moves, which is a quad cut
 * across; more, and the corners after them move down.
 *
 * The first corner of what is left is the one in the place of the first there
 * was, so a quad cut across keeps its character the way round it was: when
 * the first corner goes, the corner made on its side to the second, or, with
 * the second not inside either, the one made where the sides go out */
static inline uint32_t __always_inline
_inner_side_cut(int16_vec2_t *points, uint16_t *colors, uint32_t count,
    uint32_t axis, bool positive, int32_t limit)
{
    /* The corners past the side, corner i at bit i */
    uint32_t past = 0;
    uint32_t bit = 1;

    for (uint32_t i = 0; i < count; i++, bit <<= 1) {
        if (_inner_coord(&points[i], axis, positive) > limit) {
            past |= bit;
        }
    }

    /* None: the cuts before this one left them out */
    if (past == 0) {
        return count;
    }

    if (past == (bit - 1)) {
        return 0;
    }

    /* The corners past the side, first to last going round, and the ones
     * before and after them, which are not */
    uint32_t first;
    uint32_t last;
    uint32_t before;
    uint32_t after;

    uint32_t rest = past;

    if ((past & 1) == 0) {
        first = 0;

        do {
            first++;
            rest >>= 1;
        } while ((rest & 1) == 0);

        last = first;

        while ((rest & 2) != 0) {
            last++;
            rest >>= 1;
        }

        before = first - 1;
        after = ((last + 1) == count) ? 0 : (last + 1);
    } else {
        /* They go on from the end round to the start */
        last = 0;

        while ((rest & 2) != 0) {
            last++;
            rest >>= 1;
        }

        after = last + 1;
        before = after;
        rest >>= 2;

        while (((before + 1) < count) && ((rest & 1) == 0)) {
            before++;
            rest >>= 1;
        }

        first = ((before + 1) == count) ? 0 : (before + 1);
    }

    const int32_t before_at = _inner_coord(&points[before], axis, positive);
    const int32_t after_at = _inner_coord(&points[after], axis, positive);

    /* Where the sides leave the limit and where they come back in. A side with
     * its end on the limit is cut at that end, which stays */
    const bool leaves = (before_at < limit);
    const bool enters = (after_at < limit);

    int16_vec2_t leave_point = points[before];
    int16_vec2_t enter_point = points[after];
    uint32_t leave_color = 0;
    uint32_t enter_color = 0;

    if (leaves) {
        const fix16_t t = _inner_side_cross(points, before, first, before_at,
            _inner_coord(&points[first], axis, positive), axis, positive, limit,
            &leave_point);

        if (colors != NULL) {
            leave_color = _inner_color_lerp(colors[before], colors[first], t);
        }
    }

    if (enters) {
        const fix16_t t = _inner_side_cross(points, after, last, after_at,
            _inner_coord(&points[last], axis, positive), axis, positive, limit,
            &enter_point);

        if (colors != NULL) {
            enter_color = _inner_color_lerp(colors[after], colors[last], t);
        }
    }

    if ((past & 1) == 0) {
        /* The first corner stays. The corners made go where the first past the
         * side was, and the corners after the last past it follow them */
        const uint32_t made = (leaves ? 1 : 0) + (enters ? 1 : 0);
        const uint32_t from = last + 1;
        const uint32_t to = first + made;
        const uint32_t moved = count - from;

        if (to > from) {
            for (uint32_t i = moved; i > 0; i--) {
                _inner_corner_move(points, colors, to + i - 1, from + i - 1);
            }
        } else if (to < from) {
            for (uint32_t i = 0; i < moved; i++) {
                _inner_corner_move(points, colors, to + i, from + i);
            }
        }

        uint32_t at = first;

        if (leaves) {
            _inner_corner_set(points, colors, at, leave_point, leave_color);
            at++;
        }

        if (enters) {
            _inner_corner_set(points, colors, at, enter_point, enter_color);
        }

        return (to + moved);
    }

    if (enters && (last == 0)) {
        /* The first corner goes and the second is inside: the corner made on
         * the side between them takes the first's place, the corners inside
         * stay where they are, and the one made where the sides go out comes
         * after them */
        _inner_corner_set(points, colors, 0, enter_point, enter_color);

        if (!leaves) {
            return (before + 1);
        }

        _inner_corner_set(points, colors, before + 1, leave_point, leave_color);

        return (before + 2);
    }

    /* The first corner goes and the second is not inside: the first's place is
     * taken by where the sides go out, the corner made there or the corner on
     * the limit, then come where they come back in and the corners inside */
    const uint32_t head_color =
        (leaves || (colors == NULL)) ? leave_color : colors[before];
    const uint32_t end = leaves ? (before + 1) : before;

    uint32_t at = enters ? 2 : 1;

    for (uint32_t i = after; i < end; i++, at++) {
        _inner_corner_move(points, colors, at, i);
    }

    _inner_corner_set(points, colors, 0, leave_point, head_color);

    if (enters) {
        _inner_corner_set(points, colors, 1, enter_point, enter_color);
    }

    return at;
}

/* The limit's cut, on the screen: the quad in points is cut by x <= guard.x,
 * x >= -guard.x, y <= guard.y and y >= -guard.y in turn, in whole dots, by
 * those a corner of it is past alone. Returns how many corners are left, 0 when
 * what is left has no area, in points, which has room for INNER_CORNERS_MAX,
 * and their Gouraud tables' entries in colors, which is NULL for a quad without
 * them. A cut's corners are between the ones there were, so past no side those
 * weren't */
static uint32_t __noinline
_inner_corners_cut(int16_vec2_t guard, int16_vec2_t *points, uint16_t *colors)
{
    const int32_t guard_x = guard.x;
    const int32_t guard_y = guard.y;

    /* A bit a side, in the order they are cut in */
    uint32_t sides = 0;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const int32_t x = points[k].x;
        const int32_t y = points[k].y;

        if (x > guard_x) {
            sides |= 1 << 0;
        } else if (x < -guard_x) {
            sides |= 1 << 1;
        }

        if (y > guard_y) {
            sides |= 1 << 2;
        } else if (y < -guard_y) {
            sides |= 1 << 3;
        }
    }

    uint32_t count = POLYGON_CORNERS;

    for (uint32_t side = 0; sides != 0; side++, sides >>= 1) {
        if ((sides & 1) == 0) {
            continue;
        }

        count = _inner_side_cut(points, colors, count, side >> 1,
            ((side & 1) == 0), (side < 2) ? guard_x : guard_y);

        /* Two corners or one have no area */
        if (count < 3) {
            return 0;
        }
    }

    return count;
}

/* The Gouraud table that is a command's alone, whose entries its cut works out
 * again for each quad, or NULL for a command that shares its table, the depth
 * cue's level's, which every quad of it keeps. A table of light_gst_set's pool
 * is a command's alone: a lit face's, a face's that is turned, and a face's
 * quad cut by the near plane. A slave's record has its entries in it. The table
 * left is the program's, which other faces share: the command takes one of the
 * pool with its entries, read where the VDP1 reads them (_gouraud_table_at);
 * __light_gst_alloc stops on the pool's assert past its count (#144) */
static rgb1555_t *
_inner_table_get(vdp1_cmdt_t *cmdt, split_face_t *record)
{
    if (record != NULL) {
        return ((record->flags & SPLIT_FACE_LIT) != 0) ? record->colors : NULL;
    }

    const light_t * const light = __state.light;

    const uint32_t pool_slot = (uint16_t)(cmdt->cmd_grda - light->slot_base);

    if (pool_slot < light->gst_count) {
        return light->gouraud_tables[pool_slot].colors;
    }

    /* The Gouraud cue's table is its level's, with four equal entries: there
     * is nothing to cut in it. A face the cue leaves alone keeps the program's
     * (#1237), and with the cue from a table of colours a textured face does
     * (#1141) */
    if (RENDER_FLAG_TEST(DEPTH_CUE) &&
        (__state.render->depth_cue_colors == NULL) &&
        _face_cue_takes(cmdt->cmd_pmod, cmdt->cmd_colr,
            ((cmdt->cmd_ctrl & CTRL_COMMAND_MASK) <=
                CTRL_COMMAND_CHARACTER_LAST))) {
        return NULL;
    }

    const volatile uint16_t * const shared = _gouraud_table_at(
        VDP1_VRAM((uint32_t)cmdt->cmd_grda * sizeof(vdp1_gouraud_table_t)));

    const gst_slot_t gst_slot = __light_gst_alloc();
    rgb1555_t * const table = __light_gst_get(gst_slot)->colors;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        table[k].raw = shared[k];
    }

    cmdt->cmd_grda = __light_shading_slot_calculate(gst_slot);

    return table;
}

/* The inner guard's cut of a command that is whole (#1124): one a face, a
 * face's quad or a fixed list wrote as with no limit, in the sort already, or,
 * on the slave, in record. It becomes the first of the quads left of it, a fan
 * from its first vertex, and the others are copies of it with their own
 * vertices, next to it in its sort list: on the slave, in the records kept for
 * them, spare on. So what a command has besides its vertices is worked out
 * once, by what writes every command, and the cut reads none of the face.
 *
 * The vertices are cut as they go out, turned (_face_turn), and the first
 * vertex's place is kept (_inner_side_cut): a quad's first vertex is on the
 * screen whenever the command's was, and its character and its table's entries
 * are the way round the command's were. A command that the cut doesn't take
 * (_inner_quad_test) stays whole. One of which nothing is left within the limit
 * stays as one dot at the limit's corner, which is off the screen: the sort has
 * it */
static void __noinline
_inner_command_cut(vdp1_cmdt_t *cmdt, split_face_t *record,
    split_face_t *spare)
{
    const render_t * const render = __state.render;

    int16_vec2_t points[INNER_CORNERS_MAX];
    uint16_t entries[INNER_CORNERS_MAX];

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        points[k] = cmdt->cmd_vertices[k];
    }

    const uint32_t draw_mode = cmdt->cmd_pmod;

    if (!_inner_quad_test(cmdt->cmd_ctrl, draw_mode, points)) {
        return;
    }

    rgb1555_t *table;
    table = NULL;

    uint16_t *colors;
    colors = NULL;

    if ((draw_mode & PMOD_GOURAUD) != 0) {
        table = _inner_table_get(cmdt, record);

        if (table != NULL) {
            for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
                entries[k] = table[k].raw;
            }

            colors = entries;
        }
    }

    const int16_vec2_t guard = render->inner_guard;

    const uint32_t count = _inner_corners_cut(guard, points, colors);

    if (count == 0) {
        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            cmdt->cmd_vertices[k] = guard;
        }

        return;
    }

    /* With the limit at the screen's own sides every quad left is on it */
    const int16_vec2_t clip = INT16_VEC2_INITIALIZER(render->clip_x,
        render->clip_y);
    const bool on_screen = (guard.x <= clip.x) && (guard.y <= clip.y);

    for (uint32_t second = 1; (second + 1) < count; second += 2) {
        /* A corner left over makes a triangle: its last two vertices are one */
        const uint32_t fourth = min(second + 2, count - 1);

        const int16_vec2_t quad_points[POLYGON_CORNERS] = {
            points[0], points[second], points[second + 1], points[fourth]
        };

        vdp1_cmdt_t *quad;
        quad = cmdt;

        rgb1555_t *quad_table;
        quad_table = table;

        if (second != 1) {
            uint32_t shading_slot = cmdt->cmd_grda;

            if (record != NULL) {
                split_face_t * const added = spare;

                spare++;

                added->depth = record->depth;
                added->flags = record->flags &
                    (SPLIT_FACE_LIT | SPLIT_FACE_TEXTURED);

                quad = &added->cmdt;

                /* A record's entries are read when it is lit */
                if (table != NULL) {
                    quad_table = added->colors;
                }
            } else {
                quad = _cmdts_alloc();

                __sort_face_insert_after((cmdt - render->cmdts_pool) + 1);

                if (table != NULL) {
                    const gst_slot_t gst_slot = __light_gst_alloc();

                    quad_table = __light_gst_get(gst_slot)->colors;
                    shading_slot = __light_shading_slot_calculate(gst_slot);
                }
            }

            /* The words a command doesn't have are as its first quad's */
            quad->cmd_ctrl = cmdt->cmd_ctrl;
            quad->cmd_colr = cmdt->cmd_colr;
            quad->cmd_srca = cmdt->cmd_srca;
            quad->cmd_size = cmdt->cmd_size;
            quad->cmd_grda = shading_slot;
        }

        /* No pre-clipping for a quad wholly on the screen, as for a face
         * (_face_run) */
        quad->cmd_pmod = (on_screen || !_inner_points_past(clip, quad_points))
            ? (draw_mode | PMOD_PRE_CLIPPING_DISABLE)
            : draw_mode;

        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            quad->cmd_vertices[k] = quad_points[k];
        }

        if (quad_table != NULL) {
            quad_table[0].raw = entries[0];
            quad_table[1].raw = entries[second];
            quad_table[2].raw = entries[second + 1];
            quad_table[3].raw = entries[fourth];
        }
    }
}

/* The cut of the commands a CPU noted, once each is whole (_inner_note). They
 * are cut one after another, so the cut's code is read into the cache once for
 * all of them: cut each as it was written, it and what works out a face took
 * each other's lines of the 4 KB there are, some 50 misses more a command on
 * the native's count (docs/decisions.md, #1124) */
static void __noinline
_inner_notes_cut(inner_notes_t *notes, bool on_slave)
{
    const uint32_t count = notes->count;

    notes->count = 0;

    for (uint32_t i = 0; i < count; i++) {
        const uintptr_t note = notes->notes[i];

        if (!on_slave) {
            _inner_command_cut((vdp1_cmdt_t *)note, NULL, NULL);

            continue;
        }

        split_face_t * const record = (split_face_t *)note;

        _inner_command_cut(&record->cmdt, record, record - INNER_SPARES);
    }
}

/* A command with a corner past the inner guard is noted, and cut when its
 * mesh's faces are done, or when there is no room for one more note: by then it
 * is whole. The master's note is its command table; the slave's is its record,
 * the last of INNER_QUADS_MAX: the ones before it are kept for the quads the cut
 * adds, with no command until then (SPLIT_FACE_EMPTY). So the master's join
 * puts a face's quads in the sort in the order the master's own cut does, the
 * command's own on top and the last added under it, and both draw the same.
 * Room is made before the command is written: the cut takes command tables and
 * their entries in the sort, which go in pairs */
static inline void __always_inline
_inner_notes_room_make(inner_notes_t *notes, bool on_slave)
{
    if (notes->count == INNER_NOTES_MAX) {
        _inner_notes_cut(notes, on_slave);
    }
}

static void
_inner_note(inner_notes_t *notes, bool on_slave, uintptr_t note)
{
    _inner_notes_room_make(notes, on_slave);

    notes->notes[notes->count] = note;
    notes->count++;
}

/* The slave's notes of the records from first on, which their face leaves to
 * the master (_face_split): the notes are in the order of the records */
static void
_inner_notes_drop(const split_face_t *first)
{
    inner_notes_t * const notes = &_inner_slave_notes;

    while ((notes->count > 0) &&
           (notes->notes[notes->count - 1] >= (uintptr_t)first)) {
        notes->count--;
    }
}

/* A quad of _clip_piece_emit's with a corner past the inner guard: where its
 * command goes, in the sort or in a record with its depth, as that function
 * leaves one that isn't noted, and noted for the cut. On the slave the records
 * kept for the quads the cut adds come first, as a whole face's
 * (_inner_face_note), and the quad's own is in record_at. NULL when the records
 * aren't enough, which _face_split is told as for any quad */
static vdp1_cmdt_t * __noinline
_inner_piece_note(pipeline_t *pipeline, int32_t depth,
    split_face_t **record_at)
{
    split_face_t * const record = *record_at;

    if (record == NULL) {
        _inner_notes_room_make(&_inner_master_notes, false);

        vdp1_cmdt_t * const cmdt = _cmdts_alloc();

        __sort_insert(depth);

        _inner_note(&_inner_master_notes, false, (uintptr_t)cmdt);

        return cmdt;
    }

    if ((pipeline->records_end - record) < INNER_QUADS_MAX) {
        pipeline->record = pipeline->records_end + 1;

        return NULL;
    }

    pipeline->record = record + INNER_QUADS_MAX;

    for (uint32_t k = 0; k < INNER_SPARES; k++) {
        record[k].flags = SPLIT_FACE_EMPTY;
    }

    split_face_t * const own = &record[INNER_SPARES];

    own->depth = depth;
    own->flags = pipeline->polygon.flags.use_texture
        ? SPLIT_FACE_TEXTURED
        : 0;

    _inner_note(&_inner_slave_notes, true, (uintptr_t)own);

    *record_at = own;

    return &own->cmdt;
}

/* A face of _face_run's with a corner past the inner guard: where its command
 * goes, noted for the cut, which _face_run then writes as any other. On the
 * slave the records kept for the quads the cut adds come first, with no
 * command, and the face's own is the last, which _face_run goes on from, in
 * record_at. A face whose table is the program's is left to the master, which
 * reads it (_face_split), and so is one with no room for its quads: NULL then,
 * and record_at the record after the one that says so */
static vdp1_cmdt_t * __noinline
_inner_face_note(pipeline_t *pipeline, const faces_t *faces,
    const polygon_t *polygon, const attribute_t *attribute,
    split_face_t **record_at)
{
    split_face_t * const record = *record_at;

    if (record == NULL) {
        _inner_notes_room_make(&_inner_master_notes, false);

        vdp1_cmdt_t * const cmdt = _cmdts_alloc();

        _inner_note(&_inner_master_notes, false, (uintptr_t)cmdt);

        return cmdt;
    }

    const split_face_t * const records_end =
        pipeline->records_limit - (pipeline->polygons_end - (polygon + 1));

    if ((((faces->modes & FACES_LIT) == 0) &&
            _face_gouraud(faces, polygon->flags.use_texture, attribute)) ||
        ((records_end - record) < INNER_QUADS_MAX)) {
        *record_at = _face_defer(faces, polygon, record);

        return NULL;
    }

    for (uint32_t k = 0; k < INNER_SPARES; k++) {
        record[k].flags = SPLIT_FACE_EMPTY;
    }

    split_face_t * const own = &record[INNER_SPARES];

    _inner_note(&_inner_slave_notes, true, (uintptr_t)own);

    *record_at = own;

    return &own->cmdt;
}

/* True when a corner of a piece is past the coordinates the VDP1 takes,
 * -1024..1023, as a mesh's point is told (_point_past, #142) */
static bool
_vertex_range_test(const int16_vec2_t *screen_points)
{
    uint32_t biased = 0;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        biased |= (uint32_t)(screen_points[k].x + VDP1_VERTEX_BIAS);
        biased |= (uint32_t)(screen_points[k].y + VDP1_VERTEX_BIAS);
    }

    return (biased > VDP1_VERTEX_MASK);
}

/* The depth a face is sorted by, by its sort type, from its corners' depths as
 * depth_value_t holds them, the sort list over the outcode: none is before the
 * first list or past the last, so the words order as their lists, and the sum
 * of two has the sum of their lists over 2^16, the outcodes making no carry */
static inline uint32_t __always_inline
_face_depth_calculate(sort_type_t sort_type, uint32_t a, uint32_t b,
    uint32_t c, uint32_t d)
{
    switch (sort_type) {
    default:
    case SORT_TYPE_CENTER:
        return ((a + c) >> 17);
    case SORT_TYPE_MIN:
        return (min(min(a, b), min(c, d)) >> 16);
    case SORT_TYPE_MAX:
        return (max(max(a, b), max(c, d)) >> 16);
    }
}

/* What the master does for a face whose pieces libmic3d picked, or would have
 * (#959): of the pipeline's face, once it is known that it isn't culled whole,
 * as the join does with the slave's, so that both leave the same copies */
static void
_pipeline_note_give(pipeline_t *pipeline, const attribute_t *attribute)
{
    if (pipeline->note == SUBDIVIDE_NOTE_NONE) {
        return;
    }

    const texture_t * const texture =
        &pipeline->faces->textures[attribute->texture_slot];

    _subdivide_note_give(((uint32_t)texture->vram_index << 16) | texture->size,
        attribute->draw_mode.raw, pipeline->note);
}

static inline void
_subdivide_note_give(uint32_t texture, uint32_t draw_mode, uint32_t note)
{
    const render_t * const render = __state.render;

    render->subdivide_ops->face_note(render->subdivide_auto, texture,
        ((vdp1_cmdt_draw_mode_t){ .raw = draw_mode }).color_mode, note);
}

/* The pieces face polygon_index of the mesh, in the pipeline, is drawn as, or
 * NULL when it is drawn whole (#147): its texture has them, and a corner of it
 * is less than render_subdivide_set's distance in front of the eye (one behind
 * the eye is). The depths in the pipeline are whole sort lists, too coarse for
 * a distance of a few units, so the corners' own are worked out, for a face
 * whose texture has pieces only. For one that has none, the pieces libmic3d
 * picks (#959), with cut when a corner has no screen point */
static const texture_pieces_t *
_pipeline_pieces_get(pipeline_t *pipeline, uint32_t polygon_index, bool cut)
{
    const uint32_t modes = pipeline->faces->modes;

    pipeline->note = SUBDIVIDE_NOTE_NONE;

    if ((modes & FACES_SUBDIVIDE) == 0) {
        return NULL;
    }

    render_t * const render = __state.render;

    if (!pipeline->polygon.flags.use_texture) {
        return NULL;
    }

    const mesh_t * const mesh = render->mesh;
    const attribute_t * const attribute = &mesh->attributes[polygon_index];

    const texture_pieces_t * const pieces =
        __tlist_pieces_get(attribute->texture_slot);

    if (pieces == NULL) {
        if ((modes & FACES_SUBDIVIDE_AUTO) == 0) {
            return NULL;
        }

        return (render->subdivide_ops->face_test(render->subdivide_auto,
            pipeline->faces, polygon_index, cut, &pipeline->auto_pieces,
            &pipeline->note) ? &pipeline->auto_pieces : NULL);
    }

    const fix16_mat43_t * const view_matrix = render->view_matrix;
    const fix16_vec3_t * const m2 = &view_matrix->rotation.row[2];

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const fix16_vec3_t * const point =
            &mesh->points[pipeline->polygon.indices.p[k]];
        const fix16_t z =
            fix16_vec3_dot(m2, point) + view_matrix->translation.z;

        if (-z < render->subdivide_distance) {
            return pieces;
        }
    }

    return NULL;
}

/* Face polygon_index of the mesh, in the pipeline, as its texture's columns x
 * rows pieces (#147), left to right and top to bottom of its character, whose
 * upper left, upper right, lower right and lower left are at the face's
 * corners A, B, C and D (VDP1 User's Manual ST-013-R3, §7.6, page 124). When
 * the face's own control flips the character (Dir, §6.1, page 77), so does
 * each piece's, and the piece is taken from the other end */
static void
_pipeline_subdivide(pipeline_t *pipeline,
    uint32_t polygon_index, const texture_pieces_t *pieces)
{
    render_t * const render = __state.render;

    const attribute_t * const attribute =
        &render->mesh->attributes[polygon_index];

    const uint32_t columns = pieces->columns;
    const uint32_t rows = pieces->rows;

    /* Before anything is written to points below */
    __tlist_pieces_columns_check(columns);

    const bool flip_h =
        ((attribute->control.raw & VDP1_CMDT_CHAR_FLIP_H) != 0);
    const bool flip_v =
        ((attribute->control.raw & VDP1_CMDT_CHAR_FLIP_V) != 0);

    clip_corner_t corners[POLYGON_CORNERS];

    _clip_corners_load(pipeline, polygon_index, corners);

    /* A corner far enough that a difference of two could pass 32 bits (#980):
     * the points between them are then worked out in 64 */
    uint32_t far_bits = 0;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const fix16_vec3_t * const point = &corners[k].point;

        far_bits |= ((uint32_t)point->x + PIECES_SPAN_BIAS) |
            ((uint32_t)point->y + PIECES_SPAN_BIAS) |
            ((uint32_t)point->z + PIECES_SPAN_BIAS);
    }

    const bool far = ((far_bits & (PIECES_SPAN_BIAS << 1)) != 0);

    void (* const row_calculate)(const pipeline_t *, const clip_corner_t *,
        uint32_t, fix16_t, subdivide_point_t *) = far
        ? _subdivide_row_calculate_far : _subdivide_row_calculate;

    subdivide_point_t points[2][TEXTURE_PIECES_COLUMNS_MAX + 1];

    subdivide_point_t *upper = points[0];
    subdivide_point_t *lower = points[1];

    texture_t texture;

    texture.size = pieces->size;
    pipeline->piece_texture = &texture;

    row_calculate(pipeline, corners, columns, SUBDIVIDE_START, upper);

    const fix16_t step = SUBDIVIDE_END / rows;

    for (uint32_t row = 0; row < rows; row++) {
        /* The last row of points is the face's own side, with no error of
         * the step's division in it */
        const fix16_t v = ((row + 1) == rows) ? SUBDIVIDE_END : ((row + 1) * step);
        const uint32_t piece_row = flip_v ? (rows - 1 - row) : row;

        row_calculate(pipeline, corners, columns, v, lower);

        for (uint32_t column = 0; column < columns; column++) {
            const uint32_t piece_column =
                flip_h ? (columns - 1 - column) : column;

            texture.vram_index = pieces->vram_index +
                (((piece_column * rows) + piece_row) * pieces->stride);

            _subdivide_piece_emit(pipeline, polygon_index, &upper[column],
                &lower[column]);
        }

        subdivide_point_t * const swap = upper;

        upper = lower;
        lower = swap;
    }

    pipeline->piece_texture = NULL;
}

/* The columns + 1 points of a face drawn as pieces that are v of the way from
 * its side A-B to its side D-C: in view space, with their colours, and on the
 * screen when they are not before the near plane, as __points_xform works out
 * a mesh's */
static inline void __always_inline
_subdivide_row(const pipeline_t *pipeline,
    const clip_corner_t *corners, uint32_t columns, fix16_t v,
    subdivide_point_t *points, bool far)
{
    render_t * const render = __state.render;

    const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);

    const bool colored = pipeline->corners_colored;

    void (* const lerp)(const clip_corner_t *, const clip_corner_t *, fix16_t,
        clip_corner_t *, bool) = far ? _clip_corner_lerp_far : _clip_corner_lerp;

    clip_corner_t left;
    clip_corner_t right;

    lerp(&corners[0], &corners[3], v, &left, colored);
    lerp(&corners[1], &corners[2], v, &right, colored);

    const fix16_t step = SUBDIVIDE_END / columns;

    for (uint32_t i = 0; i <= columns; i++) {
        subdivide_point_t * const out = &points[i];
        const fix16_vec3_t * const point = &out->corner.point;

        const fix16_t u = (i == columns) ? SUBDIVIDE_END : (i * step);

        lerp(&left, &right, u, &out->corner, colored);

        out->z_value = _depth_normalize(point->z);

        if (out->z_value < 0) {
            continue;
        }

        if (perspective) {
            cpu_divu_fix16_set(render->screen_distance, point->z);

            const fix16_t depth_value = cpu_divu_quotient_get();

            out->screen_point.x = _screen_coord_calculate( depth_value, point->x);
            out->screen_point.y = _screen_coord_calculate(-depth_value, point->y);
        } else {
            out->screen_point.x =
                _screen_coord_calculate( render->ortho_size, point->x);
            out->screen_point.y =
                _screen_coord_calculate(-render->ortho_size, point->y);
        }
    }
}

/* _subdivide_row once for a face whose corners fit 32 bits, and once, apart
 * and cold, for one whose don't (#980): with a test of it inside the loop, a
 * face that doesn't need it cost 5 to 7% more (docs/decisions.md) */
static void
_subdivide_row_calculate(const pipeline_t *pipeline,
    const clip_corner_t *corners, uint32_t columns,
    fix16_t v, subdivide_point_t *points)
{
    _subdivide_row(pipeline, corners, columns, v, points, false);
}

static void
_subdivide_row_calculate_far(const pipeline_t *pipeline,
    const clip_corner_t *corners, uint32_t columns,
    fix16_t v, subdivide_point_t *points)
{
    _subdivide_row(pipeline, corners, columns, v, points, true);
}

/* One piece of a face drawn as pieces, between upper[0], upper[1], lower[1]
 * and lower[0], its corners A, B, C and D: cut as a face is when it has a
 * corner before the near plane or past the VDP1's coordinates (#112, #142),
 * and then what a cut face's quads go through */
static void
_subdivide_piece_emit(pipeline_t *pipeline,
    uint32_t polygon_index, subdivide_point_t *upper,
    subdivide_point_t *lower)
{
    static const uint32_t piece[POLYGON_CORNERS] = {
        0, 1, 2, 3
    };

    subdivide_point_t * const points[POLYGON_CORNERS] = {
        &upper[0], &upper[1], &lower[1], &lower[0]
    };

    /* Room for what a cut can leave of a piece */
    const clip_corner_t *corners[CLIP_CORNERS_MAX];
    int16_vec2_t screen_points[CLIP_CORNERS_MAX];
    int16_t z_values[CLIP_CORNERS_MAX];

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        corners[k] = &points[k]->corner;
        z_values[k] = points[k]->z_value;
    }

    bool cut;
    cut = (_depth_min_calculate(z_values) < 0);

    if (!cut) {
        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            screen_points[k] = points[k]->screen_point;
        }

        cut = _vertex_range_test(screen_points);
    }

    if (cut) {
        clip_corner_t made[CLIP_MADE_MAX];

        /* A point is another corner in each piece that has it (#1227) */
        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            points[k]->corner.sides = CORNER_SIDES(k);
        }

        const uint32_t count =
            _clip_corners_project(pipeline, corners, made, screen_points,
                z_values);

        _clip_fan_emit(pipeline, polygon_index, corners, screen_points, z_values,
            count);
    } else {
        _clip_piece_emit(pipeline, polygon_index, corners, screen_points, z_values,
            piece);
    }
}

/* Face polygon_index of the mesh, in the pipeline, has a corner before the
 * near plane (#112), or is in front with a corner past the VDP1's
 * coordinates (#142): it is cut by the clip planes, the orthographic
 * camera's its own (#145), and what is left goes to the command list as a
 * fan of quads, each a face of its own from the far cull on. When it is drawn
 * as pieces (#147) the cut only tells whether any of it is left and which way
 * it looks, and each piece is cut on its own */
static void
_pipeline_near_clip(pipeline_t *pipeline, uint32_t polygon_index)
{
    clip_corner_t face[POLYGON_CORNERS];
    clip_corner_t made[CLIP_MADE_MAX];
    const clip_corner_t *corners[CLIP_CORNERS_MAX] = {
        &face[0], &face[1], &face[2], &face[3]
    };
    int16_vec2_t screen_points[CLIP_CORNERS_MAX];
    int16_t z_values[CLIP_CORNERS_MAX];

    pipeline->note = SUBDIVIDE_NOTE_NONE;

    _clip_corners_load(pipeline, polygon_index, face);

    const uint32_t count =
        _clip_corners_project(pipeline, corners, made, screen_points,
                z_values);

    /* Nothing is left: the face is entirely before the near plane, or past
     * a guard plane, so off screen */
    if (count == 0) {
        return;
    }

    if (pipeline->polygon.flags.plane_type != PLANE_TYPE_DOUBLE) {
        if (_clip_backface_cull_test(screen_points, count)) {
            return;
        }
    }

    /* The side seen, for one light's level (#580): what is left of the face
     * lies in its plane, so its quads are seen from the face's side */
    if (__shade_enabled() && __shade_side_wanted()) {
        pipeline->back_seen =
            (pipeline->polygon.flags.plane_type == PLANE_TYPE_DOUBLE) &&
            _clip_backface_cull_test(screen_points, count);
    }

    const texture_pieces_t * const pieces =
        _pipeline_pieces_get(pipeline, polygon_index, true);

    if (pieces != NULL) {
        _pipeline_subdivide(pipeline, polygon_index, pieces);
    } else {
        _clip_fan_emit(pipeline, polygon_index, corners, screen_points, z_values,
            count);
    }
}

/* The four corners of a face, or of a piece of one (#147), cut by the clip
 * planes, with their screen points and depths. Returns how many are left, 0
 * when none, in corners: the ones given and, in made, the ones the cut makes.
 * made has room for CLIP_MADE_MAX, and the others for CLIP_CORNERS_MAX */
static uint32_t
_clip_corners_project(const pipeline_t *pipeline,
    const clip_corner_t **corners, clip_corner_t *made,
    int16_vec2_t *screen_points, int16_t *z_values)
{
    render_t * const render = __state.render;

    const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);

    const uint32_t count = _clip_corners_cut(pipeline, corners, made);

    for (uint32_t i = 0; i < count; i++) {
        const fix16_vec3_t * const point = &corners[i]->point;
        const fix16_t z = point->z;

        /* As _points_project projects a point, the depth worked out while the
         * divider divides */
        if (perspective) {
            cpu_divu_fix16_set(render->screen_distance, z);
        }

        /* A corner the cut put on the near plane is at the first sort list,
         * (-z - near) / (far - near) = 0, which the fix16 rounding of the
         * depth scale can floor to -1 */
        z_values[i] = max(_depth_normalize(z), 0);

        /* As __points_xform's orthographic camera projects a point */
        const fix16_t scale =
            perspective ? (fix16_t)cpu_divu_quotient_get() : render->ortho_size;

        screen_points[i].x = fix16_high_mul( scale, point->x);
        screen_points[i].y = fix16_high_mul(-scale, point->y);
    }

    return count;
}

/* _face_backface_cull_test on what is left of a cut face, which lies in
 * its plane and so faces the way it does: twice its signed area, the sum of
 * x_i y_(i+1) - x_(i+1) y_i, is (B - A) x (C - A) for a triangle, -z of that
 * test, so the face is culled when the sum is >= 0 */
static bool
_clip_backface_cull_test(const int16_vec2_t *screen_points, uint32_t count)
{
    int32_t area = 0;

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t next = ((i + 1) == count) ? 0 : (i + 1);

        area += (screen_points[i].x * screen_points[next].y) -
                (screen_points[next].x * screen_points[i].y);
    }

    return (area >= 0);
}

/* What is left of a cut face, or of a piece of one (#147), as a fan of quads
 * from corner 0, each two triangles of it; the last is a triangle that repeats
 * its last corner when the count is odd */
static void
_clip_fan_emit(pipeline_t *pipeline,
    uint32_t polygon_index, const clip_corner_t * const *corners,
    const int16_vec2_t *screen_points, const int16_t *z_values,
    uint32_t count)
{
    uint32_t quad[POLYGON_CORNERS];

    /* The fan's first quad can have a side on the edge a plane made (#1227,
     * #1230) */
    if (pipeline->polygon.flags.use_texture && (count >= POLYGON_CORNERS) &&
        _clip_quad_choose(corners, screen_points, count, quad)) {
        _clip_quad_emit(pipeline, polygon_index, corners, screen_points,
            z_values, count, quad);

        return;
    }

    for (uint32_t first = 1; (first + 1) < count; first += 2) {
        const uint32_t piece[POLYGON_CORNERS] = {
            0, first, first + 1, min(first + 2, count - 1)
        };

        _clip_piece_emit(pipeline, polygon_index, corners, screen_points, z_values,
            piece);
    }
}

/* The quad of what is left of a cut textured face, of four corners or more,
 * that keeps the character along the face (#1227, #1230), each corner its
 * index in corners, A to D; false when the fan's first quad keeps it already,
 * or when no two opposite sides of the face are left.
 *
 * The VDP1 draws a character line by line between the quad's sides A-D and
 * B-C, so when what is left of the face's sides D-A and B-C are those two, each
 * column of the character is a line of the face; with A-B and D-C on the face's
 * it is the rows. The fan from the first corner could put the character a
 * quarter turn round or off the face's lines: with the near plane past A and B
 * and then a guard, or with B or C alone cut off by one plane.
 *
 * The fan's first quad stays where it has two opposite sides of the face's in
 * their places, A or D alone cut off and four corners in theirs (#1134): their
 * commands don't change. Otherwise, with both pairs left, the one whose quad
 * is larger on the screen leaves the less out of it, the columns' when they
 * are as large */
static bool
_clip_quad_choose(const clip_corner_t * const *corners,
    const int16_vec2_t *screen_points, uint32_t count, uint32_t *quad)
{
    /* The corner each side left starts from, count for none */
    uint32_t start[POLYGON_CORNERS] = { count, count, count, count };

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t next = ((i + 1) == count) ? 0 : (i + 1);
        const uint32_t sides = corners[i]->sides & corners[next]->sides;

        for (uint32_t side = 0; side < POLYGON_CORNERS; side++) {
            if ((sides & (1U << side)) != 0) {
                start[side] = i;
            }
        }
    }

    /* The fan's first quad is corners 0 to 3; its side from 3 back to 0 is one
     * of the face's when both are on it */
    if (((start[SIDE_AB] == 0) && (start[SIDE_CD] == 2)) ||
        ((start[SIDE_BC] == 1) &&
         ((corners[3]->sides & corners[0]->sides & (1U << SIDE_DA)) != 0))) {
        return false;
    }

    const bool columns = (start[SIDE_DA] != count) && (start[SIDE_BC] != count);
    const bool rows = (start[SIDE_AB] != count) && (start[SIDE_CD] != count);

    if (!columns && !rows) {
        return false;
    }

    int32_t largest = -1;

    for (uint32_t pair = 0; pair < 2; pair++) {
        if (!((pair == 0) ? columns : rows)) {
            continue;
        }

        uint32_t tried[POLYGON_CORNERS];

        if (pair == 0) {
            /* D-A goes from D to A, B-C from B to C */
            const uint32_t da = start[SIDE_DA];
            const uint32_t bc = start[SIDE_BC];

            tried[0] = ((da + 1) == count) ? 0 : (da + 1);
            tried[1] = bc;
            tried[2] = ((bc + 1) == count) ? 0 : (bc + 1);
            tried[3] = da;
        } else {
            const uint32_t ab = start[SIDE_AB];
            const uint32_t cd = start[SIDE_CD];

            tried[0] = ab;
            tried[1] = ((ab + 1) == count) ? 0 : (ab + 1);
            tried[2] = cd;
            tried[3] = ((cd + 1) == count) ? 0 : (cd + 1);
        }

        /* Twice the area on the screen, as _clip_backface_cull_test's */
        int32_t area = 0;

        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            const int16_vec2_t * const a = &screen_points[tried[k]];
            const int16_vec2_t * const b = &screen_points[tried[(k + 1) & 3]];

            area += (a->x * b->y) - (b->x * a->y);
        }

        area = (area < 0) ? -area : area;

        if (area > largest) {
            largest = area;

            for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
                quad[k] = tried[k];
            }
        }
    }

    return true;
}

/* The quad _clip_quad_choose chose, and what of the face is left beyond each
 * of its sides, as a fan of its own: corners past the guard, off the screen */
static void __noinline
_clip_quad_emit(pipeline_t *pipeline,
    uint32_t polygon_index, const clip_corner_t * const *corners,
    const int16_vec2_t *screen_points, const int16_t *z_values,
    uint32_t count, const uint32_t *quad)
{
    _clip_piece_emit(pipeline, polygon_index, corners, screen_points, z_values,
        quad);

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const uint32_t from = quad[k];
        const uint32_t to = quad[(k + 1) & 3];
        /* The corners from one to the other, both counted */
        const uint32_t length =
            (((to >= from) ? (to - from) : ((to + count) - from))) + 1;

        for (uint32_t first = 1; (first + 1) < length; first += 2) {
            const uint32_t at[POLYGON_CORNERS] = {
                0, first, first + 1, min(first + 2, length - 1)
            };

            uint32_t piece[POLYGON_CORNERS];

            for (uint32_t n = 0; n < POLYGON_CORNERS; n++) {
                piece[n] = from + at[n];

                if (piece[n] >= count) {
                    piece[n] -= count;
                }
            }

            _clip_piece_emit(pipeline, polygon_index, corners, screen_points,
                z_values, piece);
        }
    }
}

/* The corners of face polygon_index in view space, as _points_project
 * works them out, each with the colour libmic3d gives it: with lighting, its
 * vertex's light before the floor; without, the face's own Gouraud table
 * when its draw mode shades it. Otherwise nothing reads their channels, and
 * they are left as they were (corners_colored) */
static void
_clip_corners_load(pipeline_t *pipeline,
    uint32_t polygon_index, clip_corner_t *corners)
{
    const faces_t * const faces = pipeline->faces;

    const mesh_t * const mesh = faces->mesh;
    const fix16_mat43_t * const view_matrix = faces->view_matrix;

    const fix16_vec3_t * const m0 = &view_matrix->rotation.row[0];
    const fix16_vec3_t * const m1 = &view_matrix->rotation.row[1];
    const fix16_vec3_t * const m2 = &view_matrix->rotation.row[2];

    const attribute_t * const attribute = &mesh->attributes[polygon_index];

    const bool lit = __light_enabled();
    const bool gouraud =
        _face_gouraud(faces, pipeline->polygon.flags.use_texture, attribute);

    const volatile uint16_t *table = NULL;

    if (!lit && gouraud) {
        table = _gouraud_table_read(attribute->shading_slot);
    }

    pipeline->corners_colored = lit || gouraud;

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const uint16_t index = pipeline->polygon.indices.p[k];
        const fix16_vec3_t * const point = &mesh->points[index];

        corners[k].sides = CORNER_SIDES(k);
        corners[k].point.x =
            fix16_vec3_inline_dot(m0, point) + view_matrix->translation.x;
        corners[k].point.y =
            fix16_vec3_inline_dot(m1, point) + view_matrix->translation.y;
        corners[k].point.z =
            fix16_vec3_inline_dot(m2, point) + view_matrix->translation.z;

        if (lit) {
            __light_vertex_channels(faces->light_matrix,
                &mesh->normals[index], corners[k].channels);
        } else if (gouraud) {
            const uint32_t red = table[k];
            const uint32_t green = red >> COLOR_CHANNEL_BITS;
            const uint32_t blue = green >> COLOR_CHANNEL_BITS;

            corners[k].channels[0] = fix16_int32_from(red & COLOR_CHANNEL_MASK);
            corners[k].channels[1] = fix16_int32_from(green & COLOR_CHANNEL_MASK);
            corners[k].channels[2] = fix16_int32_from(blue & COLOR_CHANNEL_MASK);
        }
    }
}

/* Sutherland-Hodgman: the polygon of the four corners is cut by each clip plane
 * in turn, the near plane w >= near first, w = -z, keeping a corner inside it
 * (distance >= 0) and making one, in made, where an edge crosses it. Returns
 * how many corners are left, 0 when none, in corners. The guard planes are at
 * |x| = guard w and |y| = guard w for the perspective camera, guard its slope
 * G / d, and at |x| = guard and |y| = guard for the orthographic camera, guard
 * its G / s (#145) */
static uint32_t
_clip_corners_cut(const pipeline_t *pipeline,
    const clip_corner_t **corners, clip_corner_t *made)
{
    const render_t * const render = __state.render;

    const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);
    const bool colored = pipeline->corners_colored;
    const bool textured = pipeline->polygon.flags.use_texture;
    const fix16_t near = render->near;
    const fix16_t guard = perspective ? render->guard_slope : render->guard_reach;
    const uint32_t limit =
        perspective ? render->guard_slope_limit : render->guard_reach_limit;

    const clip_corner_t * const made_end = &made[CLIP_MADE_MAX];

    const clip_corner_t *buffer[CLIP_CORNERS_MAX];
    fix16_t distances[CLIP_CORNERS_MAX];

    const clip_corner_t **in = corners;
    const clip_corner_t **out = buffer;

    uint32_t count = POLYGON_CORNERS;

    /* Negative when any is */
    fix16_t any;
    any = 0;

    /* Each coordinate plus limit, under 2 limit as an unsigned number while
     * it is within -limit..limit - 1, and so is the OR of them all, limit
     * being a power of two: the near plane's distance too (#964) */
    uint32_t far_bits = (uint32_t)near + limit;

    for (uint32_t i = 0; i < POLYGON_CORNERS; i++) {
        const fix16_vec3_t * const point = &corners[i]->point;
        const fix16_t distance = -point->z - near;

        distances[i] = distance;
        any |= distance;

        far_bits |= ((uint32_t)point->x + limit) |
            ((uint32_t)point->y + limit) | ((uint32_t)point->z + limit);
    }

    /* A corner far enough that a distance could pass 32 bits (#964) */
    if (__builtin_expect(far_bits >= (limit << 1), 0)) {
        return _clip_corners_cut_far(pipeline, corners, made);
    }

    if (any < 0) {
        count = _clip_plane_cut(in, count, distances, out, &made, made_end,
            colored, textured);

        if (count == 0) {
            return 0;
        }

        in = buffer;
        out = corners;
    }

    if (guard != CLIP_GUARD_NONE) {
        fix16_t reaches[CLIP_CORNERS_MAX];

        /* The corners a plane's cut makes are tested against the ones after
         * it. A plane nothing is past leaves the corners as they are (#928) */
        uint32_t past = _clip_guards_past(in, count, perspective, guard, reaches);

        for (uint32_t plane = CLIP_GUARD_X_MAX; (plane != 0) && (past != 0);
             plane >>= 1) {
            if ((past & plane) == 0) {
                continue;
            }

            const bool on_x = (plane & (CLIP_GUARD_X_MAX | CLIP_GUARD_X_MIN)) != 0;
            const bool is_max = (plane & (CLIP_GUARD_X_MAX | CLIP_GUARD_Y_MAX)) != 0;

            for (uint32_t i = 0; i < count; i++) {
                const fix16_vec3_t * const point = &in[i]->point;
                const fix16_t coord = on_x ? point->x : point->y;

                distances[i] = is_max ? (reaches[i] - coord) : (reaches[i] + coord);
            }

            count = _clip_plane_cut(in, count, distances, out, &made, made_end,
                colored, textured);

            if (count == 0) {
                return 0;
            }

            const clip_corner_t ** const swap = in;

            in = out;
            out = swap;

            past = _clip_guards_past(in, count, perspective, guard, reaches);
        }
    }

    if (in != corners) {
        for (uint32_t i = 0; i < count; i++) {
            corners[i] = in[i];
        }
    }

    return count;
}

/* The guard planes a corner is past, CLIP_GUARD_*, and how far from the eye's
 * axis they are at each corner */
static inline uint32_t __always_inline
_clip_guards_past(const clip_corner_t * const *corners, uint32_t count,
    bool perspective, fix16_t guard, fix16_t *reaches)
{
    uint32_t past = 0;

    for (uint32_t i = 0; i < count; i++) {
        const fix16_vec3_t * const point = &corners[i]->point;

        const uint32_t reach =
            (uint32_t)(perspective ? fix16_mul(guard, -point->z) : guard);
        const uint32_t x = point->x;
        const uint32_t y = point->y;

        reaches[i] = reach;

        /* Each distance's sign */
        uint32_t signs;
        signs = (reach - x) >> 31;
        signs = (signs << 1) | ((reach + x) >> 31);
        signs = (signs << 1) | ((reach - y) >> 31);
        signs = (signs << 1) | ((reach + y) >> 31);

        past |= signs;
    }

    return past;
}

/* The count corners of in cut by one plane, each at its distance from it, >= 0
 * inside: what is left goes to out, the corners made to *made, which moves past
 * them. Returns how many are left, and 0, the face dropped, when made has no
 * room for one more (CLIP_MADE_MAX).
 *
 * A textured face's character has its corners on the vertices in the order they
 * are written, A upper-left and on round (VDP1 User's Manual ST-013-R3, 7.6).
 * The walk from A writes them in other places when a quad's A and B are both
 * past the plane, and there _clip_corners_place puts them back (#1134,
 * #1193). Every other quad comes out in place */
static uint32_t
_clip_plane_cut(const clip_corner_t * const *in, uint32_t count,
    const fix16_t *distances, const clip_corner_t **out, clip_corner_t **made,
    const clip_corner_t *made_end, bool colored, bool textured)
{
    clip_corner_t *corner = *made;
    uint32_t out_count = 0;

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t next = ((i + 1) == count) ? 0 : (i + 1);

        const fix16_t dc = distances[i];
        const fix16_t dn = distances[next];

        if (dc >= 0) {
            out[out_count] = in[i];
            out_count++;
        }

        /* An edge from one side to the other */
        if ((dc ^ dn) < 0) {
            if (corner == made_end) {
                return 0;
            }

            const clip_corner_t * const a = in[i];
            const clip_corner_t * const b = in[next];

            /* The corner is at dc / (dc - dn) of the edge, which the divider
             * works out meanwhile */
            cpu_divu_fix16_set(dc, dc - dn);

            const fix16_t x = b->point.x - a->point.x;
            const fix16_t y = b->point.y - a->point.y;
            const fix16_t z = b->point.z - a->point.z;

            out[out_count] = corner;
            out_count++;

            const fix16_t t = cpu_divu_quotient_get();

            corner->sides = a->sides & b->sides;
            corner->point.x = a->point.x + fix16_mul(t, x);
            corner->point.y = a->point.y + fix16_mul(t, y);
            corner->point.z = a->point.z + fix16_mul(t, z);

            if (colored) {
                _clip_corner_colors_lerp(a, b, t, corner);
            }

            corner++;
        }
    }

    *made = corner;

    if (textured && (count == POLYGON_CORNERS) &&
        ((distances[0] & distances[1]) < 0)) {
        out_count = _clip_corners_place(out, out_count, distances[2] >= 0,
            distances[3] >= 0);
    }

    return out_count;
}

/* What is left of a textured quad whose A and B are past a plane, each corner
 * in its place; returns how many there are.
 *
 * With C and D inside, the walk leaves the corner made on B-C, C, D and the one
 * made on D-A, the character a quarter turn round: the last goes first, in A's
 * place (#1134).
 *
 * With one corner left, it and the two made on its sides can all be in place,
 * and the vertex of the corner across from it repeats one of the two (#1193).
 * It repeats the one of its own side A-B or C-D: the VDP1 draws a line a row of
 * the character, from side A-D to side B-C, so that side as a point makes one
 * row a dot. A side A-D or B-C as a point would start every line on one dot,
 * drawn over and over, and blended each time when half-transparent. With A or
 * B left, the walk and the fan, which repeats the last of three, already do
 * so. With C left it is the corner made on B-C twice, C and the one made on
 * C-D; with D left, the one made on D-A twice, the one made on C-D and D */
static inline uint32_t __always_inline
_clip_corners_place(const clip_corner_t **corners, uint32_t count,
    bool c_inside, bool d_inside)
{
    if (c_inside) {
        const clip_corner_t * const first = d_inside ? corners[3] : corners[0];

        corners[3] = corners[2];
        corners[2] = corners[1];
        corners[1] = corners[0];
        corners[0] = first;
    } else if (d_inside) {
        corners[3] = corners[1];
        corners[1] = corners[2];
        corners[2] = corners[0];
        corners[0] = corners[1];
    } else {
        return count;
    }

    return POLYGON_CORNERS;
}

/* The corner at t along the edge from a to b, its colour too when something
 * reads it (corners_colored) */
static void
_clip_corner_lerp(const clip_corner_t *a, const clip_corner_t *b, fix16_t t,
    clip_corner_t *out, bool colored)
{
    out->point.x = a->point.x + fix16_mul(t, b->point.x - a->point.x);
    out->point.y = a->point.y + fix16_mul(t, b->point.y - a->point.y);
    out->point.z = a->point.z + fix16_mul(t, b->point.z - a->point.z);

    if (colored) {
        _clip_corner_colors_lerp(a, b, t, out);
    }
}

/* _clip_corner_lerp for b - a past 32 bits (#980), the same point bit for bit
 * where it fits them */
static void
_clip_corner_lerp_far(const clip_corner_t *a, const clip_corner_t *b, fix16_t t,
    clip_corner_t *out, bool colored)
{
    out->point.x = _clip_lerp_wide(a->point.x, b->point.x, t);
    out->point.y = _clip_lerp_wide(a->point.y, b->point.y, t);
    out->point.z = _clip_lerp_wide(a->point.z, b->point.z, t);

    if (colored) {
        _clip_corner_colors_lerp(a, b, t, out);
    }
}

static inline void __always_inline
_clip_corner_colors_lerp(const clip_corner_t *a, const clip_corner_t *b,
    fix16_t t, clip_corner_t *out)
{
    out->channels[0] =
        a->channels[0] + fix16_mul(t, b->channels[0] - a->channels[0]);
    out->channels[1] =
        a->channels[1] + fix16_mul(t, b->channels[1] - a->channels[1]);
    out->channels[2] =
        a->channels[2] + fix16_mul(t, b->channels[2] - a->channels[2]);
}

/* A corner's colour as a Gouraud table's entry. The cut of two channels in
 * 0..31 is in 0..31, but for the rounding of fix16_mul, which can leave it a
 * step below 0 */
static inline uint16_t __always_inline
_clip_corner_entry(const clip_corner_t *corner)
{
    const uint32_t red = max(fix16_int32_to(corner->channels[0]), 0);
    const uint32_t green = max(fix16_int32_to(corner->channels[1]), 0);
    const uint32_t blue = max(fix16_int32_to(corner->channels[2]), 0);

    return (COLOR_MSB | red | (green << COLOR_CHANNEL_BITS) |
        (blue << (2 * COLOR_CHANNEL_BITS)));
}

/* One quad of a cut face: corners piece[0..3] of what is left, with their
 * screen points and depths, goes through what a whole face goes through
 * after the near test: the far and off screen culls, the sort, the
 * orientation, its Gouraud table and its command table. On the slave (the
 * pipeline has records, #1014) it goes to the next one, with its table's
 * entries, and _faces_join takes it what is the master's */
static void
_clip_piece_emit(pipeline_t *pipeline,
    uint32_t polygon_index, const clip_corner_t * const *corners,
    const int16_vec2_t *screen_points, const int16_t *z_values,
    const uint32_t *piece)
{
    render_t * const render = __state.render;

    const int32_t last_list = _sort_last_list();

    int16_vec2_t points[POLYGON_CORNERS];
    /* As depth_value_t's raw, with OUTCODE_NONE */
    uint32_t depths[POLYGON_CORNERS];

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        const uint32_t corner = piece[k];
        const int32_t list = z_values[corner];

        if (list > last_list) {
            return;
        }

        points[k] = screen_points[corner];
        depths[k] = (uint32_t)list << 16;
    }

    uint32_t and_flags;
    uint32_t or_flags;

    const uint32_t clip_flags =
        _clip_flags_calculate(points, &and_flags, &or_flags);

    if (and_flags != CLIP_FLAGS_NONE) {
        return;
    }

    const attribute_t * const attribute =
        &pipeline->faces->attributes[polygon_index];

    const int32_t depth = _face_depth_calculate(pipeline->polygon.flags.sort_type,
        depths[0], depths[1], depths[2], depths[3]);

    /* The depth cue's colour of a quad of an untextured face (#1141), as a
     * whole face's (_face_run), told before the quad takes anything */
    uint32_t cue_color;
    cue_color = 0;

    if (((pipeline->faces->modes & FACES_CUE_COLORS) != 0) &&
        !pipeline->polygon.flags.use_texture) {
        cue_color = __shade_face_cue_color(pipeline->faces, depth,
            attribute->texture_slot);

        if (cue_color == 0) {
            return;
        }
    }

    split_face_t *record;
    record = pipeline->record;

    const bool on_slave = (record != NULL);

    vdp1_cmdt_t *cmdt;

    /* A quad with a corner past the inner guard is noted for its cut (#1124),
     * and written as any other: asked here, as before the limit, so a quad
     * that isn't noted pays nothing for it */
    if ((or_flags != CLIP_FLAGS_NONE) &&
        (render->inner_guard.x != INNER_GUARD_NONE) &&
        _inner_points_past(render->inner_guard, points)) {
        split_face_t *noted;
        noted = record;

        cmdt = _inner_piece_note(pipeline, depth, &noted);

        if (cmdt == NULL) {
            return;
        }

        record = noted;
    } else {
        if (on_slave) {
            /* One past the end tells _face_split that they weren't enough */
            if (record >= pipeline->records_end) {
                pipeline->record = pipeline->records_end + 1;

                return;
            }

            pipeline->record = record + 1;
        }

        cmdt = on_slave ? &record->cmdt : _cmdts_alloc();

        if (on_slave) {
            record->depth = depth;
            record->flags = pipeline->polygon.flags.use_texture
                ? SPLIT_FACE_TEXTURED
                : 0;
        } else {
            __sort_insert(depth);
        }
    }

    uint32_t control =
        _face_control_link((uint32_t)attribute->control.raw << 16) >> 16;
    uint32_t draw_mode = attribute->draw_mode.raw;
    uint32_t color = attribute->palette_data.raw;
    uint32_t shading_slot;

    uint32_t turn = ORIENT_TURN_NONE;

    if (or_flags == CLIP_FLAGS_NONE) {
        draw_mode |= PMOD_PRE_CLIPPING_DISABLE;
    } else {
        turn = _face_turn(clip_flags);
        control ^= _face_turn_flips(clip_flags);
    }

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        cmdt->cmd_vertices[k] = points[k ^ turn];
    }

    /* A quad whose colours are not its face's corners' needs a table of its
     * own: with lighting every face has one; without, a shaded face's
     * table holds its whole corners' colours. The tables are libmic3d's
     * own, light_gst_set's, put with the lit ones; __light_gst_alloc stops
     * on the pool's assert past its count (#144) */
    const bool textured = pipeline->polygon.flags.use_texture;

    if (__light_enabled() ||
        _face_gouraud(pipeline->faces, textured, attribute)) {
        rgb1555_t *colors;

        if (on_slave) {
            record->flags |= SPLIT_FACE_LIT;
            colors = record->colors;
            shading_slot = 0;
        } else {
            const gst_slot_t gst_slot = __light_gst_alloc();

            colors = __light_gst_get(gst_slot)->colors;
            shading_slot = __light_shading_slot_calculate(gst_slot);
        }

        for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
            /* The corner vertex k is of what is left, so the colours follow
             * the corners as they are turned */
            colors[k].raw = _clip_corner_entry(corners[piece[k ^ turn]]);
        }
    } else {
        shading_slot = __gst_slot_calculate(attribute->shading_slot);
    }

    if (cue_color != 0) {
        color = cue_color;
        draw_mode &= ~PMOD_GOURAUD;
    } else if (__light_flat_enabled() && !textured && __shade_color_lit(color)) {
        const faces_t * const faces = pipeline->faces;
        const fix16_vec3_t * const normal =
            &faces->mesh->polygon_normals[polygon_index];

        color = ((faces->modes & FACES_SIDED) != 0)
            ? __shade_face_level(color, normal, faces->flat_row,
                pipeline->back_seen)
            : __shade_face_color(color, normal, faces->light_matrix);
    }

    if (((pipeline->faces->modes & FACES_CUED) != 0) &&
        _face_cue_takes(draw_mode, color, textured)) {
        draw_mode |= PMOD_GOURAUD;
        shading_slot = __shade_face_slot(depth);
    }

    /* A textured face's quads each take the whole character, as the VDP1
     * maps it onto any quad, or the whole of their piece's (#147): they cover
     * what is left of the face or of the piece, and near the eye the
     * character is as far from the perspective-correct picture on the whole
     * face (docs/decisions.md, #112's measurement,
     * sdk/tests/mic3d/near_texture.py) */
    const texture_t *texture;
    texture = NULL;

    if (textured) {
        texture = (pipeline->piece_texture != NULL)
            ? pipeline->piece_texture
            : &tlist_get()[attribute->texture_slot];
    }

    _byte_dots_check(control, draw_mode, color);

    /* The words a command doesn't have stay as they were */
    cmdt->cmd_ctrl = control;
    cmdt->cmd_pmod = draw_mode;
    cmdt->cmd_colr = color;

    if (texture != NULL) {
        cmdt->cmd_srca = texture->vram_index;
        cmdt->cmd_size = texture->size;
    }

    cmdt->cmd_grda = shading_slot;
}

/* The corners of what a program's command draws (#335): its own four vertices
 * when it has them, a distorted sprite's, a polygon's and a polyline's, and
 * otherwise four put in box from the words the command reads, the rest being
 * ignored (VDP1 User's Manual ST-013-R3, Table 6.6, page 105, and §8.4, pages
 * 152 to 155). A normal sprite goes from A, its upper left (§7.4, page 119),
 * as far as its character, CMDSIZE's; a scaled sprite from A to C (§7.5, page
 * 121), or, with a zoom point, where that point's column and row put its
 * sides, A the point and B the display width (Figure 6.2, page 75); a line has
 * A and B. Every side is the last dot drawn, not the one after it */
static const int16_vec2_t *
_cmdt_corners_get(const vdp1_cmdt_t *cmdt, int16_vec2_t *box)
{
    const int16_vec2_t * const vertices = cmdt->cmd_vertices;

    int16_vec2_t first;
    int16_vec2_t last;

    first = vertices[0];

    switch (vdp1_cmdt_command_get(cmdt)) {
    case VDP1_CMDT_NORMAL_SPRITE:
        last.x = first.x - 1 + (SIZE_WIDTH_UNIT *
            ((cmdt->cmd_size >> SIZE_WIDTH_SHIFT) & SIZE_WIDTH_MASK));
        last.y = first.y - 1 + (cmdt->cmd_size & SIZE_HEIGHT_MASK);
        break;
    case VDP1_CMDT_SCALED_SPRITE: {
        const uint32_t column =
            (cmdt->cmd_ctrl >> CTRL_ZOOM_COLUMN_SHIFT) & CTRL_ZOOM_MASK;
        const uint32_t row =
            (cmdt->cmd_ctrl >> CTRL_ZOOM_ROW_SHIFT) & CTRL_ZOOM_MASK;

        if ((column | row) == 0) {
            last = vertices[2];
        } else {
            const int16_vec2_t size = vertices[1];

            first.x = _zoom_side_calculate(column, first.x, size.x);
            first.y = _zoom_side_calculate(row, first.y, size.y);
            last.x = first.x + size.x;
            last.y = first.y + size.y;
        }
        break;
    }
    case VDP1_CMDT_LINE:
        box[0] = first;
        box[1] = vertices[1];
        box[2] = vertices[1];
        box[3] = first;
        return box;
    default:
        return vertices;
    }

    box[0] = first;
    box[1].x = last.x;
    box[1].y = first.y;
    box[2] = last;
    box[3].x = first.x;
    box[3].y = last.y;

    return box;
}

/* Where a scaled sprite size + 1 dots wide (or high) starts, given which of
 * its near end, its centre and its far end is at the zoom point: the point
 * itself, half the size before it, or the whole of it (VDP1 User's Manual
 * ST-013-R3, Figure 6.2, page 75). The centred one's half drops its fraction,
 * so its end, (size + 1) / 2 after the point, is size after its start too, as
 * the emulator reads the figure (docs/decisions.md, #273) */
static int16_t
_zoom_side_calculate(uint32_t zoom, int16_t at, int16_t size)
{
    switch (zoom) {
    case ZOOM_NEAR_END:
        return at;
    case ZOOM_CENTER:
        return (at - (size / 2));
    default:
        return (at - size);
    }
}

/* The sides of the screen the four corners of a quad are past: corner 0's
 * clip_flags_t, which is all its turn reads (_face_turn), and the AND and the
 * OR of the four */
static uint32_t
_clip_flags_calculate(const int16_vec2_t *screen_points, uint32_t *and_flags,
    uint32_t *or_flags)
{
    const render_t * const render = __state.render;

    const int32_t clip_x = render->clip_x;
    const int32_t clip_y = render->clip_y;

    const uint32_t first = _outcode_sides(screen_points[0].x,
        screen_points[0].y, clip_x, clip_y);

    uint32_t all_past = first;
    uint32_t any_past = first;

    for (uint32_t k = 1; k < POLYGON_CORNERS; k++) {
        const uint32_t sides = _outcode_sides(screen_points[k].x,
            screen_points[k].y, clip_x, clip_y);

        all_past &= sides;
        any_past |= sides;
    }

    *and_flags = all_past;
    *or_flags = any_past;

    return first;
}

/* The turn of a quad with a corner past a side of the screen, from its corner
 * A's clip_flags_t: ORIENT_TURN_LR and ORIENT_TURN_TB xor'ed. Vertex k of it
 * goes out as corner k ^ turn, so that vertex A is always on the screen. Doing
 * this is for performance purposes.
 *
 * Past the left or the right, A and B are swapped, and D and C:
 *
 *   B-|-A
 *   | | |
 *   C-|-D
 *     |
 *     | Outside
 *
 * Past the top or the bottom, A and D are, and B and C:
 *
 *     B---A Outside
 *   --|---|--
 *     C---D */
static inline uint32_t __always_inline
_face_turn(uint32_t clip_flags)
{
    uint32_t turn = ORIENT_TURN_NONE;

    if ((clip_flags & CLIP_FLAGS_LR) != CLIP_FLAGS_NONE) {
        turn = ORIENT_TURN_LR;
    }

    if ((clip_flags & CLIP_FLAGS_TB) != CLIP_FLAGS_NONE) {
        turn ^= ORIENT_TURN_TB;
    }

    return turn;
}

/* The flip bits (Dir) that _face_turn's turn turns, so a sprite's character
 * stays where it is */
static inline uint32_t __always_inline
_face_turn_flips(uint32_t clip_flags)
{
    uint32_t flips = 0;

    if ((clip_flags & CLIP_FLAGS_LR) != CLIP_FLAGS_NONE) {
        flips = VDP1_CMDT_CHAR_FLIP_H;
    }

    if ((clip_flags & CLIP_FLAGS_TB) != CLIP_FLAGS_NONE) {
        flips |= VDP1_CMDT_CHAR_FLIP_V;
    }

    return flips;
}

/* Whether a face goes out with a table of its own Gouraud colours: one the mesh
 * shades (CMDPMOD's Gouraud bit), unless the depth cue gives it its level's
 * table instead (#574), which nothing turns or cuts. A cue from a table of
 * colours leaves a textured face as the mesh has it (#1141), its Gouraud with
 * it, and takes the bit off an untextured one. textured and attribute are the
 * face's own */
static inline bool __always_inline
_face_gouraud(const faces_t *faces, bool textured,
    const attribute_t *attribute)
{
    return (((attribute->draw_mode.raw & PMOD_GOURAUD) != 0) &&
        (!RENDER_FLAG_TEST(DEPTH_CUE) ||
            (((faces->modes & FACES_CUE_COLORS) != 0) ? textured
                : !_face_cue_takes(attribute->draw_mode.raw,
                    attribute->palette_data.raw, textured))));
}

/* Whether the Gouraud depth cue goes on a command of draw_mode (CMDPMOD), color
 * (CMDCOLR) and textured, or leaves it with the mode its mesh gives it (#1237).
 * The VDP1 calculates colour on RGB codes alone, but for replace and shadow,
 * and shadow with Gouraud shading, colour calculation 5, is prohibited; with
 * MSB ON the calculation is replace (VDP1 User's Manual ST-013-R3, §6.3 pp. 90
 * to 97). So not: a shadow; an MSB ON command; a sprite of a colour bank; a
 * polygon whose colour isn't an RGB code (bit 15, __shade_color_lit).
 * //? A lookup table's entries can be bank codes: they are in VDP1 VRAM, which
 * a face doesn't read, so it takes the cue as an RGB table's does */
static inline bool __always_inline
_face_cue_takes(uint32_t draw_mode, uint32_t color, bool textured)
{
    if (((draw_mode & PMOD_MSB_ON) != 0) ||
        ((draw_mode & (PMOD_HALF_ORIGINAL | PMOD_HALF_BACKGROUND)) ==
            PMOD_HALF_BACKGROUND)) {
        return false;
    }

    if (!textured) {
        return __shade_color_lit(color);
    }

    const uint32_t color_mode = draw_mode & PMOD_COLOR_MODE_MASK;

    return ((color_mode == PMOD_COLOR_MODE_RGB) ||
        (color_mode == PMOD_COLOR_MODE_LOOKUP));
}

/* render_cmdt_insert turns a program's command as _face_turn turns a face, and the VDP1 gives a Gouraud table's entry N to the vertex it
 * is handed as N, a sprite's, a polygon's and a polyline's, and entries 0 and
 * 1 to a line's two ends (VDP1 User's Manual ST-013-R3, §8.2, page 141, Table
 * 8.2): a turned Gouraud command gets a table of libmic3d's own,
 * light_gst_set's, with the entries of the table its CMDGRDA points at in the
 * order its corners went out, as a turned face does (#143); without it each
 * colour lands on another corner (#312). Lit or not: libmic3d lights none of
 * the program's commands. The program's table is read, never turned where it
 * is: the program may insert the command again, turned another way or not at
 * all. What it costs a turned command: a table of light_gst_set's pool, put
 * with the pool's at render_end, so a program that inserts Gouraud commands
 * sets a pool for them as for lit faces; and its four words read from VDP1
 * VRAM (_gouraud_table_at). A command not turned costs nothing more */
static void
_cmdt_gouraud_turn(vdp1_cmdt_t *cmdt, uint32_t turn)
{
    if (turn == ORIENT_TURN_NONE) {
        return;
    }

    if ((cmdt->cmd_pmod & PMOD_GOURAUD) == 0) {
        return;
    }

    cmdt->cmd_grda = _gouraud_table_turn(
        _gouraud_table_at(VDP1_VRAM(cmdt->cmd_grda * CMDT_ADDRESS_UNIT)), turn);
}

/* A table of light_gst_set's pool holding table's entries in the order the
 * corners of a quad turned by turn went out (vertex k is corner k ^ turn), and
 * the CMDGRDA that points at it */
static uint16_t
_gouraud_table_turn(const volatile uint16_t *table, uint32_t turn)
{
    /* __light_gst_alloc stops on the pool's assert past its count (#144) */
    const gst_slot_t gst_slot = __light_gst_alloc();
    vdp1_gouraud_table_t * const gst = __light_gst_get(gst_slot);

    for (uint32_t k = 0; k < POLYGON_CORNERS; k++) {
        gst->colors[k].raw = table[k ^ turn];
    }

    return __light_shading_slot_calculate(gst_slot);
}

/* The program's Gouraud table at shading_slot (gst_set's) */
static const volatile uint16_t *
_gouraud_table_read(gst_slot_t shading_slot)
{
    const gst_t * const gst = __state.gst;

    return _gouraud_table_at(gst->vram_base +
        (shading_slot * sizeof(vdp1_gouraud_table_t)));
}

/* A Gouraud table of the program's, read where the VDP1 reads it, in VRAM,
 * which the CPU reads a word at a time (VDP1 User's Manual ST-013-R3, §2.1
 * Address Map, page 19), after gst_put's transfer, if one is running:
 * libmic3d keeps no copy of it */
/*? A read while the VDP1 draws waits for its turn at VRAM (same page). A
 *? whole cut costs about 140 to 180 us more than the face drawn whole on the
 *? native (docs/decisions.md, #112); the read's own part of it, and what it
 *? costs a turned face or command, are #114's to measure */
static const volatile uint16_t *
_gouraud_table_at(vdp1_vram_t address)
{
    gst_put_wait();

    return (const volatile uint16_t *)address;
}

static uint32_t
_cmdts_count_get(void)
{
    render_t * const render = __state.render;

    return (render->cmdts - render->cmdts_pool);
}

/* The commands the program's command table region holds (#372): command i
 * goes to table ORDER_INDEX + i, counted from the start of VDP1 VRAM, and the
 * table after the region's last is the textures'. The region is the program's
 * (vdp1_vram_partitions_set) or Janus's default */
static uint32_t
_region_cmdts_get(const vdp1_vram_partitions_t *partitions)
{
    const uint32_t tables_end = ((vdp1_vram_t)partitions->cmdt_base +
        partitions->cmdt_size - VDP1_VRAM(0)) / sizeof(vdp1_cmdt_t);

    return ((tables_end > ORDER_INDEX) ? (tables_end - ORDER_INDEX) : 0);
}

/* The most commands a frame can have (#372): what the region holds, or what
 * the work area does when that is fewer, its command tables but one, since
 * entry 0 of the sort's pool is the end of a list */
static uint32_t
_cmdts_limit_get(void)
{
    vdp1_vram_partitions_t partitions;

    vdp1_vram_partitions_get(&partitions);

    const uint32_t count = __state.render->two_lists
        ? (_region_cmdts_get(&partitions) / RENDER_LISTS)
        : _region_cmdts_get(&partitions);

    return ((count < CONFIG_MIC3D_CMDT_COUNT)
        ? count
        : (CONFIG_MIC3D_CMDT_COUNT - 1));
}

#ifdef DEBUG
/* A frame of count commands, more than fit (#372): libmic3d stops on an assert
 * that names what is too small, as the pool of Gouraud tables does (#144) */
static void
_cmdts_limit_overrun(uint32_t count __unused)
{
    vdp1_vram_partitions_t partitions;

    vdp1_vram_partitions_get(&partitions);

    const bool two_lists = __state.render->two_lists;
    const uint32_t region_count = two_lists
        ? (_region_cmdts_get(&partitions) / RENDER_LISTS)
        : _region_cmdts_get(&partitions);

    char message[CMDTS_LIMIT_MESSAGE_SIZE];

    if ((region_count < CONFIG_MIC3D_CMDT_COUNT) && two_lists) {
        __janus_assert_words((void)snprintf(message, sizeof(message),
            "vdp1_vram_partitions_set's %lu tables hold 2 lists of %lu, "
            "%lu asked",
            (unsigned long)(partitions.cmdt_size / sizeof(vdp1_cmdt_t)),
            (unsigned long)region_count, (unsigned long)count));
    } else if (region_count < CONFIG_MIC3D_CMDT_COUNT) {
        __janus_assert_words((void)snprintf(message, sizeof(message),
            "vdp1_vram_partitions_set's %lu command tables hold %lu commands, "
            "%lu asked",
            (unsigned long)(partitions.cmdt_size / sizeof(vdp1_cmdt_t)),
            (unsigned long)region_count, (unsigned long)count));
    } else {
        __janus_assert_words((void)snprintf(message, sizeof(message),
            "CONFIG_MIC3D_CMDT_COUNT %lu holds %lu commands, %lu asked",
            (unsigned long)CONFIG_MIC3D_CMDT_COUNT,
            (unsigned long)(CONFIG_MIC3D_CMDT_COUNT - 1),
            (unsigned long)count));
    }

    /* What assert calls, picolibc's name for it (#48) */
    __janus_assert_fail(__function_name, message);
}
#endif /* DEBUG */

/* The frame's first command (_cmdts_reset leaves the end at the pool's
 * start), or one past the last that fits: the limit is worked out, and the
 * frame buffer checked against the display mode (#111), since the program may
 * have set its regions or its environment since the last frame. Out of
 * _cmdts_alloc's way, which every command goes through */
static void
_cmdts_end_update(void)
{
    render_t * const render = __state.render;

    /* The frame's first command, or one past the last that fits */
    __render_list_pool_wait();

    render->cmdts_end = &render->cmdts_pool[_cmdts_limit_get()];

#ifdef DEBUG
    __display_env_check(&render->display);

    if (render->cmdts >= render->cmdts_end) {
        _cmdts_limit_overrun(_cmdts_count_get() + 1);
    }
#endif /* DEBUG */
}

/* The next command, once it is known to fit, before anything of it is written:
 * its entry in the sort comes after, and one too many would be past that pool
 * (#372) */
static inline vdp1_cmdt_t * __always_inline
_cmdts_alloc(void)
{
    render_t * const render = __state.render;

    if (render->cmdts == render->cmdts_end) {
        _cmdts_end_update();
    }

    vdp1_cmdt_t * const cmdt = render->cmdts;

    render->cmdts = cmdt + 1;

    return cmdt;
}

static void
_cmdts_reset(void)
{
    render_t * const render = __state.render;

    render->cmdts = render->cmdts_pool;
    render->cmdts_end = render->cmdts_pool;
}

/* A command in an 8-bit frame buffer that it can't draw stops here (#111),
 * a face's and one the program inserts. An assert's, as the pool's (#144) */
static inline void __always_inline
_byte_dots_check(uint32_t control __unused, uint32_t draw_mode __unused,
    uint32_t color __unused)
{
#ifdef DEBUG
    const render_t * const render = __state.render;

    if (render->display.byte_dots) {
        __display_byte_dots_check((control << 16) | draw_mode, color);
    }
#endif /* DEBUG */
}

static void
_cmdts_insert(vdp1_cmdt_t *cmdt)
{
    /* Required */
    vdp1_cmdt_link_type_set(cmdt, VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN);
}

/* A face's CMDCTRL, over its CMDPMOD, as the sort needs it, whatever its
 * attribute's link_type says (#1174): the sort writes the order in CMDLINK,
 * which the VDP1 reads only with an assign. In any other mode the faces went
 * out in the pool's order, and the list never came back to the sort's. A skip
 * stays one, so a face with LINK_TYPE_SKIP_ASSIGN is still not drawn */
static inline uint32_t __always_inline
_face_control_link(uint32_t control)
{
    return (control & ~((uint32_t)CTRL_END_NEXT_BITS << 16)) |
        ((uint32_t)VDP1_CMDT_LINK_TYPE_JUMP_ASSIGN << 16);
}

static void
_cpu_divu_ovfi_handler(void)
{
    assert(false);
}

/* The largest power of two up to bound, CLIP_LIMIT_MAX at most, or 0 */
static uint32_t
_clip_limit_calculate(uint32_t bound)
{
    uint32_t limit = CLIP_LIMIT_MAX;

    while (limit > bound) {
        limit >>= 1;
    }

    return limit;
}

/* _clip_corners_cut for a face with a corner past the limit the 32-bit cut
 * holds (#964): the same planes in the same order, each distance, edge's span
 * and point made worked out in 64 bits. Where 32 bits hold them it gives the
 * same corners bit for bit: the reach is fix16_mul's, and the shift of a span
 * is none */
static uint32_t __noinline
_clip_corners_cut_far(const pipeline_t *pipeline,
    const clip_corner_t **corners, clip_corner_t *made)
{
    const render_t * const render = __state.render;

    const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);
    const bool colored = pipeline->corners_colored;
    const bool textured = pipeline->polygon.flags.use_texture;
    const fix16_t near = render->near;
    const fix16_t guard = perspective ? render->guard_slope : render->guard_reach;

    const clip_corner_t * const made_end = &made[CLIP_MADE_MAX];

    const clip_corner_t *buffer[CLIP_CORNERS_MAX];
    int64_t distances[CLIP_CORNERS_MAX];

    const clip_corner_t **in = corners;
    const clip_corner_t **out = buffer;

    uint32_t count = POLYGON_CORNERS;

    /* Plane 0 the near one, then CLIP_GUARD_X_MAX, X_MIN, Y_MAX and Y_MIN */
    const uint32_t planes = (guard != CLIP_GUARD_NONE) ? CLIP_PLANES : 1;

    for (uint32_t plane = 0; plane < planes; plane++) {
        for (uint32_t i = 0; i < count; i++) {
            const fix16_vec3_t * const point = &in[i]->point;

            if (plane == 0) {
                distances[i] = -(int64_t)point->z - near;
                continue;
            }

            const int64_t reach = perspective
                ? (((int64_t)guard * -(int64_t)point->z) >> 16)
                : guard;
            const int64_t coord = (plane <= 2) ? point->x : point->y;

            /* Odd planes are the max ones */
            distances[i] =
                ((plane & 1) != 0) ? (reach - coord) : (reach + coord);
        }

        count = _clip_plane_cut_far(in, count, distances, out, &made, made_end,
            colored, textured);

        if (count == 0) {
            return 0;
        }

        const clip_corner_t ** const swap = in;

        in = out;
        out = swap;
    }

    if (in != corners) {
        for (uint32_t i = 0; i < count; i++) {
            corners[i] = in[i];
        }
    }

    return count;
}

/* _clip_plane_cut with 64-bit distances (#964) */
static uint32_t
_clip_plane_cut_far(const clip_corner_t * const *in, uint32_t count,
    const int64_t *distances, const clip_corner_t **out, clip_corner_t **made,
    const clip_corner_t *made_end, bool colored, bool textured)
{
    clip_corner_t *corner = *made;
    uint32_t out_count = 0;

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t next = ((i + 1) == count) ? 0 : (i + 1);

        const int64_t dc = distances[i];
        const int64_t dn = distances[next];

        if (dc >= 0) {
            out[out_count] = in[i];
            out_count++;
        }

        /* An edge from one side to the other */
        if ((dc < 0) != (dn < 0)) {
            if (corner == made_end) {
                return 0;
            }

            const clip_corner_t * const a = in[i];
            const clip_corner_t * const b = in[next];

            /* The corner is at dc / (dc - dn) of the edge. Both shifted alike
             * until the divider takes them: the quotient keeps 30 bits of
             * the ratio, and none is lost where they fit 32 bits */
            int64_t at = dc;
            int64_t span = dc - dn;

            while ((span > INT32_MAX) || (span < -INT32_MAX)) {
                at >>= 1;
                span >>= 1;
            }

            cpu_divu_fix16_set((fix16_t)at, (fix16_t)span);

            out[out_count] = corner;
            out_count++;

            const fix16_t t = cpu_divu_quotient_get();

            corner->sides = a->sides & b->sides;
            corner->point.x = _clip_lerp_wide(a->point.x, b->point.x, t);
            corner->point.y = _clip_lerp_wide(a->point.y, b->point.y, t);
            corner->point.z = _clip_lerp_wide(a->point.z, b->point.z, t);

            if (colored) {
                _clip_corner_colors_lerp(a, b, t, corner);
            }

            corner++;
        }
    }

    *made = corner;

    /* As _clip_plane_cut's (#1134, #1193) */
    if (textured && (count == POLYGON_CORNERS) &&
        ((distances[0] & distances[1]) < 0)) {
        out_count = _clip_corners_place(out, out_count, distances[2] >= 0,
            distances[3] >= 0);
    }

    return out_count;
}

/* a + fix16_mul(t, b - a), t in 0..1, for b - a past 32 bits too */
static inline fix16_t __always_inline
_clip_lerp_wide(fix16_t a, fix16_t b, fix16_t t)
{
    return (fix16_t)(a + (((int64_t)t * ((int64_t)b - a)) >> 16));
}

/* For frames.c. At the end of the file and with _mesh_xform as it was, so a
 * program that draws no model's frames is the same bytes as before it (#1047) */
void
__render_mesh_draw(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
    _mesh_xform(mesh, world_matrix);
}

/* A mesh's points to the screen, and the faces of a list to the command tables
 * as the list has them (#1048): they are the converter's, which knows the side
 * the mesh is seen from. Split, the slave takes its share of the points and
 * none of the faces: a face here is a quarter of the work of _face_run's */
void
__render_fixed_draw(const mesh_t *mesh, const mesh_fixed_list_t *list,
    const fix16_mat43_t *world_matrix)
{
    render_t * const render = __state.render;
    faces_t * const faces = &_master_faces;

    /* A face goes to the sort without this test of its own (sort.h) */
    assert(__state.sort->sort_lists_pool != NULL);

    mesh_t points_mesh = *mesh;

    points_mesh.polygons_count = 0;

    render->mesh = &points_mesh;
    render->world_matrix = world_matrix;

    _view_matrix_calculate(world_matrix, render->view_matrix);

    /* The whole mesh in one sort list, its middle's */
    const fix16_t *row = &render->view_matrix->rotation.row[2].x;
    const fix16_t *center = &mesh->bound.center.x;
    const int32_t depth =
        _depth_normalize(__row_point_transform(&row, &center, 2, 0, true));

    if ((depth < 0) || (depth > _sort_last_list())) {
        return;
    }

    faces->modes = 0;
    faces->polygons = mesh->polygons;
    faces->attributes = mesh->attributes;
    faces->textures = tlist_get();
    faces->gst_slot_base = __state.gst->slot_base;

    (void)_points_xform(faces);

    const depth_value_t * const depth_values = render->depth_values_pool;
    const screen_point_t * const screen_points = render->screen_points_pool;

    /* From the front to the back: of a sort list, the last command put in it is
     * the first drawn (sort.h) */
    const mesh_fixed_face_t *face = &list->faces[list->count];

    while (face != list->faces) {
        face--;

        const polygon_t * const polygon = &mesh->polygons[face->polygon];
        const attribute_t * const attribute = &mesh->attributes[face->polygon];

        const uint32_t index_a = polygon->indices.p0;
        const uint32_t index_b = polygon->indices.p1;
        const uint32_t index_c = polygon->indices.p2;
        const uint32_t index_d = polygon->indices.p3;

        const uint32_t depth_a = depth_values[index_a].raw;
        const uint32_t depth_b = depth_values[index_b].raw;
        const uint32_t depth_c = depth_values[index_c].raw;
        const uint32_t depth_d = depth_values[index_d].raw;

        uint32_t control_mode =
            _face_control_link(_words_read(&attribute->control));

        const uint32_t any_past =
            (uint16_t)(depth_a | depth_b | depth_c | depth_d);

        if (__builtin_expect((any_past & OUTCODE_SIDES) == 0, 1)) {
            control_mode |= PMOD_PRE_CLIPPING_DISABLE;
        } else if ((depth_a & depth_b & depth_c & depth_d & OUTCODE_SIDES) !=
            0) {
            continue;
        }

        /* A corner behind the eye has no screen point, and one past the
         * VDP1's coordinates another (_face_run cuts the face) */
        if (__builtin_expect((any_past & OUTCODE_CUT) != 0, 0)) {
            continue;
        }

        vdp1_cmdt_t * const cmdt = _cmdts_alloc();

        __sort_face_insert(depth);

        cmdt->cmd_vertices[0] = screen_points[index_a].point;
        cmdt->cmd_vertices[1] = screen_points[index_b].point;
        cmdt->cmd_vertices[2] = screen_points[index_c].point;
        cmdt->cmd_vertices[3] = screen_points[index_d].point;

        cmdt->cmd_ctrl = control_mode >> 16;

        uint32_t color = face->color;

        if (polygon->flags.use_texture) {
            const texture_t * const texture =
                &faces->textures[attribute->texture_slot];

            /* tlist_mesh_place's too, for a character with a table or a bank */
            color = attribute->palette_data.raw;
            cmdt->cmd_srca = texture->vram_index;
            cmdt->cmd_size = texture->size;
        }

        _words_write(&cmdt->cmd_pmod, (control_mode << 16) | color);

        cmdt->cmd_grda = faces->gst_slot_base + attribute->shading_slot;

        /* One with Gouraud shading goes whole: its table is the program's, of
         * the whole face's corners */
        if (__builtin_expect((any_past & OUTCODE_INNER) != 0, 0) &&
            ((control_mode & PMOD_GOURAUD) == 0)) {
            _inner_note(&_inner_master_notes, false, (uintptr_t)cmdt);
        }
    }

    if (_inner_master_notes.count != 0) {
        _inner_notes_cut(&_inner_master_notes, false);
    }
}

/* The settings a mesh of the batch takes (#1125): pieces need the pieces'
 * state for the mesh, which is the master's alone */
bool
__render_batch_modes_ok(void)
{
    const render_t * const render = __state.render;

    return ((render->subdivide_distance == RENDER_SUBDIVIDE_NEVER) &&
        (__state.tlist->pieces_count == 0));
}

/* One of the batch's meshes, seen, on the master alone: the slave is busy with
 * others, so nothing of it is split */
void
__render_batch_mesh_draw(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
    render_t * const render = __state.render;

    const render_cpus_t cpus = render->cpus;

    render->cpus = RENDER_CPUS_MASTER;
    _mesh_xform(mesh, world_matrix);
    render->cpus = cpus;
}

/* What every mesh of the batch has the same, once a job on the slave: the
 * points' settings, what faces go through and where the job's own matrices and
 * pools (screen_points, depth_values and colors, set by the caller) are */
void
__render_batch_slave_begin(slave_job_t *job)
{
    points_job_t * const points = &job->points;
    faces_t * const faces = &job->faces;

    screen_point_t * const screen_points = points->screen_points;
    depth_value_t * const depth_values = points->depth_values;
    rgb1555_t * const colors = points->colors;

    _points_job_settings_fill(points);

    points->screen_points = screen_points;
    points->depth_values = depth_values;
    points->colors = colors;
    points->view_matrix = &points->view_matrix_copy;
    points->world_light_matrix = &points->world_light_matrix_copy;

    /* Without the subdivision's rules (__render_batch_modes_ok) no mesh's own
     * settings are in them */
    const uint32_t modes = _faces_modes_get();

    assert(((modes & FACES_CUED) == 0) ||
        (__state.render->depth_cue_count != 0));

    points->first = 0;
    points->lit = ((modes & FACES_LIT) != 0);
    points->lights_enabled_mask = __state.light->enabled_mask;

    faces->modes = modes;
    faces->view_matrix = &points->view_matrix_copy;
    faces->light_matrix = &points->world_light_matrix_copy;
    faces->depth_values = depth_values;
    faces->screen_points = screen_points;
    faces->colors = colors;
    faces->textures = tlist_get();
    faces->gst_slot_base = __state.gst->slot_base;
    faces->flat_row =
        &points->world_light_matrix_copy.row[__state.light->flat_id];

    if ((modes & FACES_CUE_COLORS) != 0) {
        __shade_faces_cue_fill(faces);
    }
}

/* What _mesh_xform and _points_xform set up for a mesh, on the slave and into
 * the job's own matrices, so nothing of libmic3d's state that the master writes
 * for its meshes is written or read */
void
__render_batch_slave_setup(const mesh_t *mesh, const fix16_mat43_t *world_matrix,
    slave_job_t *job)
{
    points_job_t * const points = &job->points;
    faces_t * const faces = &job->faces;

    _view_matrix_calculate(world_matrix, &points->view_matrix_copy);

    if ((faces->modes & (FACES_LIT | FACES_FLAT)) != 0) {
        __light_transform_into(world_matrix, &points->world_light_matrix_copy);
    }

    assert(!RENDER_FLAG_TEST(FLAT_LIGHTING) || (mesh->polygon_normals != NULL));

    points->points = mesh->points;
    points->count = mesh->points_count;
    points->normals = mesh->normals;

    faces->mesh = mesh;
    faces->polygons = mesh->polygons;
    faces->attributes = mesh->attributes;
    faces->normals_offset =
        (uintptr_t)mesh->polygon_normals - (uintptr_t)mesh->polygons;
}
