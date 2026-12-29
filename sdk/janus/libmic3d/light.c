/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdio.h>

#include <gamemath/fix16.h>

#include "internal.h"

#define MATRIX_INDEX_LIGHT       0
#define MATRIX_INDEX_WORLD_LIGHT 1
#define MATRIX_INDEX_COLOR       2

/* A vertex's colour is a Gouraud table's entry: 5 bits a channel, red in
 * bits 4-0, green 9-5, blue 14-10, each 00H..1FH added to the part's colour
 * less 10H, so 0 darkens by 10H and 31 brightens by 0FH (VDP1 User's Manual
 * ST-013-R3, Gouraud Shading Processing, page 64, Table 5.3) */
/*? Bit 15 is set as libmic3d always set it: Table 5.2, the entry's layout,
 *? is a picture our copy of the manual does not hold as text */
#define COLOR_GREEN_SHIFT   5
#define COLOR_BLUE_SHIFT    10

/* From a light's colour in one row of the colour matrix to its colour in the
 * next, in fix16 */
#define COLOR_ROW           (sizeof(fix16_vec3_t) / sizeof(fix16_t))

/* The pool's assert's message (#144): "light_gst_set's pool: N Gouraud
 * tables asked, M held", 50 characters and two counts of up to 10 digits
 * (a uint32_t), and the terminator */
#define GST_POOL_MESSAGE_SIZE 72

static void _light_row_update(light_id_t id);
static fix16_t *_vec3_component(fix16_vec3_t *v, light_id_t id);
static inline fix16_t _channel_saturate(fix16_t intensity);
static inline fix16_t _light_reach(const fix16_mat33_t *world_light_matrix,
    uint32_t enabled_mask, light_id_t id, const fix16_vec3_t *vertex_normal);
static inline void __always_inline _vertex_channels(
    const fix16_mat33_t *world_light_matrix, const fix16_mat33_t *color_matrix,
    uint32_t enabled_mask, const fix16_vec3_t *vertex_normal,
    fix16_t *channels);

void
__light_init(void)
{
    workarea_mic3d_t * const workarea = __state.workarea;
    light_t * const light = __state.light;

    light->colors_pool = (void *)workarea->colors;

    fix16_mat33_t * const light_matrices = (void *)workarea->light_matrices;

    light->light_matrix = &light_matrices[MATRIX_INDEX_LIGHT];
    light->world_light_matrix = &light_matrices[MATRIX_INDEX_WORLD_LIGHT];
    light->color_matrix = &light_matrices[MATRIX_INDEX_COLOR];

    light_gst_set(NULL, 0, VDP1_VRAM(0x00000000));

    fix16_mat33_zero(light->light_matrix);
    fix16_mat33_zero(light->world_light_matrix);
    fix16_mat33_zero(light->color_matrix);

    /* Every light starts off, black, with no direction: a program that
     * turns lighting on lights nothing until it sets a light and turns it
     * on */
    for (light_id_t id = 0; id < LIGHT_COUNT; id++) {
        fix16_vec3_zero(&light->dirs[id]);
    }

    light->enabled_mask = 0;
    light->light_count = 0;

    light->flat_rule = LIGHT_FLAT_RULE_SUM;
    light->flat_id = 0;
}

/* mic3d.h's flat lighting rule (#580) */
void
light_flat_rule_set(light_flat_rule_t rule, light_id_t id)
{
    POSTED_CHECK();

    assert((rule == LIGHT_FLAT_RULE_SUM) || (rule == LIGHT_FLAT_RULE_ONE_LEVEL));
    assert(id < LIGHT_COUNT);

    light_t * const light = __state.light;

    light->flat_rule = rule;
    light->flat_id = id;
}

/* The direction light id travels, in world space, as a unit vector: a
 * vertex whose normal (turned by its world matrix) points against it is lit
 * fully, one at a right angle or turned away is not lit by it. The vector
 * is not normalized here */
void
light_dir_set(light_id_t id, const fix16_vec3_t *dir)
{
    POSTED_CHECK();

    assert(id < LIGHT_COUNT);
    assert(dir != NULL);

    light_t * const light = __state.light;

    light->dirs[id] = *dir;

    _light_row_update(id);
}

