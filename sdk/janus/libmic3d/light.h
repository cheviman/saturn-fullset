/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_LIGHT_H_
#define _MIC3D_LIGHT_H_

#include <gamemath/fix16.h>

#include "state.h"

struct pipeline;

/* What a face's Gouraud table is, given the face in the pipeline */
typedef void (*light_polygon_processor_t)(struct pipeline *pipeline);

typedef struct light {
    /* Pools */
    struct {
        rgb1555_t *colors_pool;
    };

    vdp1_gouraud_table_t *gouraud_tables;
    uint32_t count;
    vdp1_vram_t vram_base;
    uint16_t slot_base;

    /* Matrices */
    struct {
        /* Light matrix: row N is light N's direction when it is on, zero
         * when it is off */
        fix16_mat33_t *light_matrix;
        /* The light matrix turned into the space of the mesh being drawn */
        fix16_mat33_t *world_light_matrix;
        /* Color matrix: column N is light N's color, row 0 red, row 1
         * green, row 2 blue */
        fix16_mat33_t *color_matrix;
    };

    /* Each light's direction, kept while it is off */
    fix16_vec3_t dirs[LIGHT_COUNT];
    /* Bit N set: light N is on */
    uint32_t enabled_mask;
    /* Count of enabled lights */
    uint32_t light_count;
    /* Count of used GSTs */
    uint32_t gst_count;
    /* Flat lighting's rule and, for LIGHT_FLAT_RULE_ONE_LEVEL, its light
     * (light_flat_rule_set, #580) */
    light_flat_rule_t flat_rule;
    light_id_t flat_id;
} __aligned(4) light_t;

static inline uint16_t __always_inline
__light_shading_slot_calculate(gst_slot_t gst_slot)
{
    light_t * const light = __state.light;

    return (light->slot_base + gst_slot);
}

__noreturn void __light_gst_pool_overrun(void);

static inline gst_slot_t __always_inline
__light_gst_alloc(void)
{
    light_t * const light = __state.light;

    /* Every table libmic3d works out, a lit face's and a cut face's quad's
     * (#112), comes from light_gst_set's pool: one past its count lands in
     * the program's memory after the pool and, put, in VDP1 VRAM after the
     * pool's (#144). An assert's, so only under DEBUG, which libmic3d keeps
     * in Release (#103) */
#ifdef DEBUG
    if (light->gst_count >= light->count) {
        __light_gst_pool_overrun();
    }
#endif /* DEBUG */

    const gst_slot_t gst_slot = light->gst_count++;

    return gst_slot;
}

static inline vdp1_gouraud_table_t * __always_inline
__light_gst_get(gst_slot_t gst_slot)
{
    light_t * const light = __state.light;

    return &light->gouraud_tables[gst_slot];
}

void __light_init(void);
bool __light_enabled(void);
bool __light_flat_enabled(void);
void __light_transform(light_polygon_processor_t *processor);
void __light_vertex_channels(const fix16_vec3_t *vertex_normal,
    fix16_t *channels);
void __light_channels(const fix16_mat33_t *light_matrix,
    const fix16_vec3_t *normal, fix16_t *channels);
uint16_t __light_vertex_color(const fix16_mat33_t *world_light_matrix,
    const fix16_mat33_t *color_matrix, const fix16_vec3_t *vertex_normal);
void __light_gst_put(void);
void __light_polygon_colors(const struct pipeline *pipeline, rgb1555_t *colors);

#endif /* _MIC3D_LIGHT_H_ */
