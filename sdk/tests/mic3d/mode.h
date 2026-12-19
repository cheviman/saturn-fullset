/**
 *    Name:         mode.h
 *    Description:  Sets a display mode of scene.h's scene_mode_cases and the frame buffer it takes (#111), for
 *                  main.c's mode discs and clear_rows.c.
 *    Version:      0.2.1
 *    Created:      01-12-2026
 *    Modified:     18-12-2026 (0.2.1: mode_near_floor, #524)
 *    Author:       Sebastian Toyos
 */

#ifndef MODE_H
#define MODE_H

#include <janus.h>
#include "scene.h"

#ifndef MIC3D_MODE_CONTROL
#define MIC3D_MODE_CONTROL SCENE_MODE_CONTROL_NONE
#endif

// scene_mode_cases's columns (the first, whether it's a PAL console's mode, is modes.py's alone), and TVMD's fields
// (VDP2 User's Manual ST-058-R2, pp. 16-17): HRESO 2 and 3 are 640 and 704 dots, 4 and up the exclusive monitor's;
// LSMD 3 is double-density interlace.
#define MODE_HRESO 1
#define MODE_VRESO 2
#define MODE_LSMD 3
#define MODE_HRESO_HIGH 2
#define MODE_HRESO_EXCLUSIVE 4
#define MODE_LSMD_DOUBLE 3

static inline const uint8_t *
mode_row_get(uint32_t mode_case)
{
	return &scene_mode_cases[mode_case * SCENE_MODE_CASE_FIELDS];
}

static inline void
mode_set(uint32_t mode_case)
{
	// TVMD's LSMD as Janus names it: 0 none, 2 single-density, 3 double-density.
	static const vdp2_tvmd_interlace_t interlace[] = {
		VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_INTERLACE_SINGLE,
		VDP2_TVMD_INTERLACE_DOUBLE
	};
	const uint8_t * const row = mode_row_get(mode_case);

	vdp2_tvmd_display_res_set(interlace[row[MODE_LSMD]], (vdp2_tvmd_horz_t)row[MODE_HRESO],
	    (vdp2_tvmd_vert_t)row[MODE_VRESO]);
}

// Whether the mode takes the 8-bit frame buffer: 640 and 704 dots on a TV.
static inline bool
mode_byte(uint32_t mode_case)
{
	const uint32_t hreso = mode_row_get(mode_case)[MODE_HRESO];

	return ((hreso >= MODE_HRESO_HIGH) && (hreso < MODE_HRESO_EXCLUSIVE));
}

static inline bool
mode_double(uint32_t mode_case)
{
	return (mode_row_get(mode_case)[MODE_LSMD] == MODE_LSMD_DOUBLE);
}

// Whether the mode's disc draws the near floor. In double-density interlace each field shows lines of its own, so its
// list has one field, and at 640 and 704 dots the floor alone takes more: 566,472 VDP1 cycles of mode 14's 713,005 at
// the console's figures (#524). mic3d.py leaves it out of the same modes; the single-density ones and the orthographic
// discs draw it at those widths.
static inline bool
mode_near_floor(uint32_t mode_case)
{
	return !(mode_double(mode_case) && mode_byte(mode_case));
}

// The frame buffer the mode takes (VDP1 User's Manual ST-013-R3, Table 4.2, p. 37), or the control's.
static inline void
mode_env_set(uint32_t mode_case)
{
	const uint32_t hreso = mode_row_get(mode_case)[MODE_HRESO];

	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;

	if (hreso >= MODE_HRESO_EXCLUSIVE) {
		// Janus's default takes HDTV and the VDP1 screen's erase area here (#384); the control turns HDTV off.
		if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_NO_HDTV) {
			env.hdtv = VDP1_ENV_HDTV_OFF;
		}
	} else if (mode_byte(mode_case)) {
		env.bpp = (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_WORD_DOTS) ? VDP1_ENV_BPP_16 : VDP1_ENV_BPP_8;
		env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	}
	if (MIC3D_MODE_CONTROL == SCENE_MODE_CONTROL_ROTATED) {
		env.rotation = VDP1_ENV_ROTATION_90;
	}

	vdp1_env_set(&env);
}

#endif /* !MODE_H */