/* Light id's colour: column id of the color matrix, each channel 0..31 */
void
light_color_set(light_id_t id, rgb1555_t color)
{
    POSTED_CHECK();

    assert(id < LIGHT_COUNT);

    light_t * const light = __state.light;
    fix16_mat33_t * const color_matrix = light->color_matrix;

    *_vec3_component(&color_matrix->row[0], id) = fix16_int32_from(color.r);
    *_vec3_component(&color_matrix->row[1], id) = fix16_int32_from(color.g);
    *_vec3_component(&color_matrix->row[2], id) = fix16_int32_from(color.b);
}

/* Turns light id on or off; an off light keeps its direction and colour */
void
light_toggle(light_id_t id, bool enabled)
{
    POSTED_CHECK();

    assert(id < LIGHT_COUNT);

    light_t * const light = __state.light;

    if (enabled) {
        light->enabled_mask |= (1U << id);
    } else {
        light->enabled_mask &= ~(1U << id);
    }

    light->light_count = 0;

    for (light_id_t i = 0; i < LIGHT_COUNT; i++) {
        if ((light->enabled_mask & (1U << i)) != 0) {
            light->light_count++;
        }
    }

    _light_row_update(id);
}

static void
_light_row_update(light_id_t id)
{
    light_t * const light = __state.light;
    fix16_vec3_t * const row = &light->light_matrix->row[id];

    if ((light->enabled_mask & (1U << id)) != 0) {
        *row = light->dirs[id];
    } else {
        fix16_vec3_zero(row);
    }
}

static fix16_t *
_vec3_component(fix16_vec3_t *v, light_id_t id)
{
    switch (id) {
    case 0:
        return &v->x;
    case 1:
        return &v->y;
    default:
        return &v->z;
    }
}

/* A channel in fix16 kept in 0..31 instead of wrapping around the 5 bits:
 * its whole part is the entry's channel */
static inline fix16_t __always_inline
_channel_saturate(fix16_t intensity)
{
    /* One test for both ends: a negative one is past the top as an unsigned
     * number */
    if ((uint32_t)intensity > (uint32_t)fix16_int32_from(COLOR_CHANNEL_MAX)) {
        return ((intensity < 0) ? 0 : fix16_int32_from(COLOR_CHANNEL_MAX));
    }

    return intensity;
}

/* Whether libmic3d lights the faces, each with a Gouraud table of its own:
 * lighting on and a light on, and neither flat lighting nor the depth cue,
 * which take the face's colour and its one table instead (#574) */
bool
__light_enabled(void)
{
    const light_t * const light = __state.light;

    const render_flags_t face_flags =
        RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE;

    return (RENDER_FLAG_TEST(LIGHTING) &&
        ((__state.render->render_flags & face_flags) == 0) &&
        (light->light_count != 0));
}

/* Whether libmic3d lights each face in one colour from its normal (#574):
 * flat lighting on and a light on, the rule's own with
 * LIGHT_FLAT_RULE_ONE_LEVEL (#580) */
bool
__light_flat_enabled(void)
{
    const light_t * const light = __state.light;

    if (!RENDER_FLAG_TEST(FLAT_LIGHTING)) {
        return false;
    }

    if (light->flat_rule == LIGHT_FLAT_RULE_ONE_LEVEL) {
        return ((light->enabled_mask & (1U << light->flat_id)) != 0);
    }

    return (light->light_count != 0);
}

void
__light_transform(void)
{
    light_t * const light = __state.light;

    /* The vertices' lighting and the faces' (#574) both read the lights in
     * the mesh's axes: render_mesh_xform asks for it when either is on */
    render_t * const render = __state.render;

    __light_transform_into(render->world_matrix, light->world_light_matrix);
}

