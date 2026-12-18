/**
 *    Name:         scene.h
 *    Description:  libmic3d's test scene (#109): six meshes, a camera and the three frames the test checks;
 *                  main.c draws it with libmic3d; mic3d.py reads this file, and only this file, to work out
 *                  in floating point the command list libmic3d must leave in VDP1 VRAM at each frame,
 *                  and with its lights (#110) the Gouraud tables; and the near floor (#112), a seventh mesh
 *                  the near discs push through the near plane, and (#142) put in front past the VDP1's
 *                  coordinates; the pool discs (#144) light it with a pool of
 *                  Gouraud tables of their row's size, or (#148) with no light_gst_set call at all; the
 *                  field of view discs (#137) draw it at angles other than 90 degrees; the turn discs (#143)
 *                  add an unlit Gouraud face of four colours that libmic3d turns, or (the controls) does not;
 *                  the orthographic discs (#145) draw the near floor alone with the orthographic camera,
 *                  across the near plane; the command discs (#312) insert a Gouraud polygon of the
 *                  program's own with render_cmdt_insert, which turns it, or (the controls) does not; the mode
 *                  discs (#111) draw the scene and the near floor, or the floor with the orthographic camera, in
 *                  every display mode.
 *    Version:      0.10.0
 *    Created:      21-11-2026
 *    Modified:     30-11-2026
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

// The projection. libmic3d's view distance is (width / 2) / tan(fov / 2), the width the screen's in dots of the
// shape they have at 320 and 352 (#111): 352 in every disc but the mode discs (math3d.c,
// math3d_view_distance_calc, #137): 176 at 90 degrees, the one angle where the formula it had before,
// times the tangent, gave the same. Every disc but the field of view discs (scene_fov_cases) draws at
// 90, so they are the control of #137: their lists came out byte for byte as they were before it.
#define SCENE_FOV_ANGLE 0x4000
// The near level: libmic3d's default (render.c, __render_init), near = view distance / 2^(level + 1).
#define SCENE_NEAR_LEVEL 7
// The far level: far = view distance * 2^level, so 352 at level 1.
#define SCENE_FAR_LEVEL 1
// The sort lists: render_sort_depth_set takes a power of two; a face's depth goes into 0..COUNT-1.
#define SCENE_SORT_LIST_COUNT 32

// The camera: camera_lookat then camera_moveto, so the view is the textbook look-at matrix. It looks at
// the origin from above and in front, 223.6 away. Until #136 the target was a point on that line 111.8 from
// the camera, since fix16_vec3_normalize was wrong from a length of 181 on: with the origin the forward row
// came out 1.7 long and every x on the screen 0.59 of the projection's (htmlsaturn, 21-11-2026).
// libmic3d's screen has -Y up (render.c negates y), so the up vector is (0, -1, 0).
#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 100
#define SCENE_CAMERA_Z 200
#define SCENE_TARGET_X 0
#define SCENE_TARGET_Y 0
#define SCENE_TARGET_Z 0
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
	// the near floor (#112), drawn only by the near discs: three quads 2 below the camera, turned 25
	// degrees at the near frame, its z the near case's (scene_near_cases)
	30, 8, 12, 3, 0, 98, 0, 0, 0x0100,
	// the turn face (#143), drawn only by the turn discs: one unlit Gouraud quad, its translation the turn
	// case's (scene_turn_cases)
	38, 4, 15, 1, 0, 0, 60, 0, 0,
};

// The near discs (#112, CMakeLists.txt, MIC3D_NEAR_CASE) draw the scene and the near floor, row
// SCENE_NEAR_MESH of scene_meshes, after the SCENE_MESH_COUNT rows every disc draws. The camera looks down
// at it from 2 above, and the near plane is 176 / 256 = 0.69 in front of the eye (SCENE_NEAR_LEVEL), so
// moving the floor along z pushes its quads through the plane, a corner at a time; the plane cuts the
// floor 484 pixels below the centre, off screen and inside the VDP1's -1024..1023, and the outer quads
// reach past 1023 to the sides, where the guard planes cut them too. One row a disc: the floor's z, then
// the row of scene_light_cases that lights it, -1 (SCENE_NEAR_UNLIT) for none, then the floor's x, which
// takes the place of its row's MESH_TX. Corners before the plane, quads left to right (untextured,
// Gouraud, textured), and corners left after the near plane and the guard planes (projection.py):
//   z 197: 2 1 0 behind, 5 5 4 left (the textured one whole);
//   z 199: 2 2 1 behind, 5 4 6 left, the untextured one's first quad off screen; lit too, by light case 0;
//   z 201: 3 2 2 behind, 4 4 5 left.
// At 194 every corner is in front (the control: the floor comes out as it did before #112); at 206
// every corner is behind (the control: all three culled).
// The last row (#142) is the floor entirely in front, at z 195, moved 3 to the left: its nearest
// corner, 1.03 in front of the eye and 6.2 to its left, projects at x = -1067, past the VDP1's -1024
// with every corner in front of the near plane, so the guard plane x >= -k w cuts the untextured quad,
// its other corners on the screen's left, into five corners, two quads; the Gouraud and textured quads
// are inside -1024..1023 and come out whole.
#define SCENE_NEAR_MESH 6
#define SCENE_NEAR_FRAME_INDEX 1
#define SCENE_NEAR_UNLIT -1
#define SCENE_NEAR_CASE_FIELDS 3
static const int16_t scene_near_cases[] = {
	197, -1, 0,
	199, -1, 0,
	201, -1, 0,
	199, 0, 0,
	194, -1, 0,
	206, -1, 0,
	195, -1, -3,
};

// The turn discs (#143, CMakeLists.txt, MIC3D_TURN_CASE) draw the scene and the turn face, row
// SCENE_TURN_MESH of scene_meshes, after the SCENE_MESH_COUNT rows every disc draws, unlit. The face is a
// Gouraud polygon whose table, scene_turn_gouraud, gives each corner a colour of its own; when its corner A
// is off the screen libmic3d turns it (render.c _pipeline_polygon_orient: A-B and D-C swapped when A is past
// a side, A-D and B-C when past the top or the bottom), and the VDP1 gives table entry N to the vertex it
// is handed as N (VDP1 User's Manual ST-013-R3, §8.2, page 141, Table 8.2), so a turned face whose table is
// not turned with it shows each colour at another corner. One row a disc: the face's x, y and z, then how
// libmic3d turns it, SCENE_TURN_LR (1) and SCENE_TURN_TB (2) or'ed, which mic3d.py checks the projection
// agrees with. Screen points from projection.py, A B C D as the model gives them:
//   (-110, 0, 60): A (-245, -52) past the left side, the others on the screen: turned A-B, D-C;
//   (0, 55, 60): A (-126, -141) past the top, the others on the screen: turned A-D, B-C;
//   (-110, 55, 60): A (-299, -141) past the left side and the top, the others on the screen: both;
// then the two controls, which libmic3d does not turn: (0, -30, 60) the face whole on the screen, its
// pre-clipping off; (120, -30, 60) corner D (194, 15) past the right side and A on the screen, so libmic3d
// calls its orientation and it turns nothing. z 60 puts the face nearer than the cube and the floors it
// covers, so the VDP1 draws it after them; mic3d.py keeps each corner's region clear of every face drawn
// after it (the mesh across the screen's side, in some rows).
#define SCENE_TURN_MESH 7
#define SCENE_TURN_FRAME_INDEX 1
#define SCENE_TURN_LR 1
#define SCENE_TURN_TB 2
#define SCENE_TURN_CASE_FIELDS 4
static const int16_t scene_turn_cases[] = {
	-110, 0, 60, 1,
	0, 55, 60, 2,
	-110, 55, 60, 3,
	0, -30, 60, 0,
	120, -30, 60, 0,
};
// The turn face's Gouraud table, its slot in the Gouraud partition (gst_set's base) right after libmic3d's
// own tables (SCENE_LIGHT_GST_VRAM + SCENE_LIGHT_GST_COUNT tables), so it never sits where libmic3d writes;
// only the turn discs and the command discs (#312) put it. The colours on CMDCOLR 0xC210 (16 a channel, where
// an entry adds itself less 16): red at A, green at B, blue at C, white at D, every two of them 31 apart in a
// channel.
#define SCENE_TURN_GST_SLOT 26
static const uint16_t scene_turn_gouraud[] = {
	0x801F, 0x83E0, 0xFC00, 0xFFFF,
};

// The command discs (#312, CMakeLists.txt, MIC3D_CMDT_CASE) draw the scene, unlit, at the turn discs' frame
// (SCENE_TURN_FRAME_INDEX), then insert a command table of the program's own with render_cmdt_insert: a
// Gouraud polygon whose table is the turn face's, scene_turn_gouraud at SCENE_TURN_GST_SLOT (red at A, green at
// B, blue at C, white at D), its corners given on the screen in libmic3d's local coordinates (0, 0 at the
// screen's centre, x -176..176, y -112..112, -Y up). When its corner A is off the screen render_cmdt_insert
// turns it as _pipeline_polygon_orient turns a face (A-B and D-C swapped when A is past a side, A-D and B-C
// when past the top or the bottom), and the VDP1 gives table entry N to the vertex it is handed as N (VDP1
// User's Manual ST-013-R3, §8.2, page 141, Table 8.2), so a turned command whose table is not turned with it
// shows each colour at another corner. One row a disc: the corners A, B, C and D, x then y, then how
// render_cmdt_insert turns it, SCENE_TURN_LR and SCENE_TURN_TB or'ed, which mic3d.py checks its own reading of
// the corners against:
//   A (-200, -60) past the left side, the others on the screen: turned A-B, D-C;
//   A (-40, -130) past the top: turned A-D, B-C;
//   A (-200, -130) past the left side and the top: both;
// then the two controls, which render_cmdt_insert does not turn: every corner on the screen, its
// pre-clipping off; corner D (-50, 130) past the bottom and A on the screen, so it reads A's flags and turns
// nothing. Every quad is convex, A B C D clockwise on the screen. The command is the program's: a polygon
// (CMDCTRL 0x0004, its jump mode left to libmic3d), CMDPMOD and CMDCOLR the turn face's, CMDSRCA and
// CMDSIZE 0. Its depth, a view-space z as render_cmdt_insert takes it (negative in front), puts it in sort list
// 1 ((20 - 0.69) / (352 - 0.69) * 31 = 1.70), nearer than every face of the scene, so the VDP1 draws it last.
#define SCENE_CMDT_CTRL 0x0004
#define SCENE_CMDT_PMOD 0x00EC
#define SCENE_CMDT_COLR 0xC210
#define SCENE_CMDT_DEPTH_Z -20
#define SCENE_CMDT_CASE_FIELDS 9
static const int16_t scene_cmdt_cases[] = {
	-200, -60,   -60, -70,   -70, 20,    -150, 30,   1,
	-40, -130,   80, -95,    70, -20,    -30, -30,   2,
	-200, -130,  -60, -95,   -70, -20,   -150, -30,  3,
	-80, -70,    60, -50,    50, 40,     -60, 30,    0,
	-40, -60,    90, -50,    80, 60,     -50, 130,   0,
};

// The orthographic discs (#145, CMakeLists.txt, MIC3D_ORTHO_CASE) draw the near floor alone, row
// SCENE_NEAR_MESH of scene_meshes, with the orthographic camera (camera_type_set, render_orthographic_set),
// lighting off, at scene_frames[SCENE_NEAR_FRAME_INDEX]; the near plane is the perspective's, 0.69 in front
// of the eye (render_near_level_set takes it from the view distance). The camera projects a point to s x,
// -s y, with s = FIX16(352 * 352 / 224.0f) / scale = 553.14 / scale, and divides by nothing, so a corner
// before the near plane has a screen point all the same and the guard planes are |x|, |y| <= 1022 / s.
// The floor alone: at a scale where its 10 units reach past the VDP1's -1024..1023, the scene's meshes,
// 80 units across, would be tens of thousands of pixels, every face of them cut and none of them a cull.
// One row a disc: the scale, as the raw fix16 the program hands render_orthographic_set, then the floor's
// z, y and x in place of its row's MESH_TZ, MESH_TY and MESH_TX. y 99 puts the floor 1 below the eye, so
// the near plane cuts it 171 pixels above the screen's centre, just over its top, and the rest of it
// crosses the screen; x 3 puts the untextured quad across the screen's centre. Quads left to right
// (untextured, Gouraud, textured) and corners left after the near plane and the guard planes
// (projection.py):
//   scale 2.5, s 221.26, G / s 4.62: z 197, 199 and 200, the floor across the near plane: the untextured
//     quad cut by it to 4 corners at each depth, the Gouraud quad by it and by x >= -G / s to 6, 5 and 5
//     (two quads each), the textured one to 3, all of it past the screen's side (the off screen cull);
//   scale 2.5, z 194: the floor entirely in front, its Gouraud quad past -1024, cut by the guard plane
//     alone to 5 corners, one quad on the screen and one off it (#142's case with this camera), the
//     untextured one whole;
//   scale 6, s 92.19, z 194: the control, the floor entirely in front and inside the VDP1's coordinates,
//     which comes out byte for byte as it did before #145;
//   scale 2.625, z 197: the mode discs' (#111, SCENE_MODE_ORTHO_CASE), no disc of its own: the floor across the
//     near plane, cut in every mode, and in none with a corner too near a plane for projection.py to decide. A mode
//     disc's scale is this times the dots in a unit the finer way (2 at 640 and 704 and in double-density
//     interlace), so the floor takes as many of those dots in every mode. With twice as many its untextured quad
//     would have an edge over 999 dots, which the emulators didn't draw when the case was picked (#146).
#define SCENE_ORTHO_CASE_FIELDS 4
static const int32_t scene_ortho_cases[] = {
	163840, 197, 99, 3,
	163840, 199, 99, 3,
	163840, 200, 99, 3,
	163840, 194, 99, 3,
	393216, 194, 99, 3,
	172032, 197, 99, 3,
};

// The display modes (#111): every combination the VDP2 User's Manual allows (ST-058-R2, TVMD, pp. 16-17), one row
// each, whether it's a PAL console's, then TVMD's HRESO, VRESO and LSMD as they are in the register (LSMD 0 none, 2
// single-density interlace, 3 double-density). 224 and 240 lines on either TV, 256 on a PAL one, each at 320, 352,
// 640 and 704 dots and with each interlace; and the exclusive monitor's four modes, HRESO 4 to 7, always 480 lines
// with no interlace. projection.py's display_mode refuses any other and works out the rest from the manuals.
// A mode disc (CMakeLists.txt, MIC3D_MODE_CASE) draws the scene and the near floor of row SCENE_MODE_NEAR_CASE of
// scene_near_cases, across the near plane and cut by the guard planes too; with MIC3D_MODE_ORTHO it draws the floor
// alone with the orthographic camera, row SCENE_MODE_ORTHO_CASE of scene_ortho_cases. SCENE_MODE_ORTHO_MODES lists
// those discs' modes: one for each screen size and shape of dot, and one whose dots the exclusive monitor doubles.
// Neither draws the floor at 640 and 704 dots in double-density interlace, where its list doesn't fit in the one field
// it has (#524, mode.h's mode_near_floor): the orthographic disc's alone took 775,843 VDP1 cycles in mode 17.
//? So no disc tests a face cut by the near plane in those modes; a smaller floor would.
#define SCENE_MODE_NEAR_CASE 0
#define SCENE_MODE_ORTHO_CASE 5
#define SCENE_MODE_CASE_FIELDS 4
static const uint8_t scene_mode_cases[] = {
	// 0: NTSC, 320 dots
	0, 0, 0, 0,
	0, 0, 0, 2,
	0, 0, 0, 3,
	0, 0, 1, 0,
	0, 0, 1, 2,
	0, 0, 1, 3,
	// 6: NTSC, 352 dots
	0, 1, 0, 0,
	0, 1, 0, 2,
	0, 1, 0, 3,
	0, 1, 1, 0,
	0, 1, 1, 2,
	0, 1, 1, 3,
	// 12: NTSC, 640 dots
	0, 2, 0, 0,
	0, 2, 0, 2,
	0, 2, 0, 3,
	0, 2, 1, 0,
	0, 2, 1, 2,
	0, 2, 1, 3,
	// 18: NTSC, 704 dots
	0, 3, 0, 0,
	0, 3, 0, 2,
	0, 3, 0, 3,
	0, 3, 1, 0,
	0, 3, 1, 2,
	0, 3, 1, 3,
	// 24: exclusive monitor, 320 dots
	0, 4, 0, 0,
	// 25: exclusive monitor, 352 dots
	0, 5, 0, 0,
	// 26: exclusive monitor, 640 dots
	0, 6, 0, 0,
	// 27: exclusive monitor, 704 dots
	0, 7, 0, 0,
	// 28: PAL, 320 dots
	1, 0, 0, 0,
	1, 0, 0, 2,
	1, 0, 0, 3,
	1, 0, 1, 0,
	1, 0, 1, 2,
	1, 0, 1, 3,
	1, 0, 2, 0,
	1, 0, 2, 2,
	1, 0, 2, 3,
	// 37: PAL, 352 dots
	1, 1, 0, 0,
	1, 1, 0, 2,
	1, 1, 0, 3,
	1, 1, 1, 0,
	1, 1, 1, 2,
	1, 1, 1, 3,
	1, 1, 2, 0,
	1, 1, 2, 2,
	1, 1, 2, 3,
	// 46: PAL, 640 dots
	1, 2, 0, 0,
	1, 2, 0, 2,
	1, 2, 0, 3,
	1, 2, 1, 0,
	1, 2, 1, 2,
	1, 2, 1, 3,
	1, 2, 2, 0,
	1, 2, 2, 2,
	1, 2, 2, 3,
	// 55: PAL, 704 dots
	1, 3, 0, 0,
	1, 3, 0, 2,
	1, 3, 0, 3,
	1, 3, 1, 0,
	1, 3, 1, 2,
	1, 3, 1, 3,
	1, 3, 2, 0,
	1, 3, 2, 2,
	1, 3, 2, 3,
};
static const uint8_t scene_mode_ortho_modes[] = {
	0, 2, 3, 5, 6, 8, 9, 11, 12, 15, 18, 21, 26, 34, 36, 43, 45, 52, 61,
};

// mic3d_mode_late (#111) sets mode SCENE_MODE_LATE_FIRST, draws SCENE_MODE_LATE_FRAMES frames in it and then sets
// mode SCENE_MODE_LATE, which must leave what that mode's own disc does: libmic3d takes up the mode by itself, with
// the projection the program set before. Both are 352 dots wide, so the clock stays as it is.
#define SCENE_MODE_LATE_FIRST 9
#define SCENE_MODE_LATE 8
#define SCENE_MODE_LATE_FRAMES 4

// At 640 and 704 dots the VDP1's frame buffer has 8 bits a dot and takes no RGB colour, no RGB character and no
// colour calculation (VDP1 User's Manual ST-013-R3, §6.3, p. 93, and chapter 9, p. 157). There the mode discs draw
// the same faces with colour RAM: polygon i of scene_polygons in colour SCENE_BYTE_POLYGON_CODE + i, which is its
// CMDCOLR, and dot i of the texture in SCENE_BYTE_TEXEL_CODE + i, which is its word, in colour mode 4 (256 colours, a
// byte a dot, bank 0), with no Gouraud shading. Sprite type 8 has 7 bits of colour and one of priority, 0 here (VDP2
// User's Manual, Figure 9.1, p. 201).
#define SCENE_BYTE_POLYGON_CODE 1
#define SCENE_BYTE_TEXEL_CODE 32
#define SCENE_BYTE_PMOD_MASK 0x003F
#define SCENE_BYTE_PMOD_POLYGON 0x0000
#define SCENE_BYTE_PMOD_TEXTURE 0x0020

// The modes' controls (#111, MIC3D_MODE_CONTROL), each of which libmic3d must stop on an assert that names it
// (modes.py): at mode SCENE_MODE_CONTROL_BYTE_CASE, 640x224, faces with Gouraud shading, half-transparency, an RGB
// character, an RGB colour or the 16-bit frame buffer; at mode SCENE_MODE_CONTROL_EXCLUSIVE_CASE, 640x480, the VDP1
// out of its HDTV mode; and at mode SCENE_MODE_CONTROL_ROTATED_CASE, 352x224, the rotated frame buffer.
#define SCENE_MODE_CONTROL_NONE 0
#define SCENE_MODE_CONTROL_GOURAUD 1
#define SCENE_MODE_CONTROL_HALF_TRANSPARENT 2
#define SCENE_MODE_CONTROL_RGB_TEXTURE 3
#define SCENE_MODE_CONTROL_RGB_COLOR 4
#define SCENE_MODE_CONTROL_WORD_DOTS 5
#define SCENE_MODE_CONTROL_NO_HDTV 6
#define SCENE_MODE_CONTROL_ROTATED 7
#define SCENE_MODE_CONTROL_BYTE_CASE 12
#define SCENE_MODE_CONTROL_EXCLUSIVE_CASE 26
#define SCENE_MODE_CONTROL_ROTATED_CASE 6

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
	// the near floor: 0-3 at z = -3, 4-7 at z = +3, the nearer row; x -5 -2 2 5, so a cut at x = 5 on
	// the near plane is 5 * 256 = 1280 pixels out, past the VDP1's 1023, and the guard planes cut it too
	-5, 0, -3,  -2, 0, -3,  2, 0, -3,  5, 0, -3,
	-5, 0, 3,   -2, 0, 3,   2, 0, 3,   5, 0, 3,
	// the turn face (#143): A (point 0) reaches farther left and up than its neighbours, so it alone leaves
	// the screen by the side or the top
	-80, 75, 0,  60, 45, 0,  60, -45, 0,  -50, -45, 0,
};

// The normals, one a point in the order of scene_points, x y z in the mesh's own space as fix16
// (65536 is 1.0): libmic3d's lighting reads them (mesh_t normals) and turns nothing but the lights. The
// cube's are its corners' diagonals, (+-1, +-1, +-1) / sqrt(3), 37837 (0.57735); the floor's point up
// at the camera, +Y; the four flat quads' along +Z.
static const int32_t scene_normals[] = {
	// cube
	-37837, 37837, 37837,    37837, 37837, 37837,    37837, -37837, 37837,    -37837, -37837, 37837,
	-37837, 37837, -37837,   37837, 37837, -37837,   37837, -37837, -37837,   -37837, -37837, -37837,
	// textured quad
	0, 0, 65536,  0, 0, 65536,  0, 0, 65536,  0, 0, 65536,
	// Gouraud floor
	0, 65536, 0,  0, 65536, 0,  0, 65536, 0,  0, 65536, 0,  0, 65536, 0,  0, 65536, 0,
	// past the far level
	0, 0, 65536,  0, 0, 65536,  0, 0, 65536,  0, 0, 65536,
	// off screen
	0, 0, 65536,  0, 0, 65536,  0, 0, 65536,  0, 0, 65536,
	// across the screen's side
	0, 0, 65536,  0, 0, 65536,  0, 0, 65536,  0, 0, 65536,
	// the near floor: the farther row (0.6, -0.8 turned to face light 0, 0.94 of it reaches them), the
	// nearer row up, away from every light, so the cut corners of the lit disc fall between 0 and 29
	0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,  0, -39322, 52429,
	0, 65536, 0,  0, 65536, 0,  0, 65536, 0,  0, 65536, 0,
	// the turn face (#143): along +Z, read by no disc, since the turn discs are unlit
	0, 0, 65536,  0, 0, 65536,  0, 0, 65536,  0, 0, 65536,
};

// The lights (#110), libmic3d's three (light_dir_set, light_color_set): each one's direction, the way
// its light travels in world space as a unit fix16 vector, and its colour, an RGB1555 word. All three
// travel up (+Y), from under the floor, so the floor and the cube's top face away from every one of
// them, which is where a wrapped channel would show; 39322 and 52429 are 0.6 and 0.8.
static const int32_t scene_light_dirs[] = {
	0, 39322, -52429,
	39322, 52429, 0,
	-39322, 52429, 0,
};
static const uint16_t scene_light_colors[] = {
	0xFFFF,  // white, 31 31 31
	0x801F,  // red, 31 0 0
	0x83E0,  // green, 0 31 0
};

// The lit discs (CMakeLists.txt, MIC3D_LIGHT_CASE), one row each: lighting on (render_enable
// RENDER_FLAGS_LIGHTING) or off, then which lights are on, bit N light N. The first three light the
// scene with one, two and three lights; the last two are the controls, lighting on with no light on and
// lighting off with every light on, where libmic3d must write no table.
#define SCENE_LIGHT_CASE_FIELDS 2
static const uint16_t scene_light_cases[] = {
	1, 0x1,
	1, 0x3,
	1, 0x7,
	1, 0x0,
	0, 0x7,
};
// The frame the lit discs hold, a row of scene_frames: the cube turned 38 degrees about Y, where turning
// the lights by the world matrix or by its transpose give different colours.
#define SCENE_LIGHT_FRAME_INDEX 1
// Where libmic3d puts the tables it works out (light_gst_set): right after the scene's own two in the
// Gouraud partition, room for one a polygon of the scene (15) and for the quads its near cut adds (#112:
// up to four a cut face). The program fills them with FILL first, so a table libmic3d did not write still
// holds it.
#define SCENE_LIGHT_GST_VRAM 0x7BFF0
#define SCENE_LIGHT_GST_COUNT 24
#define SCENE_LIGHT_GST_FILL 0x5A5A

// The pool discs (#144, CMakeLists.txt, MIC3D_POOL_CASE) light the scene as a lit disc does, at
// SCENE_LIGHT_FRAME_INDEX, but hand light_gst_set a pool of their row's size instead of
// SCENE_LIGHT_GST_COUNT; the program still fills all SCENE_LIGHT_GST_COUNT tables, so a table libmic3d
// writes past its pool shows. One row a disc: the row of scene_light_cases, then the pool's size in
// tables. Light case 2 draws 7 faces, every one lit and with a table of its own (projection.py): a pool of
// 6 is one short, and libmic3d must stop on its pool's assert before it writes a seventh; a pool of 7 (the
// control) is exactly what the scene asks, and its tables must be the lit disc's. A size of 0xFFFF
// (SCENE_POOL_UNSET, #148) is no light_gst_set call at all: the disc turns lighting on with the pool
// __light_init leaves (light.c: light_gst_set(NULL, 0, ...)), which holds no table, so libmic3d must stop
// on its pool's assert at the first lit face, "1 Gouraud tables asked, 0 held", where before #144 it
// wrote that table through a null pointer; its control is the pool of 7 above, light_gst_set called.
#define SCENE_POOL_UNSET 0xFFFF
#define SCENE_POOL_CASE_FIELDS 2
static const uint16_t scene_pool_cases[] = {
	2, 6,
	2, 7,
	2, 0xFFFF,
};

// The field of view discs (#137, CMakeLists.txt, MIC3D_FOV_CASE) draw the scene as the frame discs do,
// lighting off, at scene_frames[SCENE_FOV_FRAME_INDEX], with their row's field of view and far level in
// place of SCENE_FOV_ANGLE and SCENE_FAR_LEVEL; the near level stays SCENE_NEAR_LEVEL. One row a disc:
// the angle, the far level, then the culls the scene cannot reach at that angle, SCENE_FOV_NO_FAR (1)
// and SCENE_FOV_NO_OFF_SCREEN (2) or'ed, which mic3d.py checks the projection leaves empty. Each half
// angle is on the sine table's points (gamemath fix16_trig.c: 64 angle_t a step), since between them
// libmic3d takes the point below (math3d.c) and projection.py refuses the angle; the clamp's own 20 and
// 120 degrees (0x0E38, 0x5555) have their halves off them, so the rows at the clamp take the nearest
// angle inside it. View distance, near (level 7) and far, from projection.py:
//   0x2A80, 59.77 degrees: 306.29, near 1.20, far (level 0) 306.3. Every cull, as at 90 with far 352:
//     the faces 1.74 times their size at 90, the far mesh (500 away) past the far plane, and the mesh
//     across the screen's side now off it. Before #137 the distance was 101.1, so the far plane culled
//     the whole scene.
//   0x0E80, 20.39 degrees: 978.6, near 3.82, far (level 3, the largest) 7829, inside fix16's 32767.
//     Nothing in the scene is past 978, so no far cull at any level, and every mesh but the cube leaves
//     the screen.
//   0x5500, 119.53 degrees: 102.6, near 0.40, far (level 2) 410.3: the far mesh past it, and the off
//     screen mesh (420 to the side) on the screen.
#define SCENE_FOV_FRAME_INDEX 2
#define SCENE_FOV_NO_FAR 1
#define SCENE_FOV_NO_OFF_SCREEN 2
#define SCENE_FOV_CASE_FIELDS 3
static const uint16_t scene_fov_cases[] = {
	0x2A80, 0, 0,
	0x0E80, 3, 1,
	0x5500, 2, 2,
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
	// the near floor: untextured, Gouraud with table 0 (a cut corner takes its colour from the table's,
	// libmic3d's own table), and textured
	0, 4, 5, 1,  3, 0, 0,  0x1004, 0x00E8, 0xA9BF, 0, 0,
	1, 5, 6, 2,  2, 0, 0,  0x1004, 0x00EC, 0xC210, 0, 0,
	2, 6, 7, 3,  1, 0, 1,  0x1002, 0x00E8, 0x0000, 0, 0,
	// the turn face (#143): Gouraud with scene_turn_gouraud, at SCENE_TURN_GST_SLOT
	0, 3, 2, 1,  3, 0, 0,  0x1004, 0x00EC, 0xC210, 0, 26,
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
