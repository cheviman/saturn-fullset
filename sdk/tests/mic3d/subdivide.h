/**
 *    Name:         subdivide.h
 *    Description:  The scene of libmic3d's subdivision test (#147): a floor under the camera, three quads near
 *                  it and three past them, textured, shaded and plain, drawn by subdivide.c whole or as pieces
 *                  with their own parts of the character, one disc for each row of scene_subdivide_cases.
 *                  subdivide.py reads this file, and only this file, to work out the command list and how far
 *                  the picture is from the perspective-correct one.
 *                  Its pieces' limit cases (#375) set slot 0's columns of pieces by hand, or have them made, past
 *                  what libmic3d draws and, the control, at the most it does. In the discs of
 *                  scene_subdivide_auto_cases libmic3d picks the pieces (#959).
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.3.0: scene_subdivide_auto_cases, #959);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is scene.h's, so chipcheck.py's reader takes it, and so are the camera, the projection and the
 *    units.
 */

#ifndef SUBDIVIDE_H
#define SUBDIVIDE_H

#include <stdint.h>

#define SCENE_FOV_ANGLE 0x4000
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 1
// Half of scene.h's lists, 23.4 units each, so the whole floor, at most 17 from the eye, is in the first: the
// order the pieces come out in hangs on no depth at a list's edge.
#define SCENE_SORT_LIST_COUNT 16

#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 100
#define SCENE_CAMERA_Z 200
#define SCENE_TARGET_X 0
#define SCENE_TARGET_Y 0
#define SCENE_TARGET_Z 0
#define SCENE_UP_X 0
#define SCENE_UP_Y -1
#define SCENE_UP_Z 0

// The characters, RGB words from the start of Janus's default texture partition (vdp1/vram.h). Slot 0's is 32x32,
// each texel's colour its place: red its x, green its y, blue SCENE_PLACE_BLUE, which nothing else on the screen
// has, so the frame says which texel each pixel shows. Slot 1's, 8x8 and one colour, has no pieces. The pieces
// of slot 0's go after them when they need room.
#define SCENE_TEXTURE_VRAM 0x10000
#define SCENE_TEXTURE_WIDTH 32
#define SCENE_TEXTURE_HEIGHT 32
#define SCENE_PLACE_BLUE 8
#define SCENE_PLAIN_VRAM 0x10800
#define SCENE_PLAIN_WIDTH 8
#define SCENE_PLAIN_HEIGHT 8
#define SCENE_PLAIN_COLOR 0xE000
#define SCENE_PIECES_VRAM 0x10900
#define SCENE_TEXTURE_SLOT_PIECES 0
#define SCENE_TEXTURE_SLOT_PLAIN 1
// A colour no face has.
#define SCENE_BACK_COLOR 0xC000

// The program's Gouraud table, its four entries different, and after it libmic3d's own tables (light_gst_set),
// filled with SCENE_LIGHT_GST_FILL first: a lit or Gouraud piece takes one for each quad of it.
#define SCENE_GST_VRAM 0x7BFE0
#define SCENE_GST_COUNT 1
#define SCENE_LIGHT_GST_VRAM 0x7BFE8
#define SCENE_LIGHT_GST_COUNT 160
#define SCENE_LIGHT_GST_FILL 0x5A5A
static const uint16_t scene_gouraud[] = {
	0x801F, 0xA908, 0xC210, 0xFFE4,
};

// One light, for the lit disc: the way it travels as a unit fix16 vector (scene.h's), and its colour, white.
static const int32_t scene_light_dir[] = {
	0, 39322, -52429,
};
#define SCENE_LIGHT_COLOR 0xFFFF

// The floor's turn about Y, the near floor's of scene.h at its frame: 25.3 degrees, so depth changes along both
// sides of every quad.
#define SCENE_FLOOR_TURN 0x1200

// The floor's points, x y z in its own space: four a row, the farthest row first, 2 below the camera at the
// cases' y 98.
#define SCENE_POINT_FIELDS 3
static const int16_t scene_points[] = {
	-5, 0, -9,  -2, 0, -9,  2, 0, -9,  5, 0, -9,
	-5, 0, -3,  -2, 0, -3,  2, 0, -3,  5, 0, -3,
	-5, 0, 3,   -2, 0, 3,   2, 0, 3,   5, 0, 3,
};
// The normals, scene.h's near floor's: the farther rows turned to the light, the nearest away from it.
static const int32_t scene_normals[] = {
	0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,
	0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,
	0, 65536, 0,  0, 65536, 0,  0, 65536, 0,  0, 65536, 0,
};

// The quads, scene.h's scene_polygons's columns: the four corners, libmic3d's sort type, plane type and
// textured, CMDCTRL, CMDPMOD, CMDCOLR, the texture slot and the Gouraud slot. The character's x goes from the
// far side of each quad to its near one. Left to right:
#define SCENE_POLYGON_FIELDS 12
static const uint16_t scene_polygons[] = {
	// near the camera: with its own control flipping the character both ways (Dir 3, so its pieces come from the
	// other end), with Gouraud shading, and as it is, the quad near_texture.py measures
	4, 8, 9, 5,    1, 0, 1,  0x1032, 0x00E8, 0x0000, 0, 0,
	5, 9, 10, 6,   1, 0, 1,  0x1002, 0x00EC, 0x0000, 0, 0,
	6, 10, 11, 7,  1, 0, 1,  0x1002, 0x00E8, 0x0000, 0, 0,
	// past them: one whose texture has no pieces, one with no texture, and one with the character of the near
	// ones, flipped from left to right and not upside down (Dir 1)
	0, 4, 5, 1,    1, 0, 1,  0x1002, 0x00E8, 0x0000, 1, 0,
	1, 5, 6, 2,    3, 0, 0,  0x1004, 0x00E8, 0xA9BF, 0, 0,
	2, 6, 7, 3,    1, 0, 1,  0x1012, 0x00E8, 0x0000, 0, 0,
};

