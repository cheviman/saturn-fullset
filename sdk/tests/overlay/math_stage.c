/**
 *    Name:         math_stage.c
 *    Description:  The overlay test's overlay STAGE (#1172): libmic3d and gamemath draw a quad, the overlay's copies or the
 *                  program's by what the program gave the overlay.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#include "math_test.h"

#define SORT_LISTS	64
// The bytes of a VDP1 command table (VDP1 User's Manual ST-013-R3, chapter 6).
#define COMMAND_BYTES	32
// The table of the first face's command: libmic3d's ORDER_INDEX (render.c), past its system clip, local
// coordinates, clear polygon and draw end tables.
#define FACE_TABLE	4

static sort_list_t _sort_lists[SORT_LISTS];
static fix16_vec3_t _points[4];
static fix16_vec3_t _normals[4];
static polygon_t _polygon;
static attribute_t _attribute;
static mesh_t _mesh;

uint32_t
stage_run(workarea_mic3d_t *workarea, uint32_t *commands)
{
	const fix16_t sin = fix16_mul(fix16_sin(DEG2ANGLE(30.0f)), FIX16(4.0f));
	const fix16_t cos = fix16_mul(fix16_cos(DEG2ANGLE(30.0f)), FIX16(4.0f));

	// A square across the view, turned by 30 degrees.
	_points[0] = (fix16_vec3_t){ .x = -cos, .y = -sin, .z = FIX16(-10.0f) };
	_points[1] = (fix16_vec3_t){ .x = sin, .y = -cos, .z = FIX16(-10.0f) };
	_points[2] = (fix16_vec3_t){ .x = cos, .y = sin, .z = FIX16(-10.0f) };
	_points[3] = (fix16_vec3_t){ .x = -sin, .y = cos, .z = FIX16(-10.0f) };

	_polygon.indices.p0 = 0;
	_polygon.indices.p1 = 1;
	_polygon.indices.p2 = 2;
	_polygon.indices.p3 = 3;
	_polygon.flags.sort_type = SORT_TYPE_CENTER;
	_polygon.flags.plane_type = PLANE_TYPE_DOUBLE;
	_attribute.control.link_type = LINK_TYPE_JUMP_ASSIGN;
	_attribute.control.command = COMMAND_TYPE_POLYGON;
	_attribute.palette_data.base_color = RGB1555(1, 31, 16, 0);

	_mesh.points = _points;
	_mesh.points_count = 4;
	_mesh.normals = _normals;
	_mesh.polygons = &_polygon;
	_mesh.attributes = &_attribute;
	_mesh.polygons_count = 1;

	mic3d_init(workarea);
	render_perspective_set(DEG2ANGLE(90.0f));
	render_sort_depth_set(_sort_lists, SORT_LISTS);

	const camera_t camera = {
		.position = { .x = FIX16(1.0f), .y = FIX16(2.0f), .z = FIX16(0.0f) },
		.target = { .x = FIX16(0.0f), .y = FIX16(0.0f), .z = FIX16(-10.0f) },
		.up = { .x = FIX16(0.0f), .y = FIX16(-1.0f), .z = FIX16(0.0f) }
	};
	fix16_mat43_t world;

	camera_lookat(&camera);
	camera_moveto(&camera);
	fix16_mat43_identity(&world);

	render_mesh_xform(&_mesh, &world);
	render_end();
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();

	*commands = render_cmdt_count_get();

	// What mic3d_init() left pointing into the region (saturn.cmake, LIBRARIES).
	cpu_divu_ovfi_clear();

	// FNV-1a over the faces' commands in the VDP1's memory.
	const volatile uint8_t * const vram =
		(const volatile uint8_t *)VDP1_VRAM(FACE_TABLE * COMMAND_BYTES);
	uint32_t hash = 0x811C9DC5UL;

	for (uint32_t i = 0; i < (*commands * COMMAND_BYTES); i++) {
		hash = (hash ^ vram[i]) * 0x01000193UL;
	}

	return hash;
}
