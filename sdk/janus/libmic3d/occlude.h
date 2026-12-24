/**
 *    Name:         occlude.h
 *    Description:  What cull.c asks of libmic3d's occluders and portals (occlude.c, #702): whether a mesh's sphere is
 *                  hidden behind an occluder, or shows nothing through the portal the program is in. It
 *                  asks by pointers that render_occluder_add and render_portal_enter set, so a program that calls
 *                  neither links none of occlude.c (#1021).
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: by pointers, #1021)
 *                  24-12-2026 (0.1.1: whether there is any, #698)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_OCCLUDE_H_
#define _MIC3D_OCCLUDE_H_

#include <stdbool.h>

#include "cull.h"

typedef struct {
	// No occluder and no portal.
	void (*reset)(void);
	// The frame's end (render_end): its occluders go, and every portal must have been left.
	void (*frame_end)(void);
	// Whether there is an occluder or a portal now.
	bool (*any)(void);
	// Whether nothing shows through the portal entered last, whatever the mesh.
	bool (*portal_closed)(void);
	// Whether a sphere is wholly outside the rectangle of the portal entered last. False with none.
	bool (*portal_past)(const cull_sphere_t *sphere);
	// Whether one of the occluders hides a sphere whole. False with none.
	bool (*hidden)(const cull_sphere_t *sphere);
} occlude_ops_t;

// From here on cull.c asks these.
void __cull_occlude_set(const occlude_ops_t *occlude);

#endif /* !_MIC3D_OCCLUDE_H_ */
