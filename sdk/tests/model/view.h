/**
 *    Name:         view.h
 *    Description:  How #85's test draws house.obj (and #140's house_textured.obj): the projection, the camera,
 *                  where the house stands and where the characters go.
 *                  main.c draws with these values; model.py reads this file and house.obj to work out in
 *                  floating point the command list libmic3d must leave in VDP1 VRAM.
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is #109's scene.h (sdk/tests/mic3d/scene.h), so chipcheck.read_scene takes it: one
 *    "#define SCENE_<NAME> <integer>" line a value. Lengths are whole units of libmic3d's world (fix16 1.0),
 *    angles are angle_t (65536 a turn, gamemath/angle.h).
 */

#ifndef VIEW_H
#define VIEW_H

// The projection, #109's: 90 degrees is the one field of view where libmic3d's view distance and the
// textbook one agree (#137); the near and far levels are libmic3d's default and #109's.
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 1
#define SCENE_SORT_LIST_COUNT 32

// The camera, #109's: camera_lookat then camera_moveto, the target 111.8 from the camera because
// camera_lookat's normalize overflows from 181 on (#136). With the up vector (0, -1, 0) and libmic3d's
// negated screen Y, a model's +Y is drawn up the screen, so a Y-up model needs no turn to stand.
#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 100
#define SCENE_CAMERA_Z 200
#define SCENE_TARGET_X 0
#define SCENE_TARGET_Y 50
#define SCENE_TARGET_Z 100
#define SCENE_UP_X 0
#define SCENE_UP_Y -1
#define SCENE_UP_Z 0

// Janus's default Gouraud partition (vdp1/vram.h), set with gst_set: libmic3d writes CMDGRDA from it even
// for a face with no Gouraud shading, so the check knows the word.
#define SCENE_GST_VRAM 0x7BFE0

// Where model_house_textured puts its characters (#140): the start of Janus's default texture partition,
// where #109's test puts its texture (sdk/tests/mic3d/scene.h, SCENE_TEXTURE_VRAM).
#define SCENE_TEXTURE_VRAM 0x10000

// The house: turned about Y (fix16_mat33_y_rotate on the identity) and moved, so the camera sees its
// front, its left side and two faces of the roof, and every corner, cull and depth falls clear of what
// fix16 and floating point could decide differently: projection.py raises Undecidable on a cull or a
// depth (a turn of 0x2000 leaves the left side's depth on a sort list's edge), and model.py refuses a
// screen corner within projection.VERTEX_SLACK of a whole pixel, where libmic3d's floor could fall on
// either side (at a turn of 0x1555 and x 0, a corner came out at y -32.99 and libmic3d drew it at -34;
// the roof's apex sat at x 0.0). Here every corner is at least 0.24 of a pixel from one.
#define SCENE_TURN 0x1700
#define SCENE_TRANSLATION_X 7
#define SCENE_TRANSLATION_Y -20
#define SCENE_TRANSLATION_Z 0

#endif /* !VIEW_H */
