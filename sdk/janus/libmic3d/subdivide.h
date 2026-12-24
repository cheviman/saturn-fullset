/**
 *    Name:         subdivide.h
 *    Description:  What render.c asks of the pieces libmic3d picks by itself (#959, mic3d/subdivide_auto.h). By
 *                  pointers, so a program that doesn't set them links none of it, nor liblayer2d's texture cache, and
 *                  render.c needs none of that library's headers.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SUBDIVIDE_H_
#define _MIC3D_SUBDIVIDE_H_

#include <stdbool.h>
#include <stdint.h>

#include "mic3d/types.h"
#include "slave.h"

struct subdivide_auto;

// What the master has still to do for a face whose pieces were asked for (note): nothing, mark the copy it is drawn
// with as used by the frame (its record plus one), or ask for one (the columns, over SUBDIVIDE_NOTE_ASK).
#define SUBDIVIDE_NOTE_NONE	0
#define SUBDIVIDE_NOTE_ASK	0x8000

struct subdivide_auto_ops {
	// Whether a face of the mesh about to be drawn, with its view matrix made, can slide past the limit. The master.
	bool (*mesh_test)(struct subdivide_auto *pieces, const mesh_t *mesh, const fix16_mat43_t *world_matrix);
	// The pieces a face is drawn in, in out, or false when it is drawn whole; cut when a corner has no screen point.
	// Either CPU: it writes nothing but out and note.
	bool (*face_test)(const struct subdivide_auto *pieces, const faces_t *faces, uint32_t face, bool cut,
	    texture_pieces_t *out, uint32_t *note);
	// The note of a face that is drawn, on the master.
	// texture is its CMDSRCA over its CMDSIZE.
	void (*face_note)(struct subdivide_auto *pieces, uint32_t texture, vdp1_cmdt_cm_t color_mode, uint32_t note);
	// render_end, once the frame's faces are done.
	void (*frame_end)(struct subdivide_auto *pieces);
};

#endif /* !_MIC3D_SUBDIVIDE_H_ */
