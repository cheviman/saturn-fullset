/**
 *    Name:         frame.h
 *    Description:  The frame each overlay of sdk/tests/mic3d_divu draws (#1168), in the overlay that includes it, with its own
 *                  copy of libmic3d: two faces, the least libmic3d splits, faces and points, with the slave.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DIVU_FRAME_H
#define DIVU_FRAME_H

#include <janus.h>
#include <mic3d.h>

#define SORT_LISTS		16
#define FACES			2
#define POINTS			(FACES * 4)

static sort_list_t _sort_lists[SORT_LISTS];

// Two squares of 2 units, 10 ahead of the camera, side by side.
static const fix16_vec3_t _front[POINTS] = {
	FIX16_VEC3_INITIALIZER(-3, 1, -10), FIX16_VEC3_INITIALIZER(-1, 1, -10),
	FIX16_VEC3_INITIALIZER(-1, -1, -10), FIX16_VEC3_INITIALIZER(-3, -1, -10),
	FIX16_VEC3_INITIALIZER(1, 1, -10), FIX16_VEC3_INITIALIZER(3, 1, -10),
	FIX16_VEC3_INITIALIZER(3, -1, -10), FIX16_VEC3_INITIALIZER(1, -1, -10)
};

// Two floors from 10 ahead to the camera's plane: the master's points and the slave's half each hold two with z of 0,
// which their projection divides by (#1192).
static const fix16_vec3_t _plane_points[POINTS] = {
	FIX16_VEC3_INITIALIZER(-3, -1, -10), FIX16_VEC3_INITIALIZER(-1, -1, -10),
	FIX16_VEC3_INITIALIZER(-1, -1, 0), FIX16_VEC3_INITIALIZER(-3, -1, 0),
	FIX16_VEC3_INITIALIZER(1, -1, -10), FIX16_VEC3_INITIALIZER(3, -1, -10),
	FIX16_VEC3_INITIALIZER(3, -1, 0), FIX16_VEC3_INITIALIZER(1, -1, 0)
};

static const fix16_vec3_t *_points = _front;

static polygon_t _polygons[FACES];
static attribute_t _attributes[FACES];
static mesh_t _mesh;
static fix16_mat43_t _world;

static uint32_t
_frame_draw(workarea_mic3d_t *workarea)
{
	for (uint32_t f = 0; f < FACES; f++) {
		_polygons[f].indices.p0 = (4 * f) + 0;
		_polygons[f].indices.p1 = (4 * f) + 1;
		_polygons[f].indices.p2 = (4 * f) + 2;
		_polygons[f].indices.p3 = (4 * f) + 3;
		_polygons[f].flags.sort_type = SORT_TYPE_CENTER;
		_polygons[f].flags.plane_type = PLANE_TYPE_DOUBLE;
		_attributes[f].control.link_type = LINK_TYPE_JUMP_ASSIGN;
		_attributes[f].control.command = COMMAND_TYPE_POLYGON;
		_attributes[f].palette_data.base_color = RGB1555(1, 31, 31, 31);
	}

	_mesh.points = _points;
	_mesh.points_count = POINTS;
	_mesh.polygons = _polygons;
	_mesh.attributes = _attributes;
	_mesh.polygons_count = FACES;

	mic3d_init(workarea);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	render_cpus_set(RENDER_CPUS_SPLIT);
	fix16_mat43_identity(&_world);

	render_mesh_xform(&_mesh, &_world);
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
	vdp1_sync_wait();
	vdp2_sync_wait();

	return cpu_perf_ticks_get(render_slave_perf_get());
}

#endif /* DIVU_FRAME_H */
