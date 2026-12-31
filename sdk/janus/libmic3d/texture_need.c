/**
 *    Name:         texture_need.c
 *    Description:  What a mesh needs of a texture set (#700): which textures its faces have and how much of the mesh
 *                  each covers, worked out once, and each frame how many dots that is, from the mesh's sphere at its
 *                  distance. And the copy to VDP1 VRAM a set makes unless it is told otherwise,
 *                  and what the set asks of the queue that copy waits in (#1264).
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     31-12-2026 (0.1.1: a load in the DMA queue is drawn small until it has been sent, #1264)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <cpu/divu.h>
#include <scu/map.h>
#include <vdp.h>

#include "internal.h"
#include "level.h"
#include "mic3d/texture_set.h"
#include "texture_set_queue.h"

// A radius in dots stops here: a mesh that large covers more than the screen, and its square times NEED_AREA_MAX fits
// 32 bits.
#define NEED_RADIUS_MAX		512
// The most a texture's faces count for, in 256ths of the sphere's radius squared: a sphere's own whole surface is 3217.
#define NEED_AREA_MAX		0x3FFF
// A face's area is half its diagonals' cross product, in fix16 of the radius squared, to 256ths.
#define NEED_AREA_SHIFT		(16 - 8 + 1)

#define ADDRESS_CACHE_MASK	0x1FFFFFFFUL
// How far from 1.0 the square of a matrix's row is taken for a rotation's, whose scale is 1: 1/64, half of it in the
// length.
#define NEED_RIGID_SLACK	0x400

static uint32_t _face_area(const mesh_t *mesh, const polygon_t *polygon);
static uint32_t _radius_dots(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
static inline bool _row_rigid(const fix16_vec3_t *row);

uint32_t
texture_needs_make(const mesh_t *mesh, texture_need_t *needs, uint32_t needs_max)
{
	assert(mesh != NULL);
	assert(needs != NULL);
	// The areas are told by the sphere's radius: mesh_bound_make gives a mesh one
	assert(mesh->bound.radius > MESH_BOUND_NONE);

	uint32_t count;
	count = 0;

	for (uint32_t f = 0; f < mesh->polygons_count; f++) {
		const polygon_t * const polygon = &mesh->polygons[f];

		if (!polygon->flags.use_texture) {
			continue;
		}

		const texture_slot_t texture = mesh->attributes[f].texture_slot;

		uint32_t n;
		n = 0;

		while ((n < count) && (needs[n].texture != texture)) {
			n++;
		}

		if (n == count) {
			assert((count < needs_max) && "texture_needs_make: the mesh has more textures than needs_max");
			needs[n].texture = texture;
			needs[n].area = 0;
			count++;
		}

		// A face too small to count is still one that needs its texture
		const uint32_t area = needs[n].area + max(_face_area(mesh, polygon), 1UL);

		needs[n].area = (uint16_t)min(area, (uint32_t)NEED_AREA_MAX);
	}

	return count;
}

bool
texture_set_mesh_need(texture_set_t *set, const mesh_t *mesh, const texture_need_t *needs, uint32_t needs_count,
    const fix16_mat43_t *world_matrix)
{
	assert(set != NULL);
	assert(mesh != NULL);
	assert(mesh->bound.radius > MESH_BOUND_NONE);
	assert(world_matrix != NULL);

	if (!__cull_mesh_asked(mesh, world_matrix)) {
		return false;
	}

	const uint32_t radius = _radius_dots(mesh, world_matrix);
	const uint32_t square = radius * radius;

	for (uint32_t n = 0; n < needs_count; n++) {
		texture_set_need(set, needs[n].texture, (square * needs[n].area) >> 8);
	}

	return true;
}

bool
texture_set_load(void *dst, const void *src, uint32_t size)
{
	// The SCU's DMA locks the machine if it reads low work RAM (scu/dma.h)
	if ((((uint32_t)src & ADDRESS_CACHE_MASK) - LWRAM(0)) < LWRAM_SIZE) {
		(void)memcpy(dst, src, size);

		return true;
	}

	return vdp_dma_enqueue(dst, src, size);
}

// A face's area, in 256ths of its mesh's sphere's radius squared. For a triangle, whose last corner is one of the
// others again, half its diagonals' cross product is its area too.
static uint32_t
_face_area(const mesh_t *mesh, const polygon_t *polygon)
{
	fix16_vec3_t diagonals[2];

	for (uint32_t d = 0; d < 2; d++) {
		const fix16_vec3_t * const from = &mesh->points[polygon->indices.p[d]];
		const fix16_vec3_t * const to = &mesh->points[polygon->indices.p[d + 2]];
		const int64_t radius = mesh->bound.radius;

		// Inside the sphere, so at most 2.0 each
		diagonals[d].x = (fix16_t)((((int64_t)to->x - from->x) << 16) / radius);
		diagonals[d].y = (fix16_t)((((int64_t)to->y - from->y) << 16) / radius);
		diagonals[d].z = (fix16_t)((((int64_t)to->z - from->z) << 16) / radius);
	}

	fix16_vec3_t cross;
	fix16_vec3_cross(&diagonals[0], &diagonals[1], &cross);

	const uint64_t square = (uint64_t)((int64_t)cross.x * cross.x) + (uint64_t)((int64_t)cross.y * cross.y) +
	    (uint64_t)((int64_t)cross.z * cross.z);

	return __cull_sqrt_ceil(square) >> NEED_AREA_SHIFT;
}

// The radius of a mesh's sphere on the screen, in dots, at its centre's distance (level.c's size, halved).
static uint32_t
_radius_dots(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
	const render_t * const render = __state.render;
	const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);

	const fix16_mat33_t * const rotation = &world_matrix->rotation;

	uint32_t radius;
	radius = (uint32_t)mesh->bound.radius;

	if (!_row_rigid(&rotation->row[0]) || !_row_rigid(&rotation->row[1]) || !_row_rigid(&rotation->row[2])) {
		const uint64_t scaled = ((uint64_t)radius * __level_scale_calculate(rotation)) >> 16;

		radius = (uint32_t)min(scaled, (uint64_t)INT32_MAX);
	}

	// In dots, by the distance: both sides of the division in fix16
	const uint64_t size =
	    ((uint64_t)radius * (uint32_t)(perspective ? render->screen_distance : render->ortho_size)) >> 16;

	if (!perspective) {
		return (uint32_t)min(size >> 16, (uint64_t)NEED_RADIUS_MAX);
	}

	const fix16_mat43_t * const camera = render->camera_matrix;

	fix16_vec3_t world;

	fix16_mat43_pos3_mul(world_matrix, &mesh->bound.center, &world);

	const fix16_t depth = -(fix16_vec3_dot(&camera->rotation.row[2], &world) + camera->translation.z);

	// Level with the eye, behind it, or so near that the quotient passes the limit
	if ((depth <= 0) || (size >= ((uint64_t)(uint32_t)depth * NEED_RADIUS_MAX))) {
		return NEED_RADIUS_MAX;
	}

	cpu_divu_64_32_set((uint32_t)(size >> 32), (uint32_t)size, (uint32_t)depth);

	return cpu_divu_quotient_get();
}

// A row whose sides are over 2 would pass fix16 in its square: not a rotation's either
static inline bool __always_inline
_row_rigid(const fix16_vec3_t *row)
{
	if (((uint32_t)(row->x + 0x20000) | (uint32_t)(row->y + 0x20000) | (uint32_t)(row->z + 0x20000)) >= 0x40000) {
		return false;
	}

	return ((uint32_t)(fix16_vec3_dot(row, row) - (0x10000 - NEED_RIGID_SLACK)) < (2 * NEED_RIGID_SLACK));
}

texture_set_queue_mark_t
__texture_set_queue_mark(void)
{
	// The count of sends first: a VBLANK-IN between the two reads is then seen as one during the load
	const uint32_t sent = vdp_dma_sent_count_get();

	return (texture_set_queue_mark_t){ .sent = sent, .count = vdp_dma_count_get() };
}

uint32_t
__texture_set_queue_ticket(texture_set_queue_mark_t mark)
{
	const uint32_t count = vdp_dma_count_get();
	const uint32_t sent = vdp_dma_sent_count_get();

	// The load queued something when the queue grew. With a VBLANK-IN in between, anything left in it may be of this
	// load: it is waited for, at worst for nothing
	if ((sent == mark.sent) ? (count <= mark.count) : (count == 0)) {
		return 0;
	}

	// Never 0: the low bit
	return (sent << 1) | 1;
}

bool
__texture_set_queue_sent(uint32_t ticket)
{
	// Sent since the load was queued, or with nothing left in the queue, when the VBLANK-IN came before the ticket
	return ((((vdp_dma_sent_count_get() << 1) | 1) != ticket) || (vdp_dma_count_get() == 0));
}
