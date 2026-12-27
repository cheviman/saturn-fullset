/**
 *    Name:         view.h
 *    Description:  What the walker sample's picture is made with: the projection, the camera, the lights and the steps of the
 *                  pad. main.c includes it and walker.py reads it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VIEW_H
#define VIEW_H

// 90 degrees across: a unit is a dot as far from the camera as half the screen's width (viewer/view.h, #137).
#define SCENE_FOV_ANGLE 0x4000
#define SCENE_SORT_LIST_COUNT 256

// VDP1 VRAM: the visor's picture and libmic3d's Gouraud base, which no face reads (viewer/view.h).
#define SCENE_TEXTURE_VRAM 0x10000
#define SCENE_GST_VRAM 0x7BFE0

// The camera goes round the robot, at a distance from its middle line and looking at a point of it. Where it starts, in
// degrees from the robot's front, which is +Z once satasset has turned the model's up to Y, and in units.
#define SCENE_CAMERA_DISTANCE 120
#define SCENE_CAMERA_HEIGHT 56
#define SCENE_CAMERA_TURN 30
#define SCENE_TARGET_HEIGHT 30

// What a press of the D-pad moves it by, and how far it goes.
#define SCENE_TURN_STEP 5
#define SCENE_HEIGHT_STEP 4
#define SCENE_HEIGHT_MIN 24
#define SCENE_HEIGHT_MAX 88

// The robot's walk: a frame of the model every SCENE_FRAME_FIELDS sixtieths.
#define SCENE_FRAME_FIELDS 7

// A button held past the delay steps again every period.
#define SCENE_REPEAT_DELAY 20
#define SCENE_REPEAT_PERIOD 3

#endif /* !VIEW_H */
