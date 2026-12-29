/**
 *    Name:         loose.c
 *    Description:  A loose quad and sprite of mic3d/bones.h (#1190) on the PC against a model of one face with the same
 *                  corners, which the header says they are placed as: the same command. And points projected once
 *                  (bones_points_project) with the quads of four of them, against a model of one bone with those points
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    loose          the places cross the near side, each edge of the screen and the limit of a corner
 *    loose control  the control: the quad's and the sprite's place a dot to the right of the model's, and one of the
 *                   shared points a dot to the right. It must fail
 *
 *    The quad goes with cameras whose turn has only ones: there, a corner that the camera takes to the eye and a model's
 *    point added to its place are the same number. A turned sprite goes with any camera and turn, as its arithmetic is a
 *    model's.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mic3d/bones.h>

#define ONE		BONES_TURN_ONE
#define DOT		(1 << 8)
#define SCALED		0x0001
#define DISTORTED	0x0002
#define JUMP		0x1000
// Flips and a zoom point, which a sprite has to keep and to clear
#define FLIPS		0x0030
#define ZOOM_POINT	0x0B00
#define CHARACTER	0x0550
#define SIZE		0x0210
#define BANK		0x1230

#define COUNT(a)	(sizeof(a) / sizeof(*(a)))

static uint32_t _model_room[BONES_ROOM_SIZE(1, 4, 1) / sizeof(uint32_t)];
static uint32_t _scene_rooms[BONES_SCENE_WORKERS][BONES_SCENE_ROOM_SIZE(1, 4, 4) / sizeof(uint32_t)];
static bones_scene_item_t _items[1];
static vdp1_cmdt_t _scene_cmdts[BONES_SCENE_WORKERS][8];
static bones_scene_t _scene;

static uint32_t _checks, _failures, _seen, _off, _behind, _past, _scaled, _distorted;
static int32_t _moved;
// The failures of the quads of points, apart from the others
static uint32_t _points_failures;

static void
_fail(const char *what, const int32_t place[3], uint32_t camera, uint32_t turn)
{
	if (_failures++ < 12) {
		printf("  %s: camera %u, turn %u, place %d %d %d\n", what, camera, turn, place[0] / DOT, place[1] / DOT, place[2] / DOT);
	}
}

static const bones_camera_t _cameras[] = {
	// Unturned, and rolled a quarter turn with the eye elsewhere: the two with only ones
	{ .turn = BONES_TURN_IDENTITY, .centre_x = 160, .centre_y = 112, .focal = 256, .near = 32, .half_width = 160,
		.half_height = 112 },
	{ .turn = { { { 0, -ONE, 0 }, { ONE, 0, 0 }, { 0, 0, ONE } } }, .x = 25 * DOT, .y = -40 * DOT, .z = -60 * DOT,
		.centre_x = 150, .centre_y = 100, .focal = 200, .near = 24, .half_width = 150, .half_height = 100 },
	// Wider than high, and looking down and to a side
	{ .turn = { { { 0x5555, 0, 0 }, { 0, ONE, 0 }, { 0, 0, ONE } } }, .centre_x = 160, .centre_y = 112, .focal = 256,
		.near = 32, .half_width = 160, .half_height = 112 },
	{ .turn = { { { 14189, 0, -8192 }, { -4096, 14189, -7094 }, { 7094, 8192, 12288 } } }, .x = 100 * DOT, .y = -80 * DOT,
		.z = 30 * DOT, .centre_x = 160, .centre_y = 112, .focal = 256, .near = 32, .half_width = 160, .half_height = 112 }
};

#define UNIT_CAMERAS	2
#define WIDE		2	/* unturned too: a sprite that faces it is a model with no turn */

static const bones_turn_t _turns[] = {
	BONES_TURN_IDENTITY,
	{ { { 14189, -8192, 0 }, { 8192, 14189, 0 }, { 0, 0, ONE } } },		// 30 degrees about z
	{ { { 8192, 0, 14189 }, { 0, ONE, 0 }, { -14189, 0, 8192 } } }		// 60 about y
};

