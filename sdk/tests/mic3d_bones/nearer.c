/**
 *    Name:         nearer.c
 *    Description:  BONES_FACE_NEARER() counts in a scene as it does alone (#1266): two faces whose order only the flag
 *                  decides, F, which is further and has it, and P. F is drawn over P, every command of its after every one
 *                  of P's, in each way that makes commands; with the flag taken off, it isn't, which shows that nothing else
 *                  put it there. On the PC, a program of its own; on a console, main.c's, whose faces bones_faces.sx does
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <mic3d/bones.h>

#include "figure.h"

#define DOT			256		// 1.0 of a place, 24.8
#define CMDTS			64
#define FIRST_PLACE		40
// CMDLINK's units of a command table
#define LINK_SHIFT		2
#define DARKEST			8
#define CODE			0x0100
#define BANK			0x0200
#define F_COLOR			1
#define P_COLOR			2
// The pose's place from the eye, in dots: a mesh's point is 16 bits, 8.8, so less than 128 from it
#define POSE_Z			100

enum { WAY_ROW, WAY_LINKED, WAY_MODEL_ADD, WAY_TURNED_ADD, WAYS };

typedef struct nearer_case {
	const char *name;
	// F's corners and P's, x, y and z in dots
	int16_t f[4][3], p[4][3];
	// The flag's dots
	uint8_t dots;
	bool textured;		// F, which then goes in slices
	bool alone;		// none of its corners is nearer than the near side, where a model alone leaves a face out
} nearer_case_t;

static const nearer_case_t _cases[] = {
	{
		// 10 dots further
		.name = "plain", .dots = 20, .alone = true,
		.f = { { -20, -20, 205 }, { 20, -20, 205 }, { 20, 20, 205 }, { -20, 20, 205 } },
		.p = { { -20, -20, 195 }, { 20, -20, 195 }, { 20, 20, 195 }, { -20, 20, 195 } }
	}, {
		// The flag takes it past the eye: the depth stops at the nearest step, and doesn't come round to the furthest
		.name = "limit", .dots = 127, .alone = true,
		.f = { { -20, -20, 70 }, { 20, -20, 70 }, { 20, 20, 70 }, { -20, 20, 70 } },
		.p = { { -20, -20, 68 }, { 20, -20, 68 }, { 20, 20, 68 }, { -20, 20, 68 } }
	}, {
		// Floors whose two near corners are behind the near side, 64
		.name = "cut", .dots = 20,
		.f = { { -30, 20, 40 }, { 30, 20, 40 }, { 30, 20, 200 }, { -30, 20, 200 } },
		.p = { { -30, 20, 30 }, { 30, 20, 30 }, { 30, 20, 190 }, { -30, 20, 190 } }
	}, {
		// A floor whose rows come from 200 to behind the near side, over an upright face at 100: without the flag its
		// furthest slices are under it
		.name = "slices", .dots = 127, .textured = true,
		.f = { { -30, 20, 200 }, { 30, 20, 200 }, { 30, 20, 40 }, { -30, 20, 40 } },
		.p = { { -30, 0, 100 }, { 30, 0, 100 }, { 30, 40, 100 }, { -30, 40, 100 } }
	}
};

static const char * const _way_names[WAYS] = { "row", "linked", "model_add", "turned_add" };

static const bones_camera_t _camera = {
	.turn = BONES_TURN_IDENTITY, .centre_x = 160, .centre_y = 112, .focal = 256, .near = 64, .half_width = 160, .half_height = 112
};

static const int16_t _bones[BONES_BONE_WORDS] = { BONES_TURN_ONE, 0, 0, 0, 0, BONES_TURN_ONE, 0, 0, 0, 0, BONES_TURN_ONE, 0 };
// A shade of 12 for all, and no light
static const int16_t _light[4] = { 12 * 256, 0, 0, 0 };
static const uint8_t _spans[1] = { 8 };
static const int8_t _normals[2 * 4];
static const bones_texture_t _textures[1] = { { .place = 0, .size = (1 << 8) | 16 } };

static int16_t _points[8 * 3];
static bones_face_t _faces[2];
static bones_mesh_t _mesh;
static bones_pose_t _pose;

static uint32_t _room[BONES_ROOM_SIZE(1, 8, 2) / sizeof(uint32_t)];
static uint32_t _scene_rooms[2][BONES_SCENE_ROOM_SIZE(1, 8, 8) / sizeof(uint32_t)];
static vdp1_cmdt_t _cmdts[2][CMDTS];
static bones_scene_t _scene;
static bones_scene_item_t _items[1];
// The faces of the commands in the order they are drawn: true for F's
static bool _order[2 * CMDTS];
static uint32_t _order_count;

static void
_mesh_make(const nearer_case_t *c, bool flag)
{
	for (uint32_t i = 0; i < 8; i++) {
		const int16_t * const from = (i < 4) ? c->f[i] : c->p[i - 4];

		for (uint32_t k = 0; k < 3; k++) {
			_points[(i * 3) + k] = (from[k] - ((k == 2) ? POSE_Z : 0)) * DOT;
		}
	}

	for (uint32_t i = 0; i < 2; i++) {
		_faces[i] = (bones_face_t){
			.points = { (i * 4), (i * 4) + 1, (i * 4) + 2, (i * 4) + 3 }, .color = (i == 0) ? F_COLOR : P_COLOR,
			.flags = BONES_FACE_TWO_SIDED
		};
	}

	if (flag) {
		_faces[0].flags |= BONES_FACE_NEARER(c->dots);
	}

	if (c->textured) {
		_faces[0].color = 0;
		_faces[0].texture = 1;
	}

	_mesh = (bones_mesh_t){
		.points = _points, .spans = _spans, .faces = _faces, .normals = _normals, .bones = _bones, .textures = _textures,
		.points_count = 8, .faces_count = 2, .bones_count = 1
	};
	_pose = (bones_pose_t){
		.mesh = &_mesh, .light = _light, .z = POSE_Z * DOT, .turn = BONES_TURN_IDENTITY, .scale = { BONES_ONE, BONES_ONE, BONES_ONE },
		.ratio = BONES_ONE, .shapes = BONES_SHAPES_ALL, .code = CODE, .bank = BANK, .darkest = DARKEST, .mode = 0x0100,
		.depth_shift = 1
	};
}

static void
_command_take(const vdp1_cmdt_t *cmdt)
{
	const bool textured = (cmdt->cmd_ctrl & 0xF) != 4;

	_order[_order_count] = textured || (cmdt->cmd_colr == (CODE + (F_COLOR * (BONES_SHADES - DARKEST)) + 4));
	_order_count++;
}

static void
_model_item(bones_scene_work_t *work, const void *what, uint32_t ground)
{
	(void)bones_scene_model_add(work, what, ground != 0);
}

static void
_turned_item(bones_scene_work_t *work, const void *what, uint32_t ground)
{
	// The bone of the pose as the eye sees it: the identity, and the pose's place in 1/16 of a dot
	static const int32_t turn[3][3] = { { 0x10000, 0, 0 }, { 0, 0x10000, 0 }, { 0, 0, 0x10000 } };
	static const int32_t place[3] = { 0, 0, POSE_Z * 16 };

	bones_bone_set(bones_scene_bones_get(work), turn, place);
	(void)bones_scene_turned_add(work, what, ground != 0);
}

static void
_draw(uint32_t way, bool ground)
{
	const bones_room_t room = { .memory = _room, .size = sizeof(_room) };

	_order_count = 0;

	if (way == WAY_ROW) {
		const uint32_t count = bones_model_build(&room, _cmdts[0], &_camera, &_pose, NULL);

		for (uint32_t i = 0; i < count; i++) {
			_command_take(&_cmdts[0][i]);
		}

		return;
	}

	if (way == WAY_LINKED) {
		bones_list_t list;

		bones_model_linked_build(&room, _cmdts[0], &_camera, &_pose, FIRST_PLACE, &list);

		for (uint32_t i = 0, at = list.first; i < list.count; i++) {
			_command_take(&_cmdts[0][at]);
			at = (_cmdts[0][at].cmd_link >> LINK_SHIFT) - FIRST_PLACE;
		}

		return;
	}

	uint32_t counts[BONES_SCENE_WORKERS];

	bones_scene_begin(&_scene, &_camera, (vdp1_cmdt_t *[BONES_SCENE_WORKERS]){ _cmdts[0], _cmdts[1] },
		(const uint32_t[BONES_SCENE_WORKERS]){ CMDTS, CMDTS });
	(void)bones_scene_item_add(&_scene, (way == WAY_MODEL_ADD) ? _model_item : _turned_item, &_pose, ground);
	(void)bones_scene_work_begin(&_scene, 0);
	(void)bones_scene_work_begin(&_scene, 1);
	bones_scene_work(&_scene, 0);

	const uint32_t most = bones_scene_link(&_scene, FIRST_PLACE, 2 * CMDTS, counts) - FIRST_PLACE;

	for (uint32_t i = 0, at = 0; (i < most) && (at < most); i++) {
		const vdp1_cmdt_t * const cmdt = (at >= counts[0]) ? &_cmdts[1][at - counts[0]] : &_cmdts[0][at];

		// The scene's own command draws nothing
		if ((cmdt->cmd_ctrl & 0x4000) == 0) {
			_command_take(cmdt);
		}

		at = (cmdt->cmd_link >> LINK_SHIFT) - FIRST_PLACE;
	}
}

// Both are drawn, and every one of F's after every one of P's
static bool
_is_f_over(uint32_t *f_count)
{
	uint32_t f = 0, p = 0;
	bool over = true;

	for (uint32_t i = 0; i < _order_count; i++) {
		if (_order[i]) {
			f++;
		} else {
			p++;
			over = over && (f == 0);
		}
	}

	*f_count = f;

	return over && (f != 0) && (p != 0);
}

uint32_t
nearer_check(uint32_t *checks)
{
	const bones_scene_config_t config = {
		.rooms = { { _scene_rooms[0], sizeof(_scene_rooms[0]) }, { _scene_rooms[1], sizeof(_scene_rooms[1]) } },
		.bones_max = 1, .points_max = 8, .near_points_max = 8, .items = _items, .items_max = 1
	};
	uint32_t right = 0;

	(void)bones_scene_init(&_scene, &config);
	*checks = 0;

	for (uint32_t n = 0; n < (sizeof(_cases) / sizeof(_cases[0])); n++) {
		const nearer_case_t * const c = &_cases[n];

		for (uint32_t way = c->alone ? WAY_ROW : WAY_MODEL_ADD; way < WAYS; way++) {
			// A ground is a scene's. A slice's furthest corner is what the flag is checked against already
			for (uint32_t ground = 0; ground <= (((way >= WAY_MODEL_ADD) && !c->textured) ? 1 : 0); ground++) {
				uint32_t f_count;

				_mesh_make(c, true);
				_draw(way, ground != 0);
				bool ok = _is_f_over(&f_count) && (!c->textured || (f_count > 1));

				_mesh_make(c, false);
				_draw(way, ground != 0);
				ok = !_is_f_over(&f_count) && (f_count != 0) && ok;

				(*checks)++;

				if (ok) {
					right++;
				} else {
					printf("nearer %s, %s%s: wrong order\n", c->name, _way_names[way], (ground != 0) ? ", ground" : "");
				}
			}
		}
	}

	return right;
}

#if !defined(__sh__)
int
main(void)
{
	uint32_t checks;
	const uint32_t right = nearer_check(&checks);

	printf("nearer %lu of %lu\n", (unsigned long)right, (unsigned long)checks);

	return (right == checks) ? 0 : 1;
}
#endif