// The discs (CMakeLists.txt, MIC3D_SUBDIVIDE_CASE), one row each: the floor's x, y and z, 1 to light it, the
// columns and rows of slot 0's pieces, the distance render_subdivide_set is handed in whole units
// (SCENE_SUBDIVIDE_ALWAYS, -1, for RENDER_SUBDIVIDE_ALWAYS), the scale of the orthographic camera as a raw fix16
// (0 for the perspective one), and how many of the six quads are drawn as pieces, which subdivide.py checks the
// projection agrees with. The near plane is 0.69 in front of the eye, as scene.h's. Each quad's nearest corner at
// z 194 is, left to right, 1.92, 3.07 and 4.60 in front of the eye for the near ones and 6.77, 7.92 and 9.45 for
// the others (subdivide.py prints them).
#define SCENE_SUBDIVIDE_ALWAYS -1
#define SCENE_SUBDIVIDE_CASE_FIELDS 9
static const int32_t scene_subdivide_cases[] = {
	// across the near plane: whole, the control, then 4x4, 4x2 and, with no more VRAM, 1x4
	0, 98, 197,   0,  4, 4,  0,   0,       0,
	0, 98, 197,   0,  4, 4,  -1,  0,       4,
	0, 98, 197,   0,  4, 2,  -1,  0,       4,
	0, 98, 197,   0,  1, 4,  -1,  0,       4,
	// more of it behind the eye: 4x4, then 2x2 lit
	1, 98, 201,   0,  4, 4,  -1,  0,       4,
	1, 98, 201,   1,  2, 2,  -1,  0,       4,
	// entirely in front: 4x4 all of it, only what is nearer than 4, and, the control, nearer than 1, which none
	// is: the same list and the same frame as with a distance of 0
	0, 98, 194,   0,  4, 4,  -1,  0,       4,
	0, 98, 194,   0,  4, 4,  4,   0,       2,
	0, 98, 194,   0,  4, 4,  1,   0,       0,
	0, 98, 194,   0,  4, 4,  0,   0,       0,
	// in front, with corners past the VDP1's coordinates (#142)
	-3, 98, 195,  0,  4, 4,  -1,  0,       4,
	// the orthographic camera, the floor across the near plane (#145)
	0, 99, 198,   0,  4, 4,  -1,  163840,  4,
};

// The discs whose pieces libmic3d picks (#959, CMakeLists.txt, MIC3D_SUBDIVIDE_AUTO_CASE), one row each: the floor's x,
// y and z, 1 to light it, the dots a texture may slide (SCENE_AUTO_NEVER for RENDER_SUBDIVIDE_NEVER), the copies of
// slot 0's character there is room for at SCENE_PIECES_VRAM, the distance of the program's own 4 by 4 pieces of slot 0 in
// whole units (0 for none, and then libmic3d has no distance), and how many quads are drawn as pieces. The slide of the
// right quad of the back row is 7.46 dots with the floor at z 197 (subdivide.py prints them all): just over 7 and just
// under 8.
#define SCENE_AUTO_NEVER -1
#define SCENE_SUBDIVIDE_AUTO_CASE_FIELDS 8
static const int32_t scene_subdivide_auto_cases[] = {
	// across the near plane, with room for every copy
	0, 98, 197,   0,  8,   4,  0,  4,
	0, 98, 197,   0,  7,   4,  0,  5,
	// in front, with room for one copy, the 4 columns', and the quad that takes 2 whole; and no region, so rows alone
	0, 98, 194,   0,  8,   1,  0,  2,
	0, 98, 197,   0,  8,   0,  0,  4,
	// the same in front with room, and more of it behind the eye and lit
	0, 98, 194,   0,  8,   4,  0,  3,
	1, 98, 201,   1,  8,   4,  0,  5,
	// the program's own pieces stay as in case 7 of the others
	0, 98, 194,   0,  8,   4,  4,  2,
	// far: nothing is cut, the quads asked one by one, or with a limit that leaves out the whole mesh by its sphere,
	// and the list is the one of never, the control
	0, 60, 150,   0,  8,   4,  0,  0,
	0, 60, 150,   0,  32,  4,  0,  0,
	0, 60, 150,   0,  -1,  4,  0,  0,
};

// The pieces' limit discs (#375, CMakeLists.txt, MIC3D_PIECES_LIMIT_CASE) draw the floor of row
// SCENE_PIECES_LIMIT_FLOOR of scene_subdivide_cases, every textured quad of slot 0 as pieces, one row each: the
// columns slot 0 is given, one row of pieces, and whether the program fills texture_pieces_t by hand
// (SCENE_PIECES_BY_HAND) or has tlist_pieces_make do it (SCENE_PIECES_MADE). Filled by hand every piece is slot 1's
// character, 0 bytes apart: 32 dots have no 8 columns of whole characters. libmic3d holds TEXTURE_PIECES_COLUMNS_MAX
// (mic3d/types.h) columns a row of pieces, SCENE_PIECES_COLUMNS_MAX here, and must stop on an assert that names it
// past that; at it, every piece is drawn.
#define SCENE_PIECES_LIMIT_FLOOR 6
#define SCENE_PIECES_COLUMNS_MAX 8
#define SCENE_PIECES_MADE 0
#define SCENE_PIECES_BY_HAND 1
#define SCENE_PIECES_LIMIT_CASE_FIELDS 2
static const uint16_t scene_pieces_limit_cases[] = {
	9, 1,
	255, 1,
	9, 0,
	8, 1,
};

#endif /* !SUBDIVIDE_H */