// A model's face: the corners from its place, in dots
static const int8_t _sprite_corners[4][3] = { { -12, -9, 0 }, { 11, -9, 0 }, { 11, 14, 0 }, { -12, 14, 0 } };
static const int8_t _quad_corners[4][3] = { { -20, -12, 0 }, { 18, -14, 9 }, { 22, 16, -5 }, { -17, 13, 3 } };

static bool
_is_same(const vdp1_cmdt_t *a, const vdp1_cmdt_t *b)
{
	return (a->cmd_pmod == b->cmd_pmod) && (a->cmd_colr == b->cmd_colr) && (a->cmd_srca == b->cmd_srca) &&
	    (a->cmd_size == b->cmd_size) && (memcmp(&a->cmd_xa, &b->cmd_xa, 8 * sizeof(int16_t)) == 0);
}

static bool
_is_upright(const vdp1_cmdt_t *c)
{
	return (c->cmd_ya == c->cmd_yb) && (c->cmd_yc == c->cmd_yd) && (c->cmd_xa == c->cmd_xd) && (c->cmd_xb == c->cmd_xc) &&
	    (c->cmd_xc >= c->cmd_xa) && (c->cmd_yc >= c->cmd_ya);
}

static bool
_is_past(const bones_camera_t *camera, const vdp1_cmdt_t *c)
{
	const int16_t * const at = &c->cmd_xa;

	for (uint32_t i = 0; i < 4; i++) {
		if ((abs(at[2 * i] - camera->centre_x) >= BONES_DOTS_MAX) || (abs(at[(2 * i) + 1] - camera->centre_y) >= BONES_DOTS_MAX)) {
			return true;
		}
	}

	return false;
}

