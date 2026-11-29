/**
 *    Name:         view.h
 *    Description:  How the model viewer (#86) draws its model and what the pad does to the view: the
 *                  projection, the camera it starts from, the steps a press takes and their limits.
 *                  main.c draws with these values; viewer.py reads this file and model.obj to work out in
 *                  floating point the command list libmic3d must leave in VDP1 VRAM after a given input.
 *    Version:      0.1.1
 *    Created:      21-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is #109's scene.h (sdk/tests/mic3d/scene.h), so chipcheck.read_scene takes it: one
 *    "#define SCENE_<NAME> <integer>" line a value. Lengths are whole units of libmic3d's world (fix16 1.0),
 *    angles are angle_t (65536 a turn, gamemath/angle.h).
 */

#ifndef VIEW_H
#define VIEW_H

// The projection, #85's test's (sdk/tests/model/view.h): 90 degrees is the one field of view where
// libmic3d's view distance and the textbook one agree (#137), which puts the screen 176 units in front of
// the camera (half of SCREEN_WIDTH 352 over tan 45); the near and far levels are libmic3d's defaults, the far
// plane at twice that distance, 352.
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 1
#define SCENE_SORT_LIST_COUNT 32

// Janus's default Gouraud partition (vdp1/vram.h): libmic3d writes CMDGRDA from it even for a face with no
// Gouraud shading, so it is set and left empty.
#define SCENE_GST_VRAM 0x7BFE0

// Where the model's characters go: the start of Janus's default texture partition, as in #85's test.
#define SCENE_TEXTURE_VRAM 0x10000

// The camera always looks down -Z with the up vector UP: with libmic3d's negated screen Y, a model's +Y is
// drawn up the screen (#85's test's up vector). The target is TARGET_DISTANCE in front of the camera, and
// moving or zooming moves both, so camera_lookat always normalizes (0, 0, TARGET_DISTANCE): (0, 0, 1)
// whatever the distance, since #136's fix16_vec3_normalize rounds each component to the nearest step, and
// the distance changes nothing drawn. 100 was chosen while fix16_vec3_normalize overflowed from a length of
// 181 on, until #136 (docs/decisions.md has its measurement); it stays, since no other distance would draw
// anything else.
#define SCENE_TARGET_DISTANCE 100
#define SCENE_UP_X 0
#define SCENE_UP_Y -1
#define SCENE_UP_Z 0

// Where the camera starts, and where START takes it back to: on the Z axis, 176 units (the screen's distance)
// in front of model.obj's front face at z 32, so that face is drawn one texel a pixel (#86's check of the
// picture where the face is drawn without distortion).
#define SCENE_CAMERA_X 0
#define SCENE_CAMERA_Y 0
#define SCENE_CAMERA_Z 208

// A press of the D-pad turns the model by TURN_STEP: Right and Left about Y (yaw, Right adds), Up and Down
// about X (pitch, Up adds, which brings the top toward the camera). Turning the model rather than orbiting
// the camera keeps the camera's look-at exact (above) and the turn one product libmic3d already takes: the
// world matrix is the identity turned about X by the pitch, then about Y by the yaw, so a vertex is turned
// about Y first. The angles are kept whole and the matrix built again each frame, so nothing drifts.
#define SCENE_TURN_STEP 0x0400

// With B held, the D-pad moves the camera (and its target) by PAN_STEP instead, up to PAN_LIMIT each way.
#define SCENE_PAN_STEP 8
#define SCENE_PAN_LIMIT 96

// L moves the camera away from the model by ZOOM_STEP, R toward it, between CAMERA_Z_MIN and CAMERA_Z_MAX:
// at the far end, a corner of the model turned toward the back (54.9 from its centre at most) is still
// inside the far plane (288 + 54.9 < 352); at the near end its front is 80 units from the camera. B with Right
// moves the camera right (+X), B with Up moves it up (+Y).
#define SCENE_ZOOM_STEP 16
#define SCENE_CAMERA_Z_MIN 112
#define SCENE_CAMERA_Z_MAX 288

// A button held past REPEAT_DELAY frames steps again every REPEAT_PERIOD frames, so a turn can be held; a
// press shorter than REPEAT_DELAY is one step, which is how viewer.py reaches a known angle.
#define SCENE_REPEAT_DELAY 20
#define SCENE_REPEAT_PERIOD 4

#endif /* !VIEW_H */
