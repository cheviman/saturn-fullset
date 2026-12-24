/**
 *    Name:         cull.h
 *    Description:  libmic3d's cull of a whole mesh (#870, #702): render_mesh_xform asks it, with the mesh's bounding
 *                  sphere and its world matrix, whether anything of the mesh can be drawn, before a point is
 *                  transformed. Each test is a RENDER_CULL_* option (render_cull_set).
 *    Version:      0.4.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.4.0: the test without the count, #700);
 *                  24-12-2026 (0.3.0: what the quick test is told, #698);
 *                  24-12-2026 (0.2.0: what the occluders and the portals take, #702)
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
// What the test every mesh pays takes of the options, the camera's type, the projection and the occluders and portals:
// after any of them changes.
void __cull_quick_update(void);
// The camera's matrix was written, or, shared, the program has it to write at any time (camera_matrix_get).
void __cull_camera_changed(bool shared);
// Whether anything of the mesh can be drawn with this world matrix, by the options on. Counts the mesh either way, and
// asks first whether the display mode changed (__render_display_check).
bool __cull_mesh_seen(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
// The same answer for a mesh that isn't being drawn yet: the frame's counts stay as they were (#700).
bool __cull_mesh_asked(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
// The frame's end (render_end): the counts since the last one become what render_mesh_stats_get gives.
void __cull_frame_end(void);
// The options on, for what gives the tests something to test (occlude.c).
render_cull_t __cull_options_get(void);
// A point of the world in view space, as a sphere's centre goes there: the axis whose dots the display halves, halved.
void __cull_view_place(const fix16_vec3_t *world, fix16_vec3_t *view);
// The depths between which everything is drawn: before near nothing is sure to be, and from far on neither.
void __cull_depths_get(fix16_t *near, fix16_t *far);
// Whether coord, along x (way 0) or y (1), is past the screen's side on the negative way: a slope with the perspective
// camera, units with the orthographic one.
bool __cull_side_out(uint32_t way, fix16_t coord);
// The least whole number whose square is value or more.
uint32_t __cull_sqrt_ceil(uint64_t value);

#endif /* !_MIC3D_CULL_H_ */
