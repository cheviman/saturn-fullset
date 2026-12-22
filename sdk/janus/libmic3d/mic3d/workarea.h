/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _MIC3D_WORKAREA_H_
#define _MIC3D_WORKAREA_H_

/**
 * @file
 * @brief Declares typed, aligned memory pool structures and a composite workarea descriptor for the mic3d rendering
 * subsystem.
 */

#include <stdint.h>

#include <mic3d/config.h>
#include <mic3d/sizes.h>

/** Number of sort singles in the pool, equal to the configured command count. */
#define POOL_MIC3D_SORT_SINGLES_COUNT    CONFIG_MIC3D_CMDT_COUNT
/** Number of command structures in the pool, equal to the configured command count. */
#define POOL_MIC3D_CMDTS_COUNT           CONFIG_MIC3D_CMDT_COUNT
/** Number of depth values in the pool, equal to the configured points count. */
#define POOL_MIC3D_DEPTH_VALUES_COUNT    CONFIG_MIC3D_POINTS_COUNT
/** Number of Z values in the pool, equal to the configured points count. */
#define POOL_MIC3D_Z_VALUES_COUNT        CONFIG_MIC3D_POINTS_COUNT
/** Number of screen points in the pool, equal to the configured points count. */
#define POOL_MIC3D_SCREEN_POINTS_COUNT   CONFIG_MIC3D_POINTS_COUNT
/** Number of render matrices in the pool, fixed at 2. */
#define POOL_MIC3D_RENDER_MATRICES_COUNT 2
/** Number of light matrices in the pool, fixed at 3. */
#define POOL_MIC3D_LIGHT_MATRICES_COUNT  3
/** Number of colors in the pool, equal to the configured points count. */
#define POOL_MIC3D_COLORS_COUNT          CONFIG_MIC3D_POINTS_COUNT

/** Size in bytes of the sort singles pool area. */
#define WORKAREA_MIC3D_SORT_SINGLES_BYTE_SIZE    (STRUCT_MIC3D_SORT_SINGLES_BYTE_SIZE * POOL_MIC3D_SORT_SINGLES_COUNT)
/** Size in bytes of the command structures pool area. */
#define WORKAREA_MIC3D_CMDTS_BYTE_SIZE           (STRUCT_MIC3D_CMDTS_BYTE_SIZE * POOL_MIC3D_CMDTS_COUNT)
/** Size in bytes of the depth values pool area. */
#define WORKAREA_MIC3D_DEPTH_VALUES_BYTE_SIZE    (STRUCT_MIC3D_DEPTH_VALUES_BYTE_SIZE * POOL_MIC3D_DEPTH_VALUES_COUNT)
/** Size in bytes of the Z values pool area. */
#define WORKAREA_MIC3D_Z_VALUES_BYTE_SIZE        (STRUCT_MIC3D_Z_VALUES_BYTE_SIZE * POOL_MIC3D_Z_VALUES_COUNT)
/** Size in bytes of the screen points pool area. */
#define WORKAREA_MIC3D_SCREEN_POINTS_BYTE_SIZE   (STRUCT_MIC3D_SCREEN_POINTS_BYTE_SIZE * POOL_MIC3D_SCREEN_POINTS_COUNT)
/** Size in bytes of the render matrices pool area. */
#define WORKAREA_MIC3D_RENDER_MATRICES_BYTE_SIZE (STRUCT_MIC3D_RENDER_MATRICES_BYTE_SIZE * POOL_MIC3D_RENDER_MATRICES_COUNT)
/** Size in bytes of the light matrices pool area. */
#define WORKAREA_MIC3D_LIGHT_MATRICES_BYTE_SIZE  (STRUCT_MIC3D_LIGHT_MATRICES_BYTE_SIZE * POOL_MIC3D_LIGHT_MATRICES_COUNT)
/** Size in bytes of the colors pool area. */
#define WORKAREA_MIC3D_COLORS_BYTE_SIZE          (STRUCT_MIC3D_COLORS_BYTE_SIZE * POOL_MIC3D_COLORS_COUNT)
/** Size in bytes of the general work area. */
#define WORKAREA_MIC3D_WORK_BYTE_SIZE            (STRUCT_MIC3D_WORK_BYTE_SIZE)

/** Required memory alignment in bytes for the sort singles pool, set to 16. */
#define WORKAREA_MIC3D_SORT_SINGLES_ALIGNMENT    16
/** Required memory alignment in bytes for the command structures pool, set to 16. */
#define WORKAREA_MIC3D_CMDTS_ALIGNMENT           16
/** Required memory alignment in bytes for the depth values pool, set to 16. */
#define WORKAREA_MIC3D_DEPTH_VALUES_ALIGNMENT    16
/** Required memory alignment in bytes for the Z values pool, set to 16. */
#define WORKAREA_MIC3D_Z_VALUES_ALIGNMENT        16
/** Required memory alignment in bytes for the screen points pool, set to 16. */
#define WORKAREA_MIC3D_SCREEN_POINTS_ALIGNMENT   16
/** Required memory alignment in bytes for the render matrices pool, set to 16. */
#define WORKAREA_MIC3D_RENDER_MATRICES_ALIGNMENT 16
/** Required memory alignment in bytes for the light matrices pool, set to 16. */
#define WORKAREA_MIC3D_LIGHT_MATRICES_ALIGNMENT  16
/** Required memory alignment in bytes for the colors pool, set to 16. */
#define WORKAREA_MIC3D_COLORS_ALIGNMENT          16
/** Required memory alignment in bytes for the general work area, set to 16. */
#define WORKAREA_MIC3D_WORK_ALIGNMENT            16

