/**
 *    Name:         figure.h
 *    Description:  What mic3d/bones.h's checks draw (#1162): a figure of FIGURE_BONES boxes with three frames, and a ground
 *                  that goes behind the eye, both made here, and each way of drawing them. The same on the PC (host.c) and
 *                  on a console (main.c)
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_BONES_FIGURE_H
#define MIC3D_BONES_FIGURE_H

#include <stdbool.h>
#include <stdint.h>

#include <mic3d/bones.h>

// A box: a cube's sides of BOX_SIDE by BOX_SIDE faces, so its points are those of a 3 by 3 by 3 lattice but the middle one
#define BOX_SIDE		2
#define BOX_POINTS		26
#define BOX_FACES		(6 * BOX_SIDE * BOX_SIDE)
#define FIGURE_BONES		19
#define FIGURE_POINTS		(FIGURE_BONES * BOX_POINTS)
#define FIGURE_FACES		(FIGURE_BONES * BOX_FACES)
#define FIGURE_FRAMES		3
#define FIGURE_TEXTURES		4
// The faces are in this many shapes, one after another
#define FIGURE_SHAPES		4

#define GROUND_SIDE		8
#define GROUND_POINTS		((GROUND_SIDE + 1) * (GROUND_SIDE + 1))
#define GROUND_FACES		(GROUND_SIDE * GROUND_SIDE)

// The most a run writes: a ground's face that crosses the near side may be several
#define FIGURE_CMDTS		(2 * FIGURE_FACES)

// The runs. Those of a model alone come first
enum {
	RUN_ROW,		// a kept frame
	RUN_BLEND,		// halfway between two
	RUN_MIRRORED,		// inside out, with its light from the other side
	RUN_WIDE,		// its bones 16 times smaller
	RUN_SHAPES,		// two of its shapes, by their part
	RUN_SPLIT,		// with what is further than a distance first
	RUN_LINKED,		// RUN_ROW's, linked
	RUN_LINKED_BLEND,	// RUN_BLEND's
	RUN_SCENE,		// the ground, three figures and two loose commands
	RUN_GROUND,		// a ground alone, nearer to the eye
	RUN_GROUND_TURNED,	// and turned, so that one corner of a face is behind the near side
	RUNS
};

// A run's commands, in the order the VDP1 draws them
typedef struct figure_drawn {
	const vdp1_cmdt_t *cmdts[FIGURE_CMDTS * 2];
	uint32_t count;
	// The first ones that are further than the split
	uint32_t behind;
} figure_drawn_t;

// The loose commands' colour, which no face has, and the scene's items
#define LOOSE_COLOR		0xF000
#define SCENE_POSES		4
// The poses of the scenes: the ground and three figures, and the grounds alone
#define GROUND_POSE		4
#define ALL_POSES		6

extern bones_mesh_t figure_mesh, figure_mesh_wide, ground_mesh;
extern const bones_camera_t figure_camera;
extern bones_pose_t figure_poses[RUNS], scene_poses[ALL_POSES];
extern const uint32_t scene_loose_far[2];

void figure_make(void);
// A model alone: what is timed. The commands go to figure_cmdts[0]
void figure_alone(uint32_t run);
// A scene: its items, a worker's part and its end
void figure_scene_begin(uint32_t run);
void figure_scene_work_begin(uint32_t worker);
bool figure_scene_work_one(uint32_t worker);
void figure_scene_work(uint32_t worker);
uint32_t figure_scene_link(void);
// The order the last run's commands are drawn in, and a number of their words but the links
void figure_drawn_get(uint32_t run, figure_drawn_t *drawn);
uint32_t figure_hash(const figure_drawn_t *drawn);
// nearer.c's checks of BONES_FACE_NEARER (#1266): how many are right, of *checks
uint32_t nearer_check(uint32_t *checks);

#endif /* !MIC3D_BONES_FIGURE_H */