// One place with one camera and turn: a sprite, turned or facing (turn NULL), or a quad
static void
_place_check(uint32_t c, uint32_t t, const int32_t place[3], bool quad, bool facing)
{
	const bones_camera_t * const camera = &_cameras[c];
	const int8_t (* const from)[3] = quad ? _quad_corners : _sprite_corners;
	static const uint8_t spans[1] = { 4 };
	static const int16_t bones[BONES_BONE_WORDS] = { ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0 };
	static const int8_t normals[4] = { 0 };
	static const bones_face_t faces[1] = { { .points = { 0, 1, 2, 3 }, .flags = BONES_FACE_TWO_SIDED, .texture = 1 } };
	static const bones_texture_t textures[1] = { { .place = 0, .size = SIZE } };
	int16_t points[12];
	int32_t corners[4][3];

	for (uint32_t i = 0; i < 4; i++) {
		for (uint32_t k = 0; k < 3; k++) {
			points[(i * 3) + k] = from[i][k] * DOT;
			corners[i][k] = place[k] + (from[i][k] * DOT) + ((k == 0) ? _moved : 0);
		}
	}

	const bones_mesh_t mesh = {
		.points = points, .spans = spans, .faces = faces, .normals = normals, .bones = bones, .textures = textures,
		.points_count = 4, .faces_count = 1, .bones_count = 1
	};
	static const int16_t light[4] = { 0 };
	const bones_pose_t pose = {
		.mesh = &mesh, .light = light, .x = place[0], .y = place[1], .z = place[2], .turn = _turns[t],
		.scale = { BONES_ONE, BONES_ONE, BONES_ONE }, .ratio = BONES_ONE, .shapes = BONES_SHAPES_ALL, .bank = BANK,
		.character = CHARACTER
	};
	const bones_room_t room = { .memory = _model_room, .size = sizeof(_model_room) };
	const vdp1_cmdt_t template = {
		.cmd_ctrl = quad ? DISTORTED : (ZOOM_POINT | FLIPS), .cmd_pmod = 0x0080, .cmd_colr = BANK, .cmd_srca = CHARACTER,
		.cmd_size = SIZE
	};
	const int32_t moved[3] = { place[0] + _moved, place[1], place[2] };
	const bones_box_t box = { -12 * DOT, -9 * DOT, 11 * DOT, 14 * DOT };
	const bones_turn_t * const turn = facing ? NULL : &_turns[t];
	vdp1_cmdt_t alone, built = template;
	int32_t far = 0;

	_checks++;

	// The model alone leaves out a face with a corner nearer than the near side, and nothing else here
	const uint32_t ahead = bones_model_build(&room, &alone, camera, &pose, NULL);
	const bool placed = quad ? bones_quad_build(&built, camera, corners, &far) :
	    bones_sprite_build(&built, camera, moved, turn, &box, &far);

	const uint32_t most[BONES_SCENE_WORKERS] = { 8, 8 };
	bones_scene_begin(&_scene, camera, (vdp1_cmdt_t *[BONES_SCENE_WORKERS]){ _scene_cmdts[0], _scene_cmdts[1] }, most);
	bones_scene_work_t * const work = bones_scene_work_begin(&_scene, 0);

	if (ahead != 0) {
		(void)bones_scene_model_add(work, &pose, false);
	}

	const uint32_t drawn = bones_scene_count_get(&_scene, 0) - 1;
	const bool added = quad ? bones_scene_quad_add(work, &template, corners) :
	    bones_scene_sprite_add(work, &template, moved, turn, &box);

	// A model takes a corner past the limit to it
	const bool past = (ahead != 0) && _is_past(camera, &alone);
	const bool expected = (drawn != 0) && !past;

	_behind += (ahead == 0);
	_past += past;
	_off += (ahead != 0) && !past && (drawn == 0);
	_seen += expected;

	if (placed != expected) {
		_fail(expected ? "left out" : "not left out", place, c, t);

		return;
	}

	if (added != placed) {
		_fail("the scene's form says otherwise", place, c, t);

		return;
	}

	if (!placed) {
		if (memcmp(&built, &template, sizeof(built)) != 0) {
			_fail("left out, and its command changed", place, c, t);
		}

		return;
	}

	const vdp1_cmdt_t * const model = &_scene_cmdts[0][1], * const loose = &_scene_cmdts[0][2];
	const bool upright = _is_upright(model);
	const uint16_t ctrl = quad ? DISTORTED : (FLIPS | (upright ? SCALED : DISTORTED));

	if (!_is_same(model, &built) || !_is_same(model, loose)) {
		_fail("another command", place, c, t);
	}

	if ((built.cmd_ctrl != ctrl) || (loose->cmd_ctrl != (ctrl | JUMP))) {
		_fail("another CMDCTRL", place, c, t);
	}

	_scaled += !quad && upright;
	_distorted += !quad && !upright;

	// The mean of its corners, as the eye has them
	if (c < UNIT_CAMERAS) {
		int32_t sum = 0;

		for (uint32_t i = 0; i < 4; i++) {
			int32_t eye[3];

			bones_camera_place_get(eye, camera, place[0] + (from[i][0] * DOT), place[1] + (from[i][1] * DOT),
			    place[2] + (from[i][2] * DOT));
			sum += eye[2];
		}

		if ((t == 0) && (far != (sum / 4))) {
			_fail("another far", place, c, t);
		}
	}
}

// A sprite facing a turned camera has no model that is exactly it: it is upright, as wide as its distance says
static void
_facing_check(void)
{
	const bones_camera_t * const camera = &_cameras[3];
	const bones_box_t box = { -40 * DOT, -30 * DOT, 40 * DOT, 30 * DOT };

	for (int32_t x = -200; x <= 200; x += 50) {
		for (int32_t z = 200; z <= 900; z += 100) {
			const int32_t place[3] = { x * DOT, 0, z * DOT };
			vdp1_cmdt_t cmdt = { 0 };
			int32_t far, eye[3];

			bones_camera_place_get(eye, camera, place[0], place[1], place[2]);
			_checks++;

			if (!bones_sprite_build(&cmdt, camera, place, NULL, &box, &far)) {
				continue;
			}

			const int32_t wide = (80 * camera->focal * 16) / eye[2], high = (60 * camera->focal * 16) / eye[2];

			if ((cmdt.cmd_ctrl != SCALED) || !_is_upright(&cmdt) || (abs((cmdt.cmd_xc - cmdt.cmd_xa) - wide) > 1) ||
			    (abs((cmdt.cmd_yc - cmdt.cmd_ya) - high) > 1) || (far != eye[2])) {
				_fail("facing a turned camera", place, 3, 0);
			}
		}
	}
}

// ---- Points projected once, and quads of four of them