void
__light_transform_into(const fix16_mat43_t *world_matrix,
    fix16_mat33_t *world_light_matrix)
{
    light_t * const light = __state.light;
    const fix16_mat33_t * const world_rotation = &world_matrix->rotation;

    /* A vertex's normal n turns as its points do, to R n (R the rotation of
     * the world matrix, its rows dotted with the vector). Light l reaches it
     * by -dir_l . (R n) = -(dir_l R) . n, so row l of L R is light l's
     * direction in the mesh's own space, and the normals are never turned */
    /*? R n is the turned normal only when R is a rotation: a world matrix
     *? that scales turns normals by the inverse transpose, which is not done */
    /* The rows of the lights that are on, and no others: no one reads them
     * (_light_reach, #698) */
    const fix16_vec3_t *row = &light->light_matrix->row[0];
    fix16_vec3_t *world_row = &world_light_matrix->row[0];

    for (uint32_t left = light->enabled_mask; left != 0; left >>= 1) {
        if ((left & 1) != 0) {
            fix16_vec3_mat33_mul(row, world_rotation, world_row);
        }

        row++;
        world_row++;
    }

    /* The vertices' colours are worked out with the points, on the CPU that
     * works out each one (__points_xform, #115) */
}

/* A vertex's entry in a Gouraud table, from the world light matrix and the
 * colour matrix given: the master's copies of light.c's, so the slave reads
 * none of libmic3d's state (#115) */
uint16_t
__light_vertex_color(const fix16_mat33_t *world_light_matrix,
    const fix16_mat33_t *color_matrix, uint32_t enabled_mask,
    const fix16_vec3_t *vertex_normal)
{
    fix16_t channels[COLOR_CHANNELS];

    _vertex_channels(world_light_matrix, color_matrix, enabled_mask,
        vertex_normal, channels);

    /* Each channel's whole part, the 5 bits of the entry */
    uint16_t color;
    color = COLOR_MSB;

    color |= fix16_int32_to(channels[0]);
    color |= fix16_int32_to(channels[1]) << COLOR_GREEN_SHIFT;
    color |= fix16_int32_to(channels[2]) << COLOR_BLUE_SHIFT;

    return color;
}

/* A vertex's colour before its channels are cut to whole numbers: a corner
 * the near clip makes on an edge of a lit face (#112) takes its colour from
 * the edge's ends, and from these the cut corner is one floor away from the
 * colour in floating point instead of two. The world light matrix is the
 * mesh's, given: a mesh of render_meshes_xform on the slave has its own
 * (#1125), and apart from __light_channels so that one keeps the single
 * caller it is inlined into (called from here too, master alone took 1.6 %
 * more of a field). no_icf: the two have the same body, and folded into one
 * it is the same call again */
void __attribute__((__no_icf__))
__light_vertex_channels(const fix16_mat33_t *world_light_matrix,
    const fix16_vec3_t *vertex_normal, fix16_t *channels)
{
    const light_t * const light = __state.light;

    _vertex_channels(world_light_matrix, light->color_matrix,
        light->enabled_mask, vertex_normal, channels);
}

/* A normal's colour before its channels are cut to whole numbers, from the
 * light matrix given, each row a light's direction in the normal's axes, and
 * the colour matrix: a face lit flat (shade.c, #574) takes it from its own
 * normal and the world light matrix */
void
__light_channels(const fix16_mat33_t *light_matrix, const fix16_vec3_t *normal,
    fix16_t *channels)
{
    const light_t * const light = __state.light;

    _vertex_channels(light_matrix, light->color_matrix, light->enabled_mask,
        normal, channels);
}

