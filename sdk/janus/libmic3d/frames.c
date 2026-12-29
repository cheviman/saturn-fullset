/**
 *    Name:         frames.c
 *    Description:  libmic3d's models animated by their points (#1047): a frame, or a place between two, worked out from
 *                  the numbers satasset writes into a mesh in the program's memory, and drawn as any mesh is.
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     29-12-2026 (0.1.1: its calls stop while a list is posted, #1140);
 *                  26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The master works out the whole frame before the mesh is drawn, and the slave, when it takes half the points, purges
 *    its cache of the ones it reads first (slave.c): the same memory can hold another frame every time.
 */

#include <assert.h>

#include "internal.h"
#include "cull.h"
#include "frames.h"
#include "render.h"

// What a normal's number is worth, in fix16: 64 or 16384 to one (satasset's mesh_frames.c).
#define FRAMES_NORMAL_STEP_BYTE		1024
#define FRAMES_NORMAL_STEP_HALF		4

// Each component of a point between two is rounded down, by less than a step: the sphere between the two spheres grows by
// more than a step along the three axes, and one of its own.
#define FRAMES_BETWEEN_SLACK		4

#define FRAMES_PART_ONE			0x00010000

// The normals of a frame to work out
#define FRAMES_NORMALS_POINTS		1
#define FRAMES_NORMALS_FACES		2
#define FRAMES_NORMALS_ALL		(FRAMES_NORMALS_POINTS | FRAMES_NORMALS_FACES)

static const fix16_t _zero[3];

static void _frame_make(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, uint32_t normals,
    fix16_vec3_t *vectors, mesh_t *mesh);
static void _vectors_make(const mesh_frames_t *frames, const void *numbers, uint32_t count, uint32_t from, uint32_t to,
    fix16_t part, const fix16_t *offset, const fix16_t *step, fix16_vec3_t *vectors);
static uint32_t _normals_read(void);
static void _bound_make(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, mesh_bound_t *bound);
static void _frame_check(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part);

void
mesh_frame_make(const mesh_frames_t *frames, uint32_t frame, fix16_vec3_t *vectors, mesh_t *mesh)
{
	POSTED_CHECK();

	mesh_between_make(frames, frame, frame, 0, vectors, mesh);
}

void
mesh_between_make(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, fix16_vec3_t *vectors, mesh_t *mesh)
{
	POSTED_CHECK();

	assert(vectors != NULL);
	assert(mesh != NULL);

	_frame_check(frames, from, to, part);
	_bound_make(frames, from, to, part, &mesh->bound);
	_frame_make(frames, from, to, part, FRAMES_NORMALS_ALL, vectors, mesh);
}

void
render_frame_xform(const mesh_frames_t *frames, uint32_t frame, fix16_vec3_t *vectors, const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	render_between_xform(frames, frame, frame, 0, vectors, world_matrix);
}

void
render_between_xform(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, fix16_vec3_t *vectors,
    const fix16_mat43_t *world_matrix)
{
	POSTED_CHECK();

	assert(vectors != NULL);
	assert(world_matrix != NULL);

	mesh_t mesh;

	_frame_check(frames, from, to, part);
	_bound_make(frames, from, to, part, &mesh.bound);

	if (!__cull_mesh_seen(&mesh, world_matrix)) {
		return;
	}

	_frame_make(frames, from, to, part, _normals_read(), vectors, &mesh);
	__render_mesh_draw(&mesh, world_matrix);
}

void
__frame_points_make(const mesh_frames_t *frames, uint32_t frame, fix16_vec3_t *vectors, mesh_t *mesh)
{
	_frame_make(frames, frame, frame, 0, 0, vectors, mesh);
}

// All of mesh but its sphere.
static void
_frame_make(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, uint32_t normals, fix16_vec3_t *vectors,
    mesh_t *mesh)
{
	const uint32_t points_count = frames->mesh.points_count;
	const uint32_t polygons_count = frames->mesh.polygons_count;
	const fix16_t each = (frames->bytes == 1) ? FRAMES_NORMAL_STEP_BYTE : FRAMES_NORMAL_STEP_HALF;
	const fix16_t normal_step[3] = {
		each,
		each,
		each
	};

	mesh->points = vectors;
	mesh->points_count = points_count;
	mesh->normals = NULL;
	mesh->polygons = frames->mesh.polygons;
	mesh->attributes = frames->mesh.attributes;
	mesh->polygons_count = polygons_count;
	mesh->polygon_normals = NULL;

	_vectors_make(frames, frames->points, points_count, from, to, part, frames->offset, frames->step, vectors);
	vectors += points_count;

	if (((normals & FRAMES_NORMALS_POINTS) != 0) && (frames->normals != NULL)) {
		_vectors_make(frames, frames->normals, points_count, from, to, part, _zero, normal_step, vectors);
		mesh->normals = vectors;
		vectors += points_count;
	}

	if (((normals & FRAMES_NORMALS_FACES) != 0) && (frames->polygon_normals != NULL)) {
		_vectors_make(frames, frames->polygon_normals, polygons_count, from, to, part, _zero, normal_step, vectors);
		mesh->polygon_normals = vectors;
	}
}

