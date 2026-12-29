/**
 *    Name:         lib_b.c
 *    Description:  The overlay test's overlay LIBB (#1155): LIBA's twin, with a call of the program's liblayer2d
 *                  that the resident code does not make.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>
#include <layer2d/sprite_turn.h>

#include "lib_test.h"

static const texture_t _textures[1];
static const mesh_t _mesh;
static fix16_mat43_t _world;

void
libb_run(workarea_mic3d_t *workarea, bool draw, lib_test_seen_t *seen,
    int16_vec2_t corners[4])
{
	mic3d_init(workarea);
	tlist_set(_textures, 1);
	if (draw) {
		render_mesh_xform(&_mesh, &_world);
		render_end();
	}

	const sprite_turn_t turn = {
		.position = INT16_VEC2_INITIALIZER(100, 100),
		.zoom_point = VDP1_CMDT_ZOOM_POINT_CENTER,
		.scale_x = FIX16(1.0),
		.scale_y = FIX16(1.0)
	};

	sprite_turn_corners(&turn, 16, 16, corners);

	seen->got = tlist_get();
	seen->set = _textures;
	seen->function = (uintptr_t)tlist_get;

	// What mic3d_init() left pointing into the region (saturn.cmake, LIBRARIES).
	cpu_divu_ovfi_clear();
}
