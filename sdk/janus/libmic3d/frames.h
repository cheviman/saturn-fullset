/**
 *    Name:         frames.h
 *    Description:  What libmic3d's own code asks of frames.c (#1047).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_FRAMES_H_
#define _MIC3D_FRAMES_H_

#include <stdint.h>

#include "mic3d/types.h"

// A frame's points alone, in vectors, and the mesh over them but its sphere: render_frame_fixed_xform's (#1048).
void __frame_points_make(const mesh_frames_t *frames, uint32_t frame, fix16_vec3_t *vectors, mesh_t *mesh);

#endif /* !_MIC3D_FRAMES_H_ */
