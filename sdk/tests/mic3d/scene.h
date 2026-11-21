/**
 *    Name:         scene.h
 *    Description:  libmic3d's test scene (#109): six meshes, a camera and the three frames the test checks.
 *                  main.c draws it with libmic3d; mic3d.py reads this file, and only this file, to work out
 *                  in floating point the command list libmic3d must leave in VDP1 VRAM at each frame.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is layer2d's (sdk/tests/layer2d/scene.h), so the same reader takes it: each value is one
 *    "#define SCENE_<NAME> <integer>" line, and each table one "static const <type> scene_<name>[] = { ... };"
 *    of integer literals. Lengths are whole units of libmic3d's world (fix16 1.0), angles are angle_t
 *    (65536 a turn, gamemath/angle.h), addresses are offsets inside VDP1 VRAM.
 */

#ifndef SCENE_H
#define SCENE_H

#include <stdint.h>

// The projection. 90 degrees is the one field of view where libmic3d's view distance,
// (SCREEN_WIDTH / 2) * tan(fov / 2) (math3d.c, math3d_view_distance_calc), is the textbook
// (SCREEN_WIDTH / 2) / tan(fov / 2): both are 176.
//? At any other angle the two part: libmic3d's grows with the angle, so a wider field of view draws
//? the scene bigger. Kept at 90 here so the test does not take a side; the formula is its own issue.
#define SCENE_FOV_ANGLE 0x4000
// The near level: libmic3d's default (render.c, __render_init), near = view distance / 2^(level + 1).
#define SCENE_NEAR_LEVEL 7
// The far level: far = view distance * 2^level, so 352 at level 1.
#define SCENE_FAR_LEVEL 1
// The sort lists: render_sort_depth_set takes a power of two; a face's depth goes into 0..COUNT-1.
#define SCENE_SORT_LIST_COUNT 32

// The camera: camera_lookat then camera_moveto, so the view is the textbook look-at matrix. It looks at
// the origin from above and in front; the target is a point on that line, 111.8 from the camera.
//? The target is not the origin because camera_lookat normalizes position - target with
//? fix16_vec3_normalize, whose squared length overflows fix16 (32767) from a length of 181 on: with the
//? origin as target (223.6 away) the forward row came out 1.7 long and every x on the screen 0.59 of the
//? projection's, the y right (htmlsaturn, 21-11-2026). The issue is still to be opened.
// libmic3d's screen has -Y up (render.c negates y), so the up vector is (0, -1, 0).
#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 100
#define SCENE_CAMERA_Z 200
#define SCENE_TARGET_X 0
#define SCENE_TARGET_Y 50
#define SCENE_TARGET_Z 100
#define SCENE_UP_X 0
#define SCENE_UP_Y -1
#define SCENE_UP_Z 0

// The texture of the textured mesh: 8x8 RGB words, at the start of Janus's default texture partition
// (vdp1/vram.h: 2048 command tables of 0x20 bytes before it).
#define SCENE_TEXTURE_VRAM 0x10000
#define SCENE_TEXTURE_WIDTH 8
#define SCENE_TEXTURE_HEIGHT 8
// The Gouraud tables, four RGB words each, at Janus's default Gouraud partition (vdp1/vram.h: after
// the command tables and the 0x6BFE0 bytes of textures). gst_set takes this base.
#define SCENE_GST_VRAM 0x7BFE0
#define SCENE_GST_COUNT 2

// The frames the test checks, one disc each (CMakeLists.txt): the program turns the meshes from frame 0
// to the frame its disc names, one step a frame, then holds it.
static const uint16_t scene_frames[] = { 0, 18, 68 };

// The meshes, one row each: first point and point count in scene_points, first polygon and polygon count
// in scene_polygons, the world translation, the tilt about X and the turn about Y a frame. The world
// matrix is the rotation Rx(tilt) * Ry(turn * frame) (fix16_mat33_x_rotate then _y_rotate on the
// identity, each a product on the right) and the translation.
#define SCENE_MESH_FIELDS 9
#define SCENE_MESH_COUNT 6
static const int16_t scene_meshes[] = {
	// cube: untextured, one colour a face, sorted by centre; the camera above it sees the top and two
	// sides, so three faces go to the back face cull every frame
	0, 8, 0, 6, 0, 0, 0, 0, 0x0180,
	// textured quad: a distorted sprite on both sides (PLANE_TYPE_DOUBLE), sorted by its nearest corner
	8, 4, 6, 1, -110, 0, -40, 0, 0x0200,
	// Gouraud floor: two quads sharing an edge, sorted by their farthest corner
	12, 6, 7, 2, 110, -40, 0, 0, 0x0080,
	// past the far level: 500 from the camera, farther than far (352), and inside the field of view
	18, 4, 9, 1, 0, 0, -300, 0, 0,
	// off screen: every corner past one side, so the off screen cull takes it
	22, 4, 10, 1, 420, 0, 0, 0, 0,
	// across the screen's side: corner A off screen, the others on it, so libmic3d turns it around
	26, 4, 11, 1, -150, 60, 60, 0, 0,
};

