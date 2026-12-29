/**
 *    Name:         lib_a.c
 *    Description:  The overlay test's overlay LIBA (#1155): libmic3d's state set and read back, in whichever copy
 *                  its calls reach: its own, or in the control the program's.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mic3d.h>

#include "lib_test.h"

static const texture_t _textures[1];
static const mesh_t _mesh;
static fix16_mat43_t _world;

void
liba_run(workarea_mic3d_t *workarea, bool draw, lib_test_seen_t *seen)
{
	mic3d_init(workarea);
	tlist_set(_textures, 1);
	if (draw) {
		render_mesh_xform(&_mesh, &_world);
		render_end();
	}

	seen->got = tlist_get();
	seen->set = _textures;
	seen->function = (uintptr_t)tlist_get;

	// What mic3d_init() left pointing into the region (saturn.cmake, LIBRARIES).
	cpu_divu_ovfi_clear();
}
