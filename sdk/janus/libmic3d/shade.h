/**
 *    Name:         shade.h
 *    Description:  libmic3d's faces lit flat and depth cued (#574): what render.c calls for a mesh and for each
 *                  face it sends; the arithmetic is in mic3d.h, beside render_depth_cue_set.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.2.0: a face's colour and its table's slot returned, #928)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SHADE_H_
#define _MIC3D_SHADE_H_

#include <stdbool.h>
#include <stdint.h>

#include "light.h"
#include "render.h"
#include "state.h"

// Whether a face is shaded by shade.c at all: flat lighting or the depth cue on. Read once a mesh, and by a cut
// face, so a program that uses neither pays one test for each.
static inline bool __always_inline
__shade_enabled(void)
{
	const render_flags_t flags = RENDER_FLAGS_FLAT_LIGHTING | RENDER_FLAGS_DEPTH_CUE;

	return ((__state.render->render_flags & flags) != 0);
}

// Whether a face's side seen is read: flat lighting on with one light's level (#580), which counts d the other
// way from the back. Only then is pipeline_t's back_seen worked out.
static inline bool __always_inline
__shade_side_wanted(void)
{
	return (RENDER_FLAG_TEST(FLAT_LIGHTING) && (__state.light->flat_rule == LIGHT_FLAT_RULE_ONE_LEVEL));
}

void __shade_mesh_begin(void);
uint32_t __shade_face_color(uint32_t color, bool textured, uint32_t polygon_index, bool back_seen);
uint32_t __shade_face_slot(int32_t depth);

#endif /* _MIC3D_SHADE_H_ */