// A frame's vectors, count of them, from their numbers. The sums wrap and come back: a vector is within fix16, and an
// axis' offset, the middle of its numbers, may not be when the model is as wide as fix16 goes.
#define VECTORS_FRAME(type)                                                                                            \
	do {                                                                                                           \
		const type *a = (const type *)numbers + (from * count * 3);                                            \
                                                                                                                       \
		for (; vectors < end; vectors++, a += 3) {                                                             \
			vectors->x = (fix16_t)(offset_x + ((uint32_t)(int32_t)a[0] * step_x));                         \
			vectors->y = (fix16_t)(offset_y + ((uint32_t)(int32_t)a[1] * step_y));                         \
			vectors->z = (fix16_t)(offset_z + ((uint32_t)(int32_t)a[2] * step_z));                         \
		}                                                                                                      \
	} while (false)

// And between two: what it moves from one to the other is in 32 bits when no point moves 32768 units or more.
#define VECTORS_BETWEEN(type)                                                                                          \
	do {                                                                                                           \
		const type *a = (const type *)numbers + (from * count * 3);                                            \
		const type *b = (const type *)numbers + (to * count * 3);                                              \
                                                                                                                       \
		for (; vectors < end; vectors++, a += 3, b += 3) {                                                     \
			vectors->x = (fix16_t)(offset_x + ((uint32_t)(int32_t)a[0] * step_x) +                         \
			    (uint32_t)fix16_mul((b[0] - a[0]) * (fix16_t)step_x, part));                               \
			vectors->y = (fix16_t)(offset_y + ((uint32_t)(int32_t)a[1] * step_y) +                         \
			    (uint32_t)fix16_mul((b[1] - a[1]) * (fix16_t)step_y, part));                               \
			vectors->z = (fix16_t)(offset_z + ((uint32_t)(int32_t)a[2] * step_z) +                         \
			    (uint32_t)fix16_mul((b[2] - a[2]) * (fix16_t)step_z, part));                               \
		}                                                                                                      \
	} while (false)

static void
_vectors_make(const mesh_frames_t *frames, const void *numbers, uint32_t count, uint32_t from, uint32_t to, fix16_t part,
    const fix16_t *offset, const fix16_t *step, fix16_vec3_t *vectors)
{
	const uint32_t offset_x = (uint32_t)offset[0];
	const uint32_t offset_y = (uint32_t)offset[1];
	const uint32_t offset_z = (uint32_t)offset[2];
	const uint32_t step_x = (uint32_t)step[0];
	const uint32_t step_y = (uint32_t)step[1];
	const uint32_t step_z = (uint32_t)step[2];
	const fix16_vec3_t * const end = &vectors[count];
	const bool bytes = (frames->bytes == 1);

	if ((part == 0) || (from == to)) {
		if (bytes) {
			VECTORS_FRAME(int8_t);
		} else {
			VECTORS_FRAME(int16_t);
		}
	} else if (bytes) {
		VECTORS_BETWEEN(int8_t);
	} else {
		VECTORS_BETWEEN(int16_t);
	}
}

// The normals the flags on read (render_flags_t): with the flat light the points' are not.
static uint32_t
_normals_read(void)
{
	if (RENDER_FLAG_TEST(FLAT_LIGHTING)) {
		return FRAMES_NORMALS_FACES;
	}

	return (RENDER_FLAG_TEST(LIGHTING)) ? FRAMES_NORMALS_POINTS : 0;
}

// Between two frames a point is on the line between its two places, so it is in the sphere between the two spheres.
static void
_bound_make(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part, mesh_bound_t *bound)
{
	const mesh_bound_t * const a = &frames->bounds[from];
	const mesh_bound_t * const b = &frames->bounds[to];

	*bound = *a;

	if ((part == 0) || (from == to)) {
		return;
	}

	bound->center.x += fix16_mul(b->center.x - a->center.x, part);
	bound->center.y += fix16_mul(b->center.y - a->center.y, part);
	bound->center.z += fix16_mul(b->center.z - a->center.z, part);
	bound->radius += fix16_mul(b->radius - a->radius, part) + FRAMES_BETWEEN_SLACK;
}

static void
_frame_check(const mesh_frames_t *frames, uint32_t from, uint32_t to, fix16_t part)
{
	assert(frames != NULL);
	assert((frames->points != NULL) && (frames->bounds != NULL));
	assert((frames->bytes == 1) || (frames->bytes == 2));
	assert(from < frames->count);
	assert(to < frames->count);
	assert((part >= 0) && (part <= FRAMES_PART_ONE));

	(void)frames;
	(void)from;
	(void)to;
	(void)part;
}
