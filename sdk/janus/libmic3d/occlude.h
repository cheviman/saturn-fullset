/**
 *    Name:         occlude.h
 *    Description:  What cull.c asks of libmic3d's occluders and portals (occlude.c, #702): whether a mesh's sphere is
 *                  hidden behind an occluder, or shows nothing through the portal the program is in.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.1.1: __occlude_any, #698)
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_OCCLUDE_H_
#define _MIC3D_OCCLUDE_H_

#include <stdbool.h>

#include "cull.h"

// No occluder and no portal.
void __occlude_init(void);
// The frame's end (render_end): its occluders go, and every portal must have been left.
void __occlude_frame_end(void);
// Whether nothing shows through the portal entered last, whatever the mesh.
bool __occlude_portal_closed(void);
// Whether there is an occluder or a portal now.
bool __occlude_any(void);
// Whether a sphere is wholly outside the rectangle of the portal entered last. False with none.
bool __occlude_portal_past(const cull_sphere_t *sphere);
// Whether one of the occluders hides a sphere whole. False with none.
bool __occlude_hidden(const cull_sphere_t *sphere);

#endif /* !_MIC3D_OCCLUDE_H_ */
