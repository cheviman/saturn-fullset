/**
 *    Name:         figure.c
 *    Description:  What mic3d/bones.h's checks draw (figure.h, #1162)
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <string.h>

#include "figure.h"

// 0.8 and 0.6 in 2.14: a turn with no sines, of 36.87 degrees
#define FOUR_FIFTHS		13107
#define THREE_FIFTHS		9830
#define DOT			256
#define BOX_HALF		(9 * DOT)
#define BONES_APART		26
#define GROUND_TILE		(30 * DOT)
#define GROUND_SCALE		(4 * BONES_ONE)
#define GROUND_Y		(60 * DOT)
#define GROUND_NEAR_Y		(18 * DOT)
#define GROUND_ROWS		32
#define DARKEST			8
#define SHADES			(BONES_SHADES - DARKEST)
#define FIGURE_CODE		0x0100
#define FIGURE_BANK		0x0200
#define FIGURE_CHARACTER	0x4000
#define GROUND_CODE		0x8000
#define GROUND_BANK		0x9000
#define GROUND_CHARACTER	0x6000
#define SPLIT_FAR		300
#define FIRST_PLACE		40
#define NEAR_POINTS		GROUND_POINTS
// CMDLINK's units of a command table
#define LINK_SHIFT		2
#define CTRL_POLYGON		4

static int16_t _points[FIGURE_POINTS * 3], _ground_points[GROUND_POINTS * 3];
static uint8_t _spans[FIGURE_BONES], _ground_spans[1];
static bones_face_t _faces[FIGURE_FACES], _ground_faces[GROUND_FACES];
static int8_t _normals[FIGURE_FACES * 4], _ground_normals[GROUND_FACES * 4];
static int16_t _bones[FIGURE_FRAMES * FIGURE_BONES * BONES_BONE_WORDS];
static int16_t _bones_wide[FIGURE_FRAMES * FIGURE_BONES * BONES_BONE_WORDS];
static bones_texture_t _textures[FIGURE_TEXTURES], _ground_textures[1];
static bones_parts_t _parts;
// Frames 0 and 2 of the first, with 1 between, and one frame alone
static const bones_anim_t _anims[2] = { { .first = 0, .frames = 4, .step = 2 }, { .first = 2, .frames = 1, .step = 1 } };
static const int16_t _ground_bones[BONES_BONE_WORDS] = { BONES_TURN_ONE, 0, 0, 0, 0, BONES_TURN_ONE, 0, 0, 0, 0, BONES_TURN_ONE, 0 };
// The light comes from the left, above and the viewer's side
static const int16_t _light[4] = { 11 * 256, -500, -700, -600 };

static uint32_t _room[BONES_ROOM_SIZE(FIGURE_BONES, FIGURE_POINTS, FIGURE_FACES) / sizeof(uint32_t)];
static uint32_t _scene_rooms[2][BONES_SCENE_ROOM_SIZE(FIGURE_BONES, FIGURE_POINTS, NEAR_POINTS) / sizeof(uint32_t)];
static vdp1_cmdt_t _cmdts[2][FIGURE_CMDTS];
static bones_scene_t _scene;
static bones_scene_item_t _items[SCENE_POSES + 1];
static uint32_t _count, _behind, _after, _counts[2];
static bones_list_t _list;
static vdp1_cmdt_t _loose[2];

bones_mesh_t figure_mesh, figure_mesh_wide, ground_mesh;
bones_pose_t figure_poses[RUNS], scene_poses[ALL_POSES];
const uint32_t scene_loose_far[2] = { 380 * 16, 250 * 16 };

const bones_camera_t figure_camera = {
	.turn = BONES_TURN_IDENTITY, .centre_x = 160, .centre_y = 112, .focal = 256, .near = 64, .half_width = 160, .half_height = 112
};

static const bones_turn_t _turn_none = BONES_TURN_IDENTITY;
static const bones_turn_t _turn_y = { { { FOUR_FIFTHS, 0, THREE_FIFTHS }, { 0, BONES_TURN_ONE, 0 }, { -THREE_FIFTHS, 0, FOUR_FIFTHS } } };
static const bones_turn_t _turn_x = { { { BONES_TURN_ONE, 0, 0 }, { 0, FOUR_FIFTHS, -THREE_FIFTHS }, { 0, THREE_FIFTHS, FOUR_FIFTHS } } };
static const bones_turn_t _turn_z = { { { FOUR_FIFTHS, -THREE_FIFTHS, 0 }, { THREE_FIFTHS, FOUR_FIFTHS, 0 }, { 0, 0, BONES_TURN_ONE } } };

// A lattice's point among the box's, which have no middle one
static uint32_t
_lattice_point(const uint32_t at[3])
{
	const uint32_t i = (((at[0] * 3) + at[1]) * 3) + at[2];

	return (i > 13) ? (i - 1) : i;
}

static void
_box_make(uint32_t bone)
{
	const uint32_t first = bone * BOX_POINTS;
	uint32_t at[3], f = bone * BOX_FACES;

	for (at[0] = 0; at[0] < 3; at[0]++) {
		for (at[1] = 0; at[1] < 3; at[1]++) {
			for (at[2] = 0; at[2] < 3; at[2]++) {
				int16_t * const p = &_points[(first + _lattice_point(at)) * 3];

				for (uint32_t k = 0; (k < 3) && ((at[0] != 1) || (at[1] != 1) || (at[2] != 1)); k++) {
					p[k] = ((int32_t)at[k] - 1) * BOX_HALF;
				}
			}
		}
	}

	for (uint32_t side = 0; side < 6; side++) {
		const uint32_t axis = side >> 1, far = (side & 1) * 2;
		const uint32_t u = (axis + 1) % 3, v = (axis + 2) % 3;

		for (uint32_t k = 0; k < (BOX_SIDE * BOX_SIDE); k++, f++) {
			bones_face_t * const face = &_faces[f];

			for (uint32_t c = 0; c < 4; c++) {
				// Around the face one way on a side and the other way on the opposite one: outwards on both
				const uint32_t corner = (far != 0) ? (3 - c) : c;

				at[axis] = far;
				at[u] = (k & 1) + (((corner == 1) || (corner == 2)) ? 1 : 0);
				at[v] = (k >> 1) + ((corner >= 2) ? 1 : 0);
				face->points[c] = first + _lattice_point(at);
			}

			// Its own colour, or among the textures' palettes its own first one, says which face a command is of
			face->color = f;
			face->bone = bone;
			face->flags = BONES_FACE_SHAPE((f * FIGURE_SHAPES) / FIGURE_FACES);

			if ((f % 5) == 0) {
				face->texture = 1 + (f % FIGURE_TEXTURES);
				face->color = (f / 5) * (SHADES / BONES_TEXTURE_SHADES);
			}

			if ((f % 7) == 0) {
				face->flags |= BONES_FACE_TWO_SIDED;
			}

			if ((f % 11) == 0) {
				face->flags |= BONES_FACE_NEARER(20);
			}

			_normals[(f * 4) + axis] = (far != 0) ? 0x7F : -0x7F;
		}
	}
}

static void
_bones_make(void)
{
	static const bones_turn_t * const steps[3] = { &_turn_y, &_turn_x, &_turn_z };

	for (uint32_t frame = 0; frame < FIGURE_FRAMES; frame++) {
		bones_turn_t turn = _turn_none;

		for (uint32_t i = 0; i < FIGURE_BONES; i++) {
			const uint32_t at = ((frame * FIGURE_BONES) + i) * BONES_BONE_WORDS;
			const int32_t place[3] = {
				((2 * (int32_t)(i % 4)) - 3) * (BONES_APART / 2) * DOT,
				((int32_t)(i / 4) - 2) * BONES_APART * DOT,
				((int32_t)((i * 3) + (frame * 5)) % 7 - 3) * 8 * DOT
			};

			bones_turn_multiply(&turn, steps[(i + frame) % 3], &turn);

			for (uint32_t k = 0; k < BONES_BONE_WORDS; k++) {
				const uint32_t row = k / 4, column = k % 4;

				_bones[at + k] = (column == 3) ? place[row] : turn.m[row][column];
				_bones_wide[at + k] = _bones[at + k] / (1 << BONES_WIDE_SHIFT);
			}
		}
	}
}

// Flat, seen from above; every other tile has a texture, whose rows go towards the viewer
static void
_ground_make(void)
{
	for (uint32_t i = 0; i < GROUND_POINTS; i++) {
		_ground_points[i * 3] = ((int32_t)(i % (GROUND_SIDE + 1)) - (GROUND_SIDE / 2)) * GROUND_TILE;
		_ground_points[(i * 3) + 2] = ((int32_t)(i / (GROUND_SIDE + 1)) - (GROUND_SIDE / 2)) * GROUND_TILE;
	}

	for (uint32_t i = 0; i < GROUND_FACES; i++) {
		const uint32_t row = i / GROUND_SIDE, corner = (row * (GROUND_SIDE + 1)) + (i % GROUND_SIDE);
		bones_face_t * const face = &_ground_faces[i];

		face->points[0] = corner + GROUND_SIDE + 2;
		face->points[1] = corner + GROUND_SIDE + 1;
		face->points[2] = corner;
		face->points[3] = corner + 1;
		face->texture = (i + row) & 1;
		face->color = (face->texture != 0) ? (i * (SHADES / BONES_TEXTURE_SHADES)) : i;
		_ground_normals[(i * 4) + 1] = -0x7F;
	}
}

static void
_poses_make(void)
{
	const bones_pose_t still = {
		.mesh = &figure_mesh, .light = _light, .z = 320 * DOT, .turn = _turn_y, .scale = { BONES_ONE, BONES_ONE, BONES_ONE },
		.ratio = BONES_ONE, .shapes = BONES_SHAPES_ALL, .code = FIGURE_CODE, .bank = FIGURE_BANK, .darkest = DARKEST,
		.character = FIGURE_CHARACTER, .mode = 0x0100, .depth_shift = 1, .split = SPLIT_FAR
	};

	for (uint32_t run = 0; run < RUNS; run++) {
		figure_poses[run] = still;
		bones_pose_frame_set(&figure_poses[run], 0, 2 * BONES_ONE);
	}

	bones_pose_frame_set(&figure_poses[RUN_BLEND], 0, BONES_ONE);
	bones_pose_frame_set(&figure_poses[RUN_LINKED_BLEND], 0, BONES_ONE);
	bones_pose_frame_set(&figure_poses[RUN_SHAPES], 1, 0);
	figure_poses[RUN_MIRRORED].scale[0] = -BONES_ONE - (BONES_ONE / 4);
	figure_poses[RUN_MIRRORED].mirrored = true;
	figure_poses[RUN_MIRRORED].mirror_light = true;
	figure_poses[RUN_WIDE].mesh = &figure_mesh_wide;
	figure_poses[RUN_WIDE].wide = true;
	figure_poses[RUN_SHAPES].shapes = (1 << 1) | (1 << 2);
	figure_poses[RUN_SHAPES].part = bones_part_get(&_parts, &figure_mesh, figure_poses[RUN_SHAPES].shapes);
	figure_poses[RUN_SPLIT].split = 320;

	bones_pose_t * const ground = &scene_poses[0];

	*ground = still;
	ground->mesh = &ground_mesh;
	ground->y = GROUND_Y;
	ground->z = 300 * DOT;
	ground->turn = _turn_none;
	ground->scale[0] = ground->scale[2] = GROUND_SCALE;
	ground->frame = ground->from = 0;
	ground->code = GROUND_CODE;
	ground->bank = GROUND_BANK;
	ground->character = GROUND_CHARACTER;

	scene_poses[GROUND_POSE] = *ground;
	scene_poses[GROUND_POSE].y = GROUND_NEAR_Y;
	scene_poses[GROUND_POSE + 1] = scene_poses[GROUND_POSE];
	scene_poses[GROUND_POSE + 1].turn = _turn_y;

	// The scene's figures: two that cross each other, one of them past the left side, and one in part
	for (uint32_t i = 1; i < SCENE_POSES; i++) {
		scene_poses[i] = figure_poses[i - 1];
		scene_poses[i].mirrored = scene_poses[i].mirror_light = false;
		scene_poses[i].scale[0] = BONES_ONE;
		scene_poses[i].code += i << 12;
		scene_poses[i].bank += i << 13;
	}

	scene_poses[1].x = 30 * DOT;
	scene_poses[2].x = -150 * DOT;
	scene_poses[2].z = 280 * DOT;
	scene_poses[2].turn = _turn_x;
	scene_poses[3].x = 60 * DOT;
	scene_poses[3].z = 330 * DOT;
	scene_poses[3].turn = _turn_z;
	scene_poses[3].shapes = (1 << 0) | (1 << 3);
}

void
figure_make(void)
{
	for (uint32_t i = 0; i < FIGURE_BONES; i++) {
		_spans[i] = BOX_POINTS;
		_box_make(i);
	}

	for (uint32_t i = 0; i < FIGURE_TEXTURES; i++) {
		_textures[i] = (bones_texture_t){ .place = i * 0x40, .size = ((i + 1) << 8) | 16 };
	}

	_bones_make();
	_ground_make();
	_ground_spans[0] = GROUND_POINTS;
	_ground_textures[0] = (bones_texture_t){ .place = 0, .size = (8 << 8) | GROUND_ROWS };

	figure_mesh = (bones_mesh_t){
		.points = _points, .spans = _spans, .faces = _faces, .normals = _normals, .bones = _bones, .anims = _anims,
		.textures = _textures, .points_count = FIGURE_POINTS, .faces_count = FIGURE_FACES, .bones_count = FIGURE_BONES, .anims_count = 2
	};
	figure_mesh_wide = figure_mesh;
	figure_mesh_wide.bones = _bones_wide;
	ground_mesh = (bones_mesh_t){
		.points = _ground_points, .spans = _ground_spans, .faces = _ground_faces, .normals = _ground_normals, .bones = _ground_bones,
		.textures = _ground_textures, .points_count = GROUND_POINTS, .faces_count = GROUND_FACES, .bones_count = 1
	};

	bones_parts_set(&_parts, &figure_mesh);
	_poses_make();

	for (uint32_t i = 0; i < 2; i++) {
		_loose[i] = (vdp1_cmdt_t){ .cmd_ctrl = CTRL_POLYGON, .cmd_pmod = 0x00C0, .cmd_colr = LOOSE_COLOR + i, .cmd_xb = 8, .cmd_xc = 8, .cmd_yc = 8,
			.cmd_yd = 8 };
	}

	const bones_scene_config_t config = {
		.rooms = { { _scene_rooms[0], sizeof(_scene_rooms[0]) }, { _scene_rooms[1], sizeof(_scene_rooms[1]) } },
		.bones_max = FIGURE_BONES, .points_max = FIGURE_POINTS, .near_points_max = NEAR_POINTS, .items = _items, .items_max = SCENE_POSES + 1
	};

	(void)bones_scene_init(&_scene, &config);
}

void
figure_alone(uint32_t run)
{
	const bones_room_t room = { .memory = _room, .size = sizeof(_room) };

	_behind = 0;

	if ((run == RUN_LINKED) || (run == RUN_LINKED_BLEND)) {
		bones_model_linked_build(&room, _cmdts[0], &figure_camera, &figure_poses[run], FIRST_PLACE, &_list);
	} else {
		_count = bones_model_build(&room, _cmdts[0], &figure_camera, &figure_poses[run], (run == RUN_SPLIT) ? &_behind : NULL);
	}
}

static void
_model_item(bones_scene_work_t *work, const void *what, uint32_t ground)
{
	(void)bones_scene_model_add(work, what, ground != 0);
}

static void
_loose_item(bones_scene_work_t *work, const void *what, uint32_t index)
{
	(void)bones_scene_cmdt_add(work, what, scene_loose_far[index]);
}

void
figure_scene_begin(uint32_t run)
{
	const uint32_t most[BONES_SCENE_WORKERS] = { FIGURE_CMDTS, FIGURE_CMDTS };

	bones_scene_begin(&_scene, &figure_camera, (vdp1_cmdt_t *[BONES_SCENE_WORKERS]){ _cmdts[0], _cmdts[1] }, most);

	for (uint32_t i = 1; (run == RUN_SCENE) && (i < SCENE_POSES); i++) {
		(void)bones_scene_item_add(&_scene, _model_item, &scene_poses[i], false);
	}

	const uint32_t ground = (run == RUN_SCENE) ? 0 : (GROUND_POSE + run - RUN_GROUND);

	(void)bones_scene_item_add(&_scene, _model_item, &scene_poses[ground], true);

	if (run == RUN_SCENE) {
		(void)bones_scene_item_add(&_scene, _loose_item, &_loose[0], 0);
	}
}

void
figure_scene_work_begin(uint32_t worker)
{
	bones_scene_work_t * const work = bones_scene_work_begin(&_scene, worker);

	if (worker == 1) {
		(void)bones_scene_cmdt_add(work, &_loose[1], scene_loose_far[1]);
	}
}

bool
figure_scene_work_one(uint32_t worker)
{
	return bones_scene_work_one(&_scene, worker);
}

void
figure_scene_work(uint32_t worker)
{
	bones_scene_work(&_scene, worker);
}

uint32_t
figure_scene_link(void)
{
	_after = bones_scene_link(&_scene, FIRST_PLACE, 2 * FIGURE_CMDTS, _counts);

	return _after - FIRST_PLACE;
}

void
figure_drawn_get(uint32_t run, figure_drawn_t *drawn)
{
	drawn->count = 0;
	drawn->behind = _behind;

	if (run < RUN_LINKED) {
		for (; drawn->count < _count; drawn->count++) {
			drawn->cmdts[drawn->count] = &_cmdts[0][drawn->count];
		}

		return;
	}

	const bool scene = run >= RUN_SCENE;
	uint32_t at = scene ? 0 : _list.first;
	const uint32_t most = scene ? (_after - FIRST_PLACE) : _list.count;

	for (uint32_t i = 0; i < most; i++) {
		const vdp1_cmdt_t * const cmdt = (scene && (at >= _counts[0])) ? &_cmdts[1][at - _counts[0]] : &_cmdts[0][at];

		// The scene's own command draws nothing
		if ((cmdt->cmd_ctrl & 0x4000) == 0) {
			drawn->cmdts[drawn->count] = cmdt;
			drawn->count++;
		}

		if (!scene && (at == _list.last)) {
			return;
		}

		at = (cmdt->cmd_link >> LINK_SHIFT) - FIRST_PLACE;

		if (at >= most) {
			return;
		}
	}
}

uint32_t
figure_hash(const figure_drawn_t *drawn)
{
	uint32_t hash = 0x811C9DC5UL;

	for (uint32_t i = 0; i < drawn->count; i++) {
		const vdp1_cmdt_t * const c = drawn->cmdts[i];
		const bool textured = (c->cmd_ctrl & 0xF) != CTRL_POLYGON;
		const uint16_t words[] = {
			c->cmd_ctrl & 0xF, c->cmd_pmod, c->cmd_colr, textured ? c->cmd_srca : 0, textured ? c->cmd_size : 0,
			c->cmd_xa, c->cmd_ya, c->cmd_xb, c->cmd_yb, c->cmd_xc, c->cmd_yc, c->cmd_xd, c->cmd_yd
		};

		for (uint32_t k = 0; k < (sizeof(words) / sizeof(words[0])); k++) {
			hash = (hash ^ words[k]) * 0x01000193UL;
		}
	}

	return hash;
}
