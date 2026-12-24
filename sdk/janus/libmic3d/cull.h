/**
 *    Name:         cull.h
 *    Description:  libmic3d's cull of a whole mesh (#870, #702): render_mesh_xform asks it, with the mesh's bounding
 *                  sphere and its world matrix, whether anything of the mesh can be drawn, before a point is
 *                  transformed. Each test is a RENDER_CULL_* option (render_cull_set).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_CULL_H_
#define _MIC3D_CULL_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16.h>

#include "mic3d/types.h"

// A mesh's sphere in view space (x to the screen's left, z negative in front), its radius grown by CULL_GROWTH_SHIFT and
// CULL_SLACK (cull.c): what every test takes, so a test added here asks nothing else of a mesh.
typedef struct cull_sphere {
	fix16_vec3_t center;
	fix16_t radius;
} cull_sphere_t;

// The options as mic3d_init leaves them, and the last frame's counts none.
void __cull_init(void);
// What the tests take of the projection, worked out again when render.c has changed it: the sides' planes, and the
// near and far planes as the sort lists tell them. margin is the dots past a side its plane is at (OFF_MARGIN).
void __cull_sides_update(uint32_t margin);
void __cull_depth_update(void);
// Whether anything of the mesh can be drawn with this world matrix, by the options on. Counts the mesh either way.
bool __cull_mesh_seen(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
// The frame's end (render_end): the counts since the last one become what render_mesh_stats_get gives.
void __cull_frame_end(void);
// The least whole number whose square is value or more.
uint32_t __cull_sqrt_ceil(uint64_t value);

#endif /* !_MIC3D_CULL_H_ */