static inline void __always_inline
_vertex_channels(const fix16_mat33_t *world_light_matrix,
    const fix16_mat33_t *color_matrix, uint32_t enabled_mask,
    const fix16_vec3_t *vertex_normal, fix16_t *channels)
{
    const fix16_vec3_t *row = &world_light_matrix->row[0];
    const fix16_t *color = &color_matrix->row[0].x;

    /* One light on: the others' reach is zero, so each channel is this one's
     * colour times its reach, the same 64 bits floored (#928) */
    if ((enabled_mask & (enabled_mask - 1)) == 0) {
        if (enabled_mask == (1U << 1)) {
            row++;
            color++;
        } else if (enabled_mask == (1U << 2)) {
            row += 2;
            color += 2;
        }

        const fix16_t one = -fix16_vec3_dot(row, vertex_normal);

        /* Turned away from it, which is what the products below would say */
        if (one <= 0) {
            channels[0] = 0;
            channels[1] = 0;
            channels[2] = 0;

            return;
        }

        channels[0] = _channel_saturate(fix16_mul(color[0], one));
        channels[1] = _channel_saturate(fix16_mul(color[COLOR_ROW], one));
        channels[2] = _channel_saturate(fix16_mul(color[2 * COLOR_ROW], one));

        return;
    }

    /* Each light on its own (Lambert): how much of it reaches the vertex,
     * kept at 0 when the vertex is turned away from it, so a light behind
     * the vertex takes nothing away from the others */
    fix16_vec3_t reach;

    reach.x = _light_reach(world_light_matrix, enabled_mask, 0, vertex_normal);
    reach.y = _light_reach(world_light_matrix, enabled_mask, 1, vertex_normal);
    reach.z = _light_reach(world_light_matrix, enabled_mask, 2, vertex_normal);

    /* No light reaches it, which is what the products below would say */
    if ((reach.x | reach.y | reach.z) == 0) {
        channels[0] = 0;
        channels[1] = 0;
        channels[2] = 0;

        return;
    }

    /* Each channel: the lights' colours in that channel, each times its
     * reach, kept at 0..31 */
    channels[0] = _channel_saturate(fix16_vec3_dot(&color_matrix->row[0], &reach));
    channels[1] = _channel_saturate(fix16_vec3_dot(&color_matrix->row[1], &reach));
    channels[2] = _channel_saturate(fix16_vec3_dot(&color_matrix->row[2], &reach));
}

/* An off light's row is zero (_light_row_update), so it reaches nothing: the
 * mask says so before its dot product does (#928) */
static inline fix16_t __always_inline
_light_reach(const fix16_mat33_t *world_light_matrix, uint32_t enabled_mask,
    light_id_t id, const fix16_vec3_t *vertex_normal)
{
    if ((enabled_mask & (1U << id)) == 0) {
        return 0;
    }

    const fix16_t reach =
        -fix16_vec3_dot(&world_light_matrix->row[id], vertex_normal);

    return ((reach < 0) ? 0 : reach);
}

void
__light_gst_put(void)
{
    light_t * const light = __state.light;

    if (light->gst_count == 0) {
        return;
    }

    /* The SCU's DMA reaches only high work RAM of the CPU bus (SCU User's
     * Manual, third version, 1994, 2.1 DMA Transfer, page 17, Figure 2.2:
     * the area a DMA started from the main CPU reaches is Work RAM-H, the
     * A-Bus and the B-Bus), so tables in low work RAM go with the CPU's
     * DMAC: __gst_put picks by where the tables are */
    __gst_put(light->gouraud_tables, light->vram_base, light->gst_count);
    gst_put_wait();

    light->gst_count = 0;
}

#ifdef DEBUG
/* __light_gst_alloc asked for a table past light_gst_set's pool: libmic3d
 * stops on an assert that names the pool's size and how many tables were
 * asked of it, where assert's own message could only name the test. One for
 * every caller of __light_gst_alloc, the lit faces' and the cut quads' */
void __noreturn
__light_gst_pool_overrun(void)
{
    const light_t * const light __unused = __state.light;

    char message[GST_POOL_MESSAGE_SIZE];

    __janus_assert_words((void)snprintf(message, sizeof(message),
        "light_gst_set's pool: %lu Gouraud tables asked, %lu held",
        (unsigned long)light->gst_count + 1, (unsigned long)light->count));

    /* What assert calls, picolibc's name for it (#48) */
    __janus_assert_fail(__function_name, message);
}
#endif /* DEBUG */

void
light_gst_set(vdp1_gouraud_table_t *gouraud_tables, uint32_t count, vdp1_vram_t vram_base)
{
    POSTED_CHECK();

    light_t * const light = __state.light;

    light->gouraud_tables = gouraud_tables;
    light->count = count;
    light->vram_base = vram_base;
    light->slot_base = vram_base >> 3;

    light->gst_count = 0;
}