#define __WORKAREA_MIC3D_DECLARE_STRUCT(lname, uname)                          \
    typedef struct workarea_mic3d_##lname {                                    \
        uint8_t pool[WORKAREA_MIC3D_##uname##_BYTE_SIZE];                      \
    } __aligned(WORKAREA_MIC3D_##uname##_ALIGNMENT) workarea_mic3d_##lname##_t

/** Memory area for the sort singles pool, sized for the configured command count and aligned to 16 bytes. */
__WORKAREA_MIC3D_DECLARE_STRUCT(sort_singles, SORT_SINGLES);
/** Memory area for the command structures pool, sized for the configured command count and aligned to 16 bytes. */
__WORKAREA_MIC3D_DECLARE_STRUCT(cmdts, CMDTS);
/**
 * Byte array of WORKAREA_MIC3D_DEPTH_VALUES_BYTE_SIZE bytes, one slot per point (CONFIG_MIC3D_POINTS_COUNT), aligned to
 * 16 bytes. libmic3d keeps a point's sort list in it, and what the point is past.
 */
__WORKAREA_MIC3D_DECLARE_STRUCT(depth_values, DEPTH_VALUES);
/**
 * Byte array of WORKAREA_MIC3D_Z_VALUES_BYTE_SIZE bytes, one slot per point (CONFIG_MIC3D_POINTS_COUNT), aligned to 16
 * bytes. libmic3d reads and writes none of it: the depths are in depth_values.
 */
__WORKAREA_MIC3D_DECLARE_STRUCT(z_values, Z_VALUES);
/**
 * Byte array of WORKAREA_MIC3D_SCREEN_POINTS_BYTE_SIZE bytes, one slot per point (CONFIG_MIC3D_POINTS_COUNT), aligned
 * to 16 bytes.
 */
__WORKAREA_MIC3D_DECLARE_STRUCT(screen_points, SCREEN_POINTS);
/** Byte array of WORKAREA_MIC3D_RENDER_MATRICES_BYTE_SIZE bytes for 2 render matrices, aligned to 16 bytes. */
__WORKAREA_MIC3D_DECLARE_STRUCT(render_matrices, RENDER_MATRICES);
/** Byte array of WORKAREA_MIC3D_LIGHT_MATRICES_BYTE_SIZE bytes for 3 light matrices, aligned to 16 bytes. */
__WORKAREA_MIC3D_DECLARE_STRUCT(light_matrices, LIGHT_MATRICES);
/**
 * Byte array of WORKAREA_MIC3D_COLORS_BYTE_SIZE bytes, one slot per point (CONFIG_MIC3D_POINTS_COUNT), aligned to 16
 * bytes.
 */
__WORKAREA_MIC3D_DECLARE_STRUCT(colors, COLORS);
/** Byte array of WORKAREA_MIC3D_WORK_BYTE_SIZE bytes, aligned to 16 bytes. */
__WORKAREA_MIC3D_DECLARE_STRUCT(work, WORK);

#undef __WORKAREA_MIC3D_DECLARE_STRUCT

/** One pointer to each of the workarea_mic3d_*_t buffers, gathered in a single structure. */
typedef struct workarea_mic3d {
    /** Pointer to the workarea_mic3d_depth_values_t buffer. */
    workarea_mic3d_depth_values_t *depth_values;
    /** Pointer to the workarea_mic3d_z_values_t buffer, or NULL: libmic3d doesn't use it. */
    workarea_mic3d_z_values_t *z_values;
    /** Pointer to the workarea_mic3d_screen_points_t buffer. */
    workarea_mic3d_screen_points_t *screen_points;
    /** Pointer to the workarea_mic3d_sort_singles_t buffer, sized CONFIG_MIC3D_CMDT_COUNT. */
    workarea_mic3d_sort_singles_t *sort_singles;
    /** Pointer to the workarea_mic3d_cmdts_t buffer, sized CONFIG_MIC3D_CMDT_COUNT. */
    workarea_mic3d_cmdts_t *cmdts;
    /** Pointer to the workarea_mic3d_render_matrices_t buffer. */
    workarea_mic3d_render_matrices_t *render_matrices;
    /** Pointer to the workarea_mic3d_light_matrices_t buffer. */
    workarea_mic3d_light_matrices_t *light_matrices;
    /** Pointer to the workarea_mic3d_colors_t buffer. */
    workarea_mic3d_colors_t *colors;
    /** Pointer to the workarea_mic3d_work_t buffer. */
    workarea_mic3d_work_t *work;
} workarea_mic3d_t;

#endif /* !_MIC3D_WORKAREA_H_ */