#define MARK_FAR	0x0111
#define MARK_NEAR	0x0222
// A scene's steps, in 1/16 of a dot: of two dots up to 1,024 dots from the eye, and of sixteen from there on
#define STEP_NEAR	(2 * 16)
#define STEP_FAR	(16 * 16)
#define FAR_FROM	(1024 * 16)
// From here on all are one step, the last
#define FURTHEST_STEP	(9216 * 16)

static uint32_t _quads, _quads_seen, _quads_off, _quads_near, _clockwise, _counterclockwise, _clamped, _ordered;

static bones_scene_work_t *
_work_begin(const bones_camera_t *camera)
{
	const uint32_t most[BONES_SCENE_WORKERS] = { 8, 8 };

	bones_scene_begin(&_scene, camera, (vdp1_cmdt_t *[BONES_SCENE_WORKERS]){ _scene_cmdts[0], _scene_cmdts[1] }, most);

	return bones_scene_work_begin(&_scene, 0);
}

// The quad goes between a command a step further than its depth should be and one a step nearer. Each is added so that, at
// the same step as the quad, the order would be the other one.
static bool
_is_between(const bones_camera_t *camera, const bones_point_t *p, uint32_t options, int32_t offset)
{
	int32_t sum = 0, furthest = 0;

	for (uint32_t i = 0; i < 4; i++) {
		sum += p[i].z;
		furthest = (p[i].z > furthest) ? p[i].z : furthest;
	}

	const int32_t far = (((options & BONES_QUAD_FURTHEST) != 0) ? furthest : (sum / 4)) + offset;
	const int32_t step = ((far + STEP_FAR) >= FAR_FROM) ? STEP_FAR : STEP_NEAR;
	const vdp1_cmdt_t further = { .cmd_colr = MARK_FAR }, nearer = { .cmd_colr = MARK_NEAR }, quad = { .cmd_colr = BANK };

	// No command can be a step to one side there
	if ((far < step) || ((far + step) >= FURTHEST_STEP)) {
		return true;
	}

	bones_scene_work_t * const work = _work_begin(camera);
	uint32_t counts[BONES_SCENE_WORKERS];

	// The link goes through both workers' chains
	(void)bones_scene_work_begin(&_scene, 1);

	(void)bones_scene_cmdt_add(work, &further, far + step);

	if (!bones_scene_points_quad_add(work, &quad, &p[0], &p[1], &p[2], &p[3], options, offset)) {
		return false;
	}

	(void)bones_scene_cmdt_add(work, &nearer, far - step);
	(void)bones_scene_link(&_scene, 0, 16, counts);
	_ordered++;

	const vdp1_cmdt_t *c = _scene_cmdts[0];
	static const uint16_t order[3] = { MARK_FAR, BANK, MARK_NEAR };

	for (uint32_t i = 0; i < 3; i++) {
		c = &_scene_cmdts[0][c->cmd_link >> 2];

		if (c->cmd_colr != order[i]) {
			return false;
		}
	}

	return true;
}

