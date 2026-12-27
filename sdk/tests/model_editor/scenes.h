/**
 *    Name:         scenes.h
 *    Description:  What the model editor's reference program draws (#1049): the converted models, and the scenes of them that
 *                  model_editor.py asks both the program and satmodel for.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The form is #109's scene.h (sdk/tests/mic3d/scene.h), so chipcheck.read_scene takes it. The camera and the turns are
 *    the viewer sample's (sdk/samples/viewer/view.h), which are satmodel's.
 */

#ifndef MODEL_EDITOR_SCENES_H
#define MODEL_EDITOR_SCENES_H

#include <stdint.h>

#define SCENE_FOV_ANGLE 0x4000
#define SCENE_NEAR_LEVEL 7
#define SCENE_FAR_LEVEL 1
#define SCENE_SORT_LIST_COUNT 256
#define SCENE_TEXTURE_VRAM 0x10000
#define SCENE_TARGET_DISTANCE 100
#define SCENE_BACK_R 5
#define SCENE_BACK_G 7
#define SCENE_BACK_B 11

// The models: the viewer sample's, RGB characters; a box of 16 and 256 colours; a room with its lamps' light in Gouraud
// tables; and the walker sample's, animated by its points.
#define SCENE_MODEL_VIEWER 0
#define SCENE_MODEL_COLORS 1
#define SCENE_MODEL_ROOM 2
#define SCENE_MODEL_WALK 3

// A scene a row: its model, its frame, the turns (angle_t), the camera (units) and the model's scale, 2 to it. The pad's
// Right goes to the next one. The third, the sixth and the last have faces past the screen's sides, whose corners libmic3d turns.
#define SCENE_COUNT 9
#define SCENE_ROW 8
static const int32_t scene_rows[] = {
	0, 0, 0x0000, 0x0000, 0, 0, 208, 0,
	0, 0, 0x2400, 0x0C00, 8, -6, 200, 0,
	0, 0, -0x1C00, 0x0A00, 78, 52, 160, 0,
	1, 0, 0x1800, 0x1100, 0, 0, 170, 1,
	2, 0, 0x0400, 0x0600, 0, 0, 150, 0,
	2, 0, -0x0900, 0x0A00, 40, 20, 120, 0,
	3, 2, 0x1600, 0x0800, 0, 30, 110, 0,
	3, 5, -0x3200, 0x0200, 0, 28, 80, 0,
	3, 7, 0x6000, 0x0C00, 34, 56, 130, 1
};

#endif /* !MODEL_EDITOR_SCENES_H */
