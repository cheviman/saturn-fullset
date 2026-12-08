/**
 *    Name:         face_shade.h
 *    Description:  libmic3d's faces lit flat and depth cued (#574): faces of one quad each, each a mesh with its own
 *                  rotation, lights and flags, drawn every frame. face_shade.c draws them; face_shade.py reads this
 *                  file and checks each face's command table, CMDCOLR, CMDPMOD and CMDGRDA, against mic3d.h's
 *                  arithmetic worked out on its own.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it. Normals, directions and rotations are fix16 (65536 is
 *    1.0), distances and points whole units of libmic3d's world.
 */

#ifndef FACE_SHADE_H
#define FACE_SHADE_H

#include <stdint.h>

// 320 x 224 (TVMD's HRESO 0, ST-058-R2, p. 16), square dots, the 16-bit frame buffer. The eye is the identity
// camera (no camera_lookat): view space is the world, z negative in front. A field of view of 90 degrees puts the
// screen at 160 units, half the width over tan 45 (math3d_view_distance_calc, whose sine and cosine of 45 are one
// table entry); the near level 7 puts the near plane at 160 / 2^8 and the far level 2 the far plane at 160 x 2^2
// (render.c _near_update, _far_update), and there are 256 sort lists.
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_SCREEN_DISTANCE 160
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 2
#define SCENE_SORT_LIST_COUNT 256

// The depth cue (render_depth_cue_set): SCENE_CUE_COUNT Gouraud tables at SCENE_CUE_VRAM in VDP1 VRAM, where
// nothing else is in this test (Janus's texture partition, vdp1/vram.h, after 2048 command tables), from
// SCENE_CUE_NEAR to SCENE_CUE_FAR units in front of the eye. Table k's four entries are all SCENE_CUE_ENTRY_TOP
// less k in each channel, darker the farther.
#define SCENE_CUE_VRAM 0x10000
#define SCENE_CUE_COUNT 8
#define SCENE_CUE_NEAR 100
#define SCENE_CUE_FAR 400
#define SCENE_CUE_ENTRY_TOP 16

// The program's Gouraud tables (gst_set), Janus's default Gouraud partition as scene.h's: a face lit only flat
// keeps the CMDGRDA of its own slot there, with no table of light_gst_set's, which is given none.
#define SCENE_GST_VRAM 0x7BFE0

// The rotations, row by row, a world matrix's rotation part: the identity, 50 degrees about y, 35 about x after
// -70 about z, and 120 about (1, 2, 3).
#define SCENE_ROTATION_FIELDS 9
static const int32_t scene_rotations[] = {
	65536, 0, 0, 0, 65536, 0, 0, 0, 65536,
	42126, 0, 50203, 0, 65536, 0, -50203, 0, 42126,
	22415, 61584, 0, -50446, 18361, -37590, -35323, 12857, 53684,
	-25746, -31462, 51402, 59549, -4681, 26962, -9272, 57299, 30427,
};

// The light sets: three lights each, light 0 to 2, each its switch (light_toggle), the way it travels
// (light_dir_set, a unit vector) and its colour (light_color_set, each channel 0..31). Set 1 has all three on, set 2
// two whose colours add past 31, set 3 none on (so no face is lit), set 4 one along -z, which reaches a face
// turned to the eye fully.
#define SCENE_LIGHT_FIELDS 7
#define SCENE_LIGHT_SET_FIELDS 21
static const int32_t scene_light_sets[] = {
	1, -21065, -59006, 19223, 31, 31, 31,   0, -6718, -20119, 62008, 31, 0, 0,   0, 0, 0, 0, 0, 0, 0,
	1, -60219, -23895, 9883, 20, 8, 4,   1, 54408, -10941, 34858, 4, 20, 8,   1, -52047, -38511, -10146, 8, 4, 20,
	1, -46283, -30390, -35062, 31, 31, 31,   1, -38661, 50739, -15029, 31, 31, 31,   0, 44806, -12958, 46038, 9, 9, 9,
	0, -21065, -59006, 19223, 31, 31, 31,   0, -6718, -20119, 62008, 31, 0, 0,   0, 44806, -12958, 46038, 9, 9, 9,
	1, 0, 0, -65536, 24, 16, 8,   0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0,
};