// The points, x y z in each mesh's own space.
static const int16_t scene_points[] = {
	// cube: 0-3 the face at z = +40, 4-7 the face at z = -40
	-40, 40, 40,   40, 40, 40,   40, -40, 40,   -40, -40, 40,
	-40, 40, -40,  40, 40, -40,  40, -40, -40,  -40, -40, -40,
	// textured quad
	-25, 25, 0,  25, 25, 0,  25, -25, 0,  -25, -25, 0,
	// Gouraud floor: 0-2 at z = -20, 3-5 at z = +20
	-40, 0, -20,  0, 0, -20,  40, 0, -20,
	-40, 0, 20,   0, 0, 20,   40, 0, 20,
	// past the far level
	-60, 60, 0,  60, 60, 0,  60, -60, 0,  -60, -60, 0,
	// off screen
	-30, 30, 0,  30, 30, 0,  30, -30, 0,  -30, -30, 0,
	// across the screen's side
	-40, 30, 0,  40, 30, 0,  40, -30, 0,  -40, -30, 0,
};

// The polygons, one row each: the four corners (indices into the mesh's own points), then libmic3d's
// flags (sort type: 0 BFR, 1 MIN, 2 MAX, 3 CENTER; plane type: 0 single, 1 double; textured: 0 or 1),
// then the attribute: CMDCTRL, CMDPMOD and CMDCOLR as the command table takes them, the texture slot
// and the Gouraud slot. Each face is wound the way libmic3d keeps a face that looks at the camera
// (render.c _pipeline_backface_cull_test): A, B, C, D counter-clockwise seen from outside its mesh in a
// world whose up is -Y (libmic3d negates Y on the screen: "-Y up").
//   CMDCTRL (VDP1 User's Manual, command table): JP bits 14-12 = 1, jump assign, the link libmic3d's
//   sort writes; Comm bits 3-0 = 4 polygon, 2 distorted sprite.
//   CMDPMOD: ECD bit 7 = 1 and SPD bit 6 = 1 (no end codes, no transparent pixels), colour mode bits 5-3
//   = 5 (RGB), colour calculation bits 2-0 = 0 replace or 4 Gouraud.
//   CMDCOLR: an RGB1555 word with bit 15 set for the untextured faces; 0 for the textured one, whose
//   colours come from the texture in colour mode 5.
#define SCENE_POLYGON_FIELDS 12
static const uint16_t scene_polygons[] = {
	// cube: front (z+), back (z-), top (y+), bottom (y-), right (x+), left (x-)
	0, 3, 2, 1,  3, 0, 0,  0x1004, 0x00E8, 0x801F, 0, 0,
	5, 6, 7, 4,  3, 0, 0,  0x1004, 0x00E8, 0x83E0, 0, 0,
	4, 0, 1, 5,  3, 0, 0,  0x1004, 0x00E8, 0xFC00, 0, 0,
	3, 7, 6, 2,  3, 0, 0,  0x1004, 0x00E8, 0x83FF, 0, 0,
	1, 2, 6, 5,  3, 0, 0,  0x1004, 0x00E8, 0xFC1F, 0, 0,
	4, 7, 3, 0,  3, 0, 0,  0x1004, 0x00E8, 0xFFE0, 0, 0,
	// textured quad
	0, 3, 2, 1,  1, 1, 1,  0x1002, 0x00E8, 0x0000, 0, 0,
	// Gouraud floor: Gouraud slots 0 and 1
	0, 3, 4, 1,  2, 0, 0,  0x1004, 0x00EC, 0xC210, 0, 0,
	1, 4, 5, 2,  2, 0, 0,  0x1004, 0x00EC, 0xC210, 0, 1,
	// past the far level
	0, 3, 2, 1,  3, 0, 0,  0x1004, 0x00E8, 0x9CE7, 0, 0,
	// off screen
	0, 3, 2, 1,  3, 0, 0,  0x1004, 0x00E8, 0xFFFF, 0, 0,
	// across the screen's side
	0, 3, 2, 1,  3, 0, 0,  0x1004, 0x00E8, 0xC210, 0, 0,
};

// The texture: 8x8 RGB1555 words, bit 15 set on every one, a checkerboard of 2x2 squares in two colours.
static const uint16_t scene_texture[] = {
	0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0,
	0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0,
	0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F,
	0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F,
	0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0,
	0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0,
	0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F,
	0xFFE0, 0xFFE0, 0x801F, 0x801F, 0xFFE0, 0xFFE0, 0x801F, 0x801F,
};

// The Gouraud tables: the colour offset at corners A, B, C and D (VDP1 User's Manual, Gouraud shading
// table: 5 bits a channel, 0x10 adds nothing).
static const uint16_t scene_gouraud[] = {
	0xC618, 0xC210, 0xBDEF, 0xC210,
	0xC210, 0xBDEF, 0xC618, 0xC210,
};

#endif /* !SCENE_H */
