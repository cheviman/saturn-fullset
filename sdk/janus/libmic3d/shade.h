/**
 *    Name:         shade.h
 *    Description:  libmic3d's faces lit flat and depth cued (#574): what render.c calls for a mesh and for each
 *                  face it sends; the arithmetic is in mic3d.h, beside render_depth_cue_set.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SHADE_H_
#define _MIC3D_SHADE_H_

#include <stdbool.h>
#include <stdint.h>

#include "render.h"
#include "state.h"

// Whether a face is shaded by shade.c at all: flat lighting or the depth cue on. Read once a mesh, and by a
// cut face's quads, so a program that uses neither pays one test a face.
static inline bool __always_inline
__shade_enabled(void)
{
	const render_flags_t flags = RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE;

	return ((__state.render->render_flags & flags) != 0);
}

void __shade_mesh_begin(void);
void __shade_face(uint32_t polygon_index, int32_t depth);

#endif /* _MIC3D_SHADE_H_ */