// The faces, one mesh of one quad each, drawn in this order: its render_flags_set (mic3d/types.h: 1 lighting by
// vertex, 4 flat lighting, 8 the depth cue), its rotation and light set, its centre (the world matrix's
// translation), half its side, its CMDCOLR, CMDPMOD and shading slot, and its normal (polygon_normals; the
// vertices' normals are the same). Each is a square about its centre in its own x-y plane, turned by its rotation,
// sort type 3 (the centre), both sides drawn, untextured, CMDCTRL SCENE_FACE_CTRL; the centres put them apart on
// the screen.
//
// Rows 0-14, flat lighting: a grid of 5 x 3 at 100 units, every rotation and light set 0 to 3, channels at 0 and 31
// so the sum is kept at both ends, three with lighting by vertex on too, which flat lighting turns off; row 12 is a
// palette code (bit 15 clear), which no light changes, and row 13 is lit by set 3, no light on.
// Rows 15-23, the depth cue: unlit, one row of the screen from 50 units, before the cue's near distance, to 600,
// past its far one; rows 17 and 21 shaded by a table of the mesh's own, which the level replaces.
// Rows 24-26, both: lit flat by set 4 and depth cued, before, inside and past the cue's distances.
#define SCENE_FACE_FIELDS 13
#define SCENE_FACE_FLAGS 0
#define SCENE_FACE_ROTATION 1
#define SCENE_FACE_LIGHTS 2
#define SCENE_FACE_X 3
#define SCENE_FACE_Y 4
#define SCENE_FACE_Z 5
#define SCENE_FACE_HALF 6
#define SCENE_FACE_COLR 7
#define SCENE_FACE_PMOD 8
#define SCENE_FACE_SHADING 9
#define SCENE_FACE_NX 10
#define SCENE_FACE_NY 11
#define SCENE_FACE_NZ 12
static const int32_t scene_faces[] = {
	4, 1, 0, -60, -40, -100, 4, 0xD18A, 0x00E8, 0, -27884, 7167, -58873,
	5, 2, 1, -30, -40, -100, 4, 0xFFFF, 0x00E8, 0, -32302, 55092, -14713,
	4, 3, 2, 0, -40, -100, 4, 0x8000, 0x00E8, 0, -13478, 54590, 33664,
	4, 0, 0, 30, -40, -100, 4, 0xC210, 0x00E8, 0, -49556, 33191, 27159,
	5, 1, 1, 60, -40, -100, 4, 0xA783, 0x00E8, 0, 63005, -14733, 10407,
	4, 2, 2, -60, -20, -100, 4, 0xF839, 0x00E8, 0, -18518, 56559, 27443,
	4, 3, 0, -30, -20, -100, 4, 0x968C, 0x00E8, 0, 40861, 36632, -35825,
	4, 1, 1, 0, -20, -100, 4, 0xBC5E, 0x00E8, 0, -34490, -49617, 25368,
	5, 2, 2, 30, -20, -100, 4, 0xE4E7, 0x00E8, 0, 923, 45723, 46942,
	4, 3, 0, 60, -20, -100, 4, 0x8B34, 0x00E8, 0, -63298, 16705, 3053,
	4, 0, 1, -60, 0, -100, 4, 0xFDE1, 0x00E8, 0, 54343, 5350, -36238,
	4, 2, 2, -30, 0, -100, 4, 0xB932, 0x00E8, 0, -60593, -12492, 21620,
	4, 3, 1, 0, 0, -100, 4, 0x0123, 0x00E8, 0, 36045, -54076, 8458,
	4, 1, 3, 30, 0, -100, 4, 0x92D6, 0x00E8, 0, 9642, -34662, -54777,
	4, 2, 2, 60, 0, -100, 4, 0xCBC5, 0x00E8, 0, 18985, -51951, -35152,
	8, 0, 3, 43, 12, -50, 2, 0x8401, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, 65, 25, -100, 2, 0x8402, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, 61, 35, -140, 3, 0x8403, 0x00EC, 3, 0, 0, 65536,
	8, 0, 3, 43, 50, -200, 5, 0x8404, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, 0, 65, -260, 6, 0x8405, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, -73, 82, -330, 8, 0x8406, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, -175, 100, -400, 10, 0x8407, 0x00EC, 3, 0, 0, 65536,
	8, 0, 3, -329, 125, -500, 12, 0x8408, 0x00E8, 0, 0, 0, 65536,
	8, 0, 3, -525, 150, -600, 15, 0x8409, 0x00E8, 0, 0, 0, 65536,
	12, 0, 4, 50, 37, -80, 2, 0xA9CC, 0x00E8, 0, -13478, 54590, 33664,
	12, 0, 4, 0, 117, -250, 6, 0xA1CF, 0x00E8, 0, 923, 45723, 46942,
	12, 0, 4, -282, 210, -450, 11, 0x99D2, 0x00E8, 0, -12099, 12910, 63102,
};
#define SCENE_FACE_CTRL 0x1004
#define SCENE_FACE_SORT 3
#define SCENE_FACE_PLANE 1

// The floor, cut by the near plane (#112, a face's quads each sorted by its own depth): a square in the x-z plane at y
// SCENE_FLOOR_Y, from z SCENE_FLOOR_NEAR_Z (behind the eye) to SCENE_FLOOR_FAR_Z, x within SCENE_FLOOR_HALF, lit flat
// by set 4 and depth cued, CMDCOLR SCENE_FLOOR_COLR, CMDPMOD SCENE_FLOOR_PMOD, normal straight up (-y). Every corner is
// nearer than the cue's near distance, so each quad takes level 0. Its quads are the commands whose middle is below
// SCENE_FLOOR_SCREEN_Y dots (the far edge is at 160 x 8 / 14 = 91 dots, every other face above 85).
#define SCENE_FLOOR_Y 8
#define SCENE_FLOOR_NEAR_Z 2
#define SCENE_FLOOR_FAR_Z -14
#define SCENE_FLOOR_HALF 3
#define SCENE_FLOOR_COLR 0xE29C
#define SCENE_FLOOR_PMOD 0x00E8
#define SCENE_FLOOR_SCREEN_Y 88

#define SCENE_BACK_COLOR 0x8000

#endif /* !FACE_SHADE_H */
