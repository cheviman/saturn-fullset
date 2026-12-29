/**
 *    Name:         fixed.c
 *    Description:  A model drawn from lists the converter made for the side it is seen from (#1048): the faces that are
 *                  seen, back to front and lit, for each of its frames. render.c puts them in the command list; what is here
 *                  is the test that the camera is where they were made for, and the calls.
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     29-12-2026 (0.1.1: its calls stop while a list is posted, #1140)
 *    Author:       Sebastian Toyos
 *
 *    What a face shows and what covers it depend on where the eye is in the model's own axes, and on nothing else: not on
 *    which way the camera looks, nor on where in the world the model is. So the range is told in those axes, and tested
 *    there.
 */

#include <assert.h>

#include "internal.h"
#include "cull.h"
#include "frames.h"
#include "render.h"

bool
mesh_fixed_camera_test(const mesh_fixed_t *fixed, const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	assert(fixed != NULL);
	assert(world_matrix != NULL);

	fix16_mat43_t view;

	fix16_mat43_mul(__state.render->camera_matrix, world_matrix, &view);

	// A point p of the model is at R p + t from the eye, so the eye, at 0, is at -R^T t of the model
	const fix16_vec3_t * const rows = view.rotation.row;
	const fix16_vec3_t across = { rows[0].x, rows[1].x, rows[2].x };
	const fix16_vec3_t up = { rows[0].y, rows[1].y, rows[2].y };
	const fix16_vec3_t along = { rows[0].z, rows[1].z, rows[2].z };
	const fix16_t x = -fix16_vec3_dot(&across, &view.translation);
	const fix16_t y = -fix16_vec3_dot(&up, &view.translation);
	const fix16_t z = -fix16_vec3_dot(&along, &view.translation);

	if ((y < fixed->height[0]) || (y > fixed->height[1])) {
		return false;
	}

	const uint64_t square = (uint64_t)(((int64_t)x * x) + ((int64_t)z * z));
	const uint64_t least = (uint64_t)((int64_t)fixed->distance[0] * fixed->distance[0]);
	const uint64_t most = (uint64_t)((int64_t)fixed->distance[1] * fixed->distance[1]);

	if ((square < least) || (square > most)) {
		return false;
	}

	// The sines of the turn from the range's start to the eye, and from the eye to its end, times the distance
	const int64_t after = ((int64_t)x * fixed->turn[0][1]) - ((int64_t)z * fixed->turn[0][0]);
	const int64_t before = ((int64_t)z * fixed->turn[1][0]) - ((int64_t)x * fixed->turn[1][1]);

	return fixed->wide ? ((after >= 0) || (before >= 0)) : ((after >= 0) && (before >= 0));
}

void
render_fixed_xform(const mesh_t *mesh, const mesh_fixed_t *fixed, uint32_t frame, const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	assert(mesh != NULL);
	assert(fixed != NULL);
	assert(world_matrix != NULL);
	assert(frame < fixed->count);

	// From anywhere else the lists leave out faces that are seen and draw others in the wrong order
	assert(mesh_fixed_camera_test(fixed, world_matrix));

	if (__cull_mesh_seen(mesh, world_matrix)) {
		__render_fixed_draw(mesh, &fixed->lists[frame], world_matrix);
	}
}

void
render_frame_fixed_xform(const mesh_frames_t *frames, const mesh_fixed_t *fixed, uint32_t frame, fix16_vec3_t *vectors,
    const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	assert(frames != NULL);
	assert(fixed != NULL);
	assert(vectors != NULL);
	assert(world_matrix != NULL);
	assert((frame < frames->count) && (frame < fixed->count));
	assert(mesh_fixed_camera_test(fixed, world_matrix));

	mesh_t mesh;

	mesh.points_count = frames->mesh.points_count;
	mesh.bound = frames->bounds[frame];

	if (__cull_mesh_seen(&mesh, world_matrix)) {
		__frame_points_make(frames, frame, vectors, &mesh);
		__render_fixed_draw(&mesh, &fixed->lists[frame], world_matrix);
	}
}