// Four points of one bone, at scale times their size. gain: the bone's turn that many times longer and the points that
// many times shorter, which is the same: scale times gain stays under a turn of 128.0
static void
_points_check(uint32_t c, uint32_t t, const int32_t place[3], int32_t scale, int32_t gain)
{
	const bones_camera_t * const camera = &_cameras[c];
	static const uint8_t spans[1] = { 4 };
	static const int16_t bones[BONES_BONE_WORDS] = { ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0 };
	static const int8_t normals[4] = { 0 };
	static const bones_face_t two_sided[1] = { { .points = { 0, 1, 2, 3 }, .flags = BONES_FACE_TWO_SIDED, .texture = 1 } };
	static const bones_face_t one_sided[1] = { { .points = { 0, 1, 2, 3 }, .texture = 1 } };
	static const bones_texture_t textures[1] = { { .place = 0, .size = SIZE } };
	int16_t points[12], shorter[12];

	for (uint32_t i = 0; i < 4; i++) {
		for (uint32_t k = 0; k < 3; k++) {
			points[(i * 3) + k] = _quad_corners[i][k] * DOT;
			shorter[(i * 3) + k] = (_quad_corners[i][k] * DOT) / gain;
		}
	}

	shorter[0] += _moved / gain;

	bones_mesh_t mesh = {
		.points = points, .spans = spans, .faces = two_sided, .normals = normals, .bones = bones, .textures = textures,
		.points_count = 4, .faces_count = 1, .bones_count = 1
	};
	static const int16_t light[4] = { 0 };
	const bones_pose_t pose = {
		.mesh = &mesh, .light = light, .x = place[0], .y = place[1], .z = place[2], .turn = _turns[t],
		.scale = { scale * BONES_ONE, scale * BONES_ONE, scale * BONES_ONE }, .ratio = BONES_ONE, .shapes = BONES_SHAPES_ALL,
		.bank = BANK, .character = CHARACTER
	};
	const bones_room_t room = { .memory = _model_room, .size = sizeof(_model_room) };
	const vdp1_cmdt_t template = {
		.cmd_ctrl = FLIPS | DISTORTED, .cmd_pmod = 0x0080, .cmd_colr = BANK, .cmd_srca = CHARACTER, .cmd_size = SIZE
	};
	bones_turn_t seen;
	int32_t turn[3][3], from[3];

	// The model's bone as the header says bones_bone_set takes it: its turns, and two bits less
	bones_turn_multiply(&seen, &camera->turn, &pose.turn);
	bones_camera_place_get(from, camera, place[0], place[1], place[2]);

	for (uint32_t r = 0; r < 3; r++) {
		for (uint32_t k = 0; k < 3; k++) {
			turn[r][k] = ((seen.m[r][k] * scale) & ~3) * 4 * gain;
		}
	}

	bones_bone_t bone;
	bones_point_t p[4];
	vdp1_cmdt_t alone;

	bones_bone_set(&bone, turn, from);
	bones_points_project(p, camera, &bone, shorter, 4);
	_quads++;

	const uint32_t ahead = bones_model_build(&room, &alone, camera, &pose, NULL);
	bones_scene_work_t * const work = _work_begin(camera);

	if (ahead != 0) {
		(void)bones_scene_model_add(work, &pose, false);
	}

	const uint32_t drawn = bones_scene_count_get(&_scene, 0) - 1;
	const bool added = bones_scene_points_quad_add(work, &template, &p[0], &p[1], &p[2], &p[3], 0, 0);

	_quads_near += (ahead == 0);
	_quads_off += (ahead != 0) && (drawn == 0);

	if (added != (drawn != 0)) {
		_fail(added ? "a quad of points not left out" : "a quad of points left out", place, c, t);

		return;
	}

	for (uint32_t i = 0; i < 4; i++) {
		if (p[i].z < (camera->near * 16)) {
			continue;
		}

		bones_point_t again = { .x = p[i].x, .y = p[i].y, .z = p[i].z };

		bones_point_project(&again, camera);

		if ((again.across != p[i].across) || (again.down != p[i].down)) {
			_fail("a point projected alone", place, c, t);
		}
	}

	if (!added) {
		return;
	}

	const vdp1_cmdt_t * const model = &_scene_cmdts[0][1], * const quad = &_scene_cmdts[0][2];

	_quads_seen++;
	_clamped += _is_past(camera, model);

	if (!_is_same(model, quad) || (quad->cmd_ctrl != (FLIPS | DISTORTED | JUMP))) {
		_fail("a quad of points: another command", place, c, t);

		return;
	}

	const int32_t area = ((p[2].across - p[0].across) * (p[3].down - p[1].down)) -
	    ((p[2].down - p[0].down) * (p[3].across - p[1].across));
	const bool clockwise = bones_scene_points_quad_add(work, &template, &p[0], &p[1], &p[2], &p[3],
	    BONES_QUAD_CULL_CLOCKWISE, 0);
	const bool counterclockwise = bones_scene_points_quad_add(work, &template, &p[0], &p[1], &p[2], &p[3],
	    BONES_QUAD_CULL_COUNTERCLOCKWISE, 0);

	_clockwise += (area > 0);
	_counterclockwise += (area < 0);

	if ((clockwise != (area <= 0)) || (counterclockwise != (area >= 0))) {
		_fail("a side culled", place, c, t);
	}

	// A model's face with one side goes counterclockwise on the screen where it is seen
	mesh.faces = one_sided;

	if ((area != 0) && ((bones_model_build(&room, &alone, camera, &pose, NULL) != 0) != clockwise)) {
		_fail("a side that isn't a model's", place, c, t);
	}

	static const int32_t offsets[] = { 0, 40 * 16, -(8 * 16), 6560 * 16 };

	for (uint32_t i = 0; i < COUNT(offsets); i++) {
		if (!_is_between(camera, p, 0, offsets[i]) || !_is_between(camera, p, BONES_QUAD_FURTHEST, offsets[i])) {
			_fail("a quad of points at another depth", place, c, t);
		}
	}
}

int
main(int argc, char **argv)
{
	// Parts of half the picture's width at a place's distance: past each edge, on it and inside; and far past the limit
	static const int32_t across[] = { -900, -135, -105, -100, -95, -50, 0, 50, 95, 100, 105, 135, 900 };
	static const int32_t away[] = { 10, 30, 33, 45, 64, 200, 256, 700, 3000 };

	_moved = ((argc > 1) && (strcmp(argv[1], "control") == 0)) ? DOT : 0;

	if (!bones_scene_init(&_scene, &(const bones_scene_config_t){
		.rooms = { { _scene_rooms[0], sizeof(_scene_rooms[0]) }, { _scene_rooms[1], sizeof(_scene_rooms[1]) } },
		.bones_max = 1, .points_max = 4, .near_points_max = 4, .items = _items, .items_max = 1 })) {
		printf("no scene\n");

		return 2;
	}

	for (uint32_t c = 0; c < COUNT(_cameras); c++) {
		const bones_camera_t * const camera = &_cameras[c];

		for (uint32_t z = 0; z < COUNT(away); z++) {
			for (uint32_t i = 0; i < COUNT(across); i++) {
				for (uint32_t k = 0; k < COUNT(across); k++) {
					const int32_t x = (across[i] * away[z] * camera->half_width) / camera->focal;
					const int32_t y = (across[k] * away[z] * camera->half_height) / camera->focal;
					// Where the eye sees that, roughly: its turn's transpose
					int32_t place[3];

					for (uint32_t a = 0; a < 3; a++) {
						place[a] = (((camera->turn.m[0][a] * x) + (camera->turn.m[1][a] * y)) / 100 +
						    (camera->turn.m[2][a] * away[z])) / (ONE / DOT);
					}

					place[0] += camera->x;
					place[1] += camera->y;
					place[2] += camera->z;

					for (uint32_t t = 0; t < COUNT(_turns); t++) {
						_place_check(c, t, place, false, false);

						const uint32_t before = _failures;

						_points_check(c, t, place, 1, 32);
						_points_check(c, t, place, 8, 8);
						_points_failures += _failures - before;

						// A quad's corners have no turn of their own
						if ((c < UNIT_CAMERAS) && (t == 0)) {
							_place_check(c, t, place, true, false);
						}
					}

					// Facing a camera with no turn is a model with none
					if ((c == 0) || (c == WIDE)) {
						_place_check(c, 0, place, false, true);
					}
				}
			}
		}
	}

	_facing_check();

	printf("loose: %u checks, %u seen (%u scaled, %u distorted), %u off the screen, %u behind the near side, %u past the limit; "
	    "%u differences\n", _checks, _seen, _scaled, _distorted, _off, _behind, _past, _failures);

	printf("points: %u quads, %u seen (%u clockwise, %u counterclockwise, %u with a corner at the limit), %u off the screen, "
	    "%u behind the near side, %u orders\n", _quads, _quads_seen, _clockwise, _counterclockwise, _clamped, _quads_off,
	    _quads_near, _ordered);

	// A kind of place that the set doesn't reach isn't checked
	if ((_moved == 0) && ((_seen == 0) || (_scaled == 0) || (_distorted == 0) || (_off == 0) || (_behind == 0) || (_past == 0) ||
	    (_quads_seen == 0) || (_clockwise == 0) || (_counterclockwise == 0) || (_clamped == 0) || (_quads_off == 0) ||
	    (_quads_near == 0) || (_ordered == 0))) {
		printf("loose: the places miss one of those\n");

		return 1;
	}

	// The control has to fail in both
	if (_moved != 0) {
		return ((_points_failures != 0) && (_failures != _points_failures)) ? 1 : 0;
	}

	return (_failures != 0) ? 1 : 0;
}
