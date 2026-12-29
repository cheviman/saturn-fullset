/**
 *    Name:         bones.c
 *    Description:  A model of bones turned as it is drawn, alone, as VDP1 commands in the program's memory (#1162): what
 *                  mic3d/bones.h states of the turns, the poses, a model's build and a loose quad's or sprite's (#1190);
 *                  bones_scene.c has the scene
 *    Version:      0.3.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Taken from a port of the author's, where it drew the characters at 60 pictures a second, and made general: the
 *    memory is the caller's, as long as its model.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <cpu/divu.h>

#include <mic3d/mac_row.h>

#include "bones_internal.h"

// A model alone's faces are told apart in these steps of its depth.
#define DEPTH_STEPS		128
// The point's three numbers and one to spare, at a room's start.
#define POINT_BYTES		16
// What a turn of 2.14 goes up by, over a point's POINT_UP, for a row's high word to be the sum in 1/16 of a dot.
#define ROW_UP			(32 - POINT_UP - (TURN_SHIFT + FINER))

// A room's parts, in this order: the point, the bones, the dots, the chains, a second set of them, and what each face has.
typedef struct sorting {
	turning_t turning;
	int16_t *first;
	int16_t *second;	// the chains of the faces past the split, or the last command of each depth
	int16_t *next;
	uint16_t *codes;
} sorting_t;

static_assert(BONES_LINKED_ROOM_SIZE(1, 1) == (POINT_BYTES + sizeof(bones_bone_t) + sizeof(dot_t) +
	(2 * DEPTH_STEPS * sizeof(int16_t))));

void
bones_turn_multiply(bones_turn_t *result, const bones_turn_t *a, const bones_turn_t *b)
{
	bones_turn_t t;

	for (uint32_t r = 0; r < 3; r++) {
		for (uint32_t c = 0; c < 3; c++) {
			t.m[r][c] = ((a->m[r][0] * b->m[0][c]) + (a->m[r][1] * b->m[1][c]) + (a->m[r][2] * b->m[2][c])) >> TURN_SHIFT;
		}
	}

	*result = t;
}

void
bones_camera_place_get(int32_t place[3], const bones_camera_t *camera, int32_t x, int32_t y, int32_t z)
{
	const int32_t away[3] = { (x - camera->x) >> FINER, (y - camera->y) >> FINER, (z - camera->z) >> FINER };

	for (uint32_t r = 0; r < 3; r++) {
		const int16_t * const m = camera->turn.m[r];

		// Four bits of the turn less, two before each product and two after: a place 8,192 dots away fits 32
		place[r] = (((away[0] * (m[0] >> 2)) >> 2) + ((away[1] * (m[1] >> 2)) >> 2) +
		    ((away[2] * (m[2] >> 2)) >> 2)) >> 10;
	}
}

void
__bones_turn(bones_bone_t *bones, const bones_camera_t *camera, const bones_pose_t *pose)
{
	const uint32_t words = pose->mesh->bones_count * BONES_BONE_WORDS;
	const int16_t *to = &pose->mesh->bones[pose->frame * words];
	const int16_t *from = &pose->mesh->bones[pose->from * words];
	const int32_t light[3] = { pose->mirror_light ? -pose->light[1] : pose->light[1], pose->light[2], pose->light[3] };
	int32_t turned[3][3], place[3], lit[3];
	bones_turn_t turn;
	// So that a product's high word is the sum shifted down as it has to be: the rest of the 32 goes in the point
	const uint32_t up = ROW_UP + (pose->wide ? BONES_WIDE_SHIFT : 0);

	bones_turn_multiply(&turn, &camera->turn, &pose->turn);
	bones_camera_place_get(place, camera, pose->x, pose->y, pose->z);

	for (uint32_t r = 0; r < 3; r++) {
		for (uint32_t k = 0; k < 3; k++) {
			turned[r][k] = (turn.m[r][k] * pose->scale[k]) >> SCALE_SHIFT;
		}

		// Without the scale, or a bigger model would be lit more
		lit[r] = ((light[0] * turn.m[0][r]) + (light[1] * turn.m[1][r]) + (light[2] * turn.m[2][r])) >> TURN_SHIFT;
	}

	for (uint32_t i = 0; i < pose->mesh->bones_count; i++, to += BONES_BONE_WORDS, from += BONES_BONE_WORDS) {
		bones_bone_t * const b = &bones[i];
		int16_t blend[BONES_BONE_WORDS];
		const int16_t *bone = to;

		if (pose->ratio < BONES_ONE) {
			for (uint32_t k = 0; k < BONES_BONE_WORDS; k++) {
				blend[k] = from[k] + (((to[k] - from[k]) * pose->ratio) >> BLEND_SHIFT);
			}

			bone = blend;
		}

		for (uint32_t r = 0; r < 3; r++) {
			// Two bits less, so that a model eight times its size fits
			const int32_t p = turned[r][0] >> 2, q = turned[r][1] >> 2, s = turned[r][2] >> 2;
			int32_t * const row = b->turn[(r + 1) % 3];

			for (uint32_t k = 0; k < 3; k++) {
				row[k] = (((p * bone[k]) + (q * bone[4 + k]) + (s * bone[8 + k])) >> (TURN_SHIFT - 2)) << up;
			}

			const int32_t from_model = (p * bone[3]) + (q * bone[7]) + (s * bone[11]);

			b->place[r] = place[r] + (pose->wide ? (from_model >> (TURN_SHIFT - 2 + FINER - BONES_WIDE_SHIFT)) :
			    (from_model >> (TURN_SHIFT - 2 + FINER)));
		}

		for (uint32_t k = 0; k < 3; k++) {
			b->light[k] = ((lit[0] * bone[k]) + (lit[1] * bone[4 + k]) + (lit[2] * bone[8 + k])) >> TURN_SHIFT;
		}
	}
}

// So that its products as a place before the perspective fit in 32 bits: it isn't seen, whatever its distance.
static inline int32_t
_across_clamp(int32_t v)
{
	const int32_t most = 0xFFF0;

	return (v > most) ? most : (v < -most) ? -most : v;
}

// What a place's distance divides, for _ratio_get.
static inline uint32_t __always_inline
_focal_get(const bones_camera_t *camera)
{
	return (uint32_t)camera->focal << (RATIO_SHIFT + DOT_SHIFT);
}

// _perspective_get's ratio, once the division of _focal_get by the distance has been set.
static inline int32_t __always_inline
_ratio_get(void)
{
	return cpu_divu_quotient_get() << (32 - 8 - RATIO_SHIFT);
}

// Where the perspective takes a place, x and y in 1/16 of a dot from the centre, to DOT_MOST each.
static inline void __always_inline
_screen_set(int16_t *x, int16_t *y, int32_t across, int32_t down, int32_t ratio)
{
	*x = _dot_clamp(_perspective_get(across, ratio));
	*y = _dot_clamp(_perspective_get(down, ratio));
}

// A point nearer than the near side: as if it was there, and in a scene its place in behind. Not inline, as few are.
static __attribute__((noinline)) void
_near_point_set(dot_t *d, behind_t *behind, int32_t across, int32_t down, int32_t ratio)
{
	if ((behind != NULL) && (behind->count < behind->most)) {
		behind->places[behind->count][0] = _across_clamp(across);
		behind->places[behind->count][1] = _across_clamp(down);
		d->x = behind->count++;
	} else {
		_screen_set(&d->x, &d->y, across, down, ratio);
	}
}

__attribute__((noinline)) bool
__bones_points_turn(const turning_t *t, const bones_camera_t *camera, const bones_mesh_t *mesh, const bones_part_t *part,
    behind_t *behind)
{
	const uint32_t focal = _focal_get(camera);
	const int32_t near = camera->near << DOT_SHIFT;
	const int32_t near_ratio = (focal / near) << (32 - 8 - RATIO_SHIFT);
	const int16_t *p = mesh->points;
	int32_t * const point = t->point;
	const bones_bone_t *b = t->bones;
	dot_t *d = t->dots;
	bool cut = false;

	const uint32_t points = (part != NULL) ? part->points : 0;

	if (points != 0) {
		p += part->point * 3;
		d += part->point;
	}

	for (uint32_t i = 0; i < mesh->bones_count; i++, b++) {
		const int32_t tx = b->place[0], ty = b->place[1], tz = b->place[2];

		for (uint32_t k = (points != 0) ? points : mesh->spans[i]; k != 0; k--, d++) {
			const int32_t *row = b->turn[0];

			point[0] = *p++ << POINT_UP;
			point[1] = *p++ << POINT_UP;
			point[2] = *p++ << POINT_UP;

			const int32_t far = mac_row_high(&row, point) + tz;

			d->z = far;

			if (far < near) {
				const int32_t across = mac_row_high(&row, point) + tx;

				_near_point_set(d, behind, across, mac_row_high(&row, point) + ty, near_ratio);
				cut = true;

				continue;
			}

			// The division goes on beside what follows, 39 cycles
			cpu_divu_32_32_set(focal, far);

			const int32_t across = mac_row_high(&row, point) + tx;
			const int32_t down = mac_row_high(&row, point) + ty;
			const int32_t ratio = _ratio_get();

			_screen_set(&d->x, &d->y, across, down, ratio);
		}
	}

	return cut;
}

// The room's parts for this mesh. faces: 0 for a linked model, which has none of theirs.
static void
_room_set(sorting_t *s, const bones_room_t *room, const bones_mesh_t *mesh, uint32_t faces)
{
	uint8_t * const memory = room->memory;

	assert(memory != NULL);
	assert(((uintptr_t)memory & 3) == 0);
	assert(room->size >= BONES_ROOM_SIZE(mesh->bones_count, mesh->points_count, faces));

	s->turning.point = (int32_t *)memory;
	s->turning.bones = (bones_bone_t *)(memory + POINT_BYTES);
	s->turning.dots = (dot_t *)&s->turning.bones[mesh->bones_count];
	s->first = (int16_t *)&s->turning.dots[mesh->points_count];
	s->second = &s->first[DEPTH_STEPS];
	s->next = &s->second[DEPTH_STEPS];
	s->codes = (uint16_t *)&s->next[faces];
}

// The faces that look at the viewer, each in its depth's chain, with its colour's code. Which side of the split one is on
// goes with where it is, and not with how much nearer it is taken to be.
static void
_faces_sort(const sorting_t *s, const bones_camera_t *camera, const bones_pose_t *pose, bool cut, bool splits)
{
	const dot_t * const dots = s->turning.dots;
	const bones_bone_t * const bones = s->turning.bones;
	const bones_mesh_t * const mesh = pose->mesh;
	int16_t * const chains_first = s->first, * const chains_behind = s->second;
	int16_t * const next = s->next;
	uint16_t * const codes = s->codes;
	const int32_t darkest = pose->darkest, base = pose->light[0], near = camera->near << DOT_SHIFT;
	const uint32_t shift = 2 + DOT_SHIFT + pose->depth_shift;
	// The model's first bone is the middle step
	const int32_t middle = (bones[0].place[2] * 4) - ((DEPTH_STEPS / 2) << shift);
	const int32_t split = splits ? (pose->split * (4 << DOT_SHIFT)) : INT32_MAX;
	const uint32_t first = pose->part.face;
	const uint32_t end = (pose->part.faces != 0) ? (first + pose->part.faces) : mesh->faces_count;
	const bones_face_t *f = &mesh->faces[first];
	const int8_t *n = &mesh->normals[first * NORMAL_NUMBERS];

	memset(chains_first, 0xFF, DEPTH_STEPS * sizeof(*chains_first));

	if (splits) {
		memset(chains_behind, 0xFF, DEPTH_STEPS * sizeof(*chains_behind));
	}

	for (uint32_t i = first; i < end; i++, f++, n += NORMAL_NUMBERS) {
		const dot_t * const a = &dots[f->points[0]];
		const dot_t * const b = &dots[f->points[1]];
		const dot_t * const c = &dots[f->points[2]];
		const dot_t * const d = &dots[f->points[3]];
		// The diagonals' cross product is twice the quad's area; a triangle repeats its last point
		const int32_t twice = ((c->x - a->x) * (d->y - b->y)) - ((c->y - a->y) * (d->x - b->x));
		const int32_t area = pose->mirrored ? -twice : twice;

		if (((area >= 0) && ((f->flags & BONES_FACE_TWO_SIDED) == 0)) || (((pose->shapes >> (f->flags >> 8)) & 1) == 0)) {
			continue;
		}

		if (cut && ((a->z < near) || (b->z < near) || (c->z < near) || (d->z < near))) {
			continue;
		}

		const int32_t shade = _shade_get(base, darkest, bones[f->bone].light, n, area >= 0);
		// Four times the dots nearer that its flags say, which are twice there
		const int32_t nearer = (f->flags & BONES_FACE_NEARER(~0)) << (1 + DOT_SHIFT);
		const int32_t mean = a->z + b->z + c->z + d->z;
		int16_t * const chains = (mean > split) ? chains_behind : chains_first;
		int32_t depth = (mean - middle - nearer) >> shift;

		if (depth < 0) {
			depth = 0;
		} else if (depth >= DEPTH_STEPS) {
			depth = DEPTH_STEPS - 1;
		}

		codes[i] = _code_get(pose, f, shade);
		next[i] = chains[depth];
		chains[depth] = i;
	}
}

// The commands of the faces in these chains, from the furthest. Returns the next one's place.
static vdp1_cmdt_t *
_chains_put(vdp1_cmdt_t *cmdt, const sorting_t *s, const int16_t *chains, const bones_camera_t *camera,
    const bones_pose_t *pose)
{
	const bones_mesh_t * const mesh = pose->mesh;
	const dot_t * const dots = s->turning.dots;
	const int16_t * const next = s->next;
	const uint16_t * const codes = s->codes;
	const int32_t centre_x = camera->centre_x, centre_y = camera->centre_y;
	const uint32_t polygon = PMOD_POLYGON | pose->mode, textured = PMOD_TEXTURE | pose->mode;

	for (int32_t depth = DEPTH_STEPS - 1; depth >= 0; depth--) {
		for (int32_t i = chains[depth]; i >= 0; i = next[i]) {
			const bones_face_t * const f = &mesh->faces[i];
			pair_t * const to = (pair_t *)cmdt;

			// CMDLINK stays as it was: the row is the order
			if (f->texture == 0) {
				cmdt->cmd_ctrl = CTRL_POLYGON;
				to[1] = PAIR(polygon, codes[i]);
			} else {
				const bones_texture_t * const texture = &mesh->textures[f->texture - 1];

				cmdt->cmd_ctrl = CTRL_DISTORTED;
				to[1] = PAIR(textured, codes[i]);
				to[2] = PAIR(pose->character + texture->place, texture->size);
			}

			to[3] = _corner_get(&dots[(int16_t)f->points[0]].x, centre_x, centre_y);
			to[4] = _corner_get(&dots[(int16_t)f->points[1]].x, centre_x, centre_y);
			to[5] = _corner_get(&dots[(int16_t)f->points[2]].x, centre_x, centre_y);
			to[6] = _corner_get(&dots[(int16_t)f->points[3]].x, centre_x, centre_y);
			cmdt++;
		}
	}

	return cmdt;
}

// Not inline in what calls it, where the linker's optimizer puts it: the caller's variables take the loops' registers.
__attribute__((noinline)) uint32_t
bones_model_build(const bones_room_t *room, vdp1_cmdt_t *cmdts, const bones_camera_t *camera, const bones_pose_t *pose,
    uint32_t *behind)
{
	const bones_mesh_t * const mesh = pose->mesh;
	sorting_t s;
	vdp1_cmdt_t *cmdt = cmdts;

	assert(mesh->faces_count <= BONES_FACES_MAX);

	_room_set(&s, room, mesh, mesh->faces_count);
	__bones_turn(s.turning.bones, camera, pose);

	const bool cut = __bones_points_turn(&s.turning, camera, mesh, &pose->part, NULL);

	_faces_sort(&s, camera, pose, cut, behind != NULL);

	if (behind != NULL) {
		cmdt = _chains_put(cmdt, &s, s.second, camera, pose);
		*behind = cmdt - cmdts;
	}

	return _chains_put(cmdt, &s, s.first, camera, pose) - cmdts;
}

__attribute__((noinline)) void
bones_model_linked_build(const bones_room_t *room, vdp1_cmdt_t *cmdts, const bones_camera_t *camera,
    const bones_pose_t *pose, uint32_t place, bones_list_t *list)
{
	const bones_mesh_t * const mesh = pose->mesh;
	sorting_t s;

	assert(mesh->faces_count <= BONES_FACES_MAX);

	_room_set(&s, room, mesh, 0);
	__bones_turn(s.turning.bones, camera, pose);

	const bool cut = __bones_points_turn(&s.turning, camera, mesh, NULL, NULL);
	const dot_t * const dots = s.turning.dots;
	const bones_bone_t * const bones = s.turning.bones;
	int16_t * const chains = s.first;
	// The last command of each depth, whose link is the next depth's: s.second, and a register less for the loop
	int16_t * const lasts = &chains[DEPTH_STEPS];
	const int32_t darkest = pose->darkest, base = pose->light[0], near = camera->near << DOT_SHIFT;
	const uint32_t shift = 2 + DOT_SHIFT + pose->depth_shift;
	// As _faces_sort
	const int32_t middle = (bones[0].place[2] * 4) - ((DEPTH_STEPS / 2) << shift);
	const int32_t centre_x = camera->centre_x, centre_y = camera->centre_y;
	const uint32_t polygon = PMOD_POLYGON | pose->mode, textured = PMOD_TEXTURE | pose->mode;
	const bones_face_t *f = mesh->faces;
	const bones_face_t * const end = &f[mesh->faces_count];
	const int8_t *n = mesh->normals;
	pair_t *to = (pair_t *)cmdts;
	uint32_t count = 0;

	memset(chains, 0xFF, DEPTH_STEPS * sizeof(*chains));

	for (; f != end; f++, n += NORMAL_NUMBERS) {
		const dot_t * const a = &dots[(int16_t)f->points[0]];
		const dot_t * const b = &dots[(int16_t)f->points[1]];
		const dot_t * const c = &dots[(int16_t)f->points[2]];
		const dot_t * const d = &dots[(int16_t)f->points[3]];
		// A dot is DOT_MOST from the centre at most: the differences are 16 bits, for the shorter product
		const int32_t twice = ((int16_t)(c->x - a->x) * (int16_t)(d->y - b->y)) -
		    ((int16_t)(c->y - a->y) * (int16_t)(d->x - b->x));
		const int32_t area = pose->mirrored ? -twice : twice;

		if ((area >= 0) && ((f->flags & BONES_FACE_TWO_SIDED) == 0)) {
			continue;
		}

		if (cut && ((a->z < near) || (b->z < near) || (c->z < near) || (d->z < near))) {
			continue;
		}

		const int32_t shade = _shade_get(base, darkest, bones[f->bone].light, n, area >= 0);
		int32_t depth = ((a->z + b->z + c->z + d->z) - middle - ((f->flags & BONES_FACE_NEARER(~0)) << (1 + DOT_SHIFT))) >>
		    shift;

		if (depth < 0) {
			depth = 0;
		} else if (depth >= DEPTH_STEPS) {
			depth = DEPTH_STEPS - 1;
		}

		const int32_t next = chains[depth];
		uint32_t link = 0;

		if (next >= 0) {
			link = (place + next) << LINK_SHIFT;
		} else {
			lasts[depth] = count;
		}

		chains[depth] = count;
		count++;

		if (f->texture == 0) {
			to[0] = PAIR(CTRL_JUMP | CTRL_POLYGON, link);
			to[1] = PAIR(polygon, _code_get(pose, f, shade));
		} else {
			const bones_texture_t * const texture = &mesh->textures[f->texture - 1];

			to[0] = PAIR(CTRL_JUMP | CTRL_DISTORTED, link);
			to[1] = PAIR(textured, _code_get(pose, f, shade));
			to[2] = PAIR(pose->character + texture->place, texture->size);
		}

		to[3] = _corner_get(&a->x, centre_x, centre_y);
		to[4] = _corner_get(&b->x, centre_x, centre_y);
		to[5] = _corner_get(&c->x, centre_x, centre_y);
		to[6] = _corner_get(&d->x, centre_x, centre_y);
		to += sizeof(vdp1_cmdt_t) / sizeof(*to);
	}

	int32_t last = -1;

	list->first = 0;

	for (int32_t depth = DEPTH_STEPS - 1; depth >= 0; depth--) {
		const int32_t first = chains[depth];

		if (first < 0) {
			continue;
		}

		if (last < 0) {
			list->first = first;
		} else {
			cmdts[last].cmd_link = (place + first) << LINK_SHIFT;
		}

		last = lasts[depth];
	}

	list->last = (last < 0) ? 0 : last;
	list->count = count;
}

// Four corners as the eye sees them, x, y and z in 1/16 of a dot, to a command's eight coordinates, by the models'
// projection. False, with the command as it was, for what a loose one is left out for.
static bool
_corners_put(vdp1_cmdt_t *cmdt, const bones_camera_t *camera, int32_t eye[CORNERS][3], int32_t *far)
{
	const uint32_t focal = _focal_get(camera);
	const int32_t near = camera->near << DOT_SHIFT;
	int32_t depth = 0, before = 0, ratio = 0;
	dot_t dots[CORNERS];

	for (uint32_t i = 0; i < CORNERS; i++) {
		const int32_t z = eye[i][2];

		if (z < near) {
			return false;
		}

		// What looks at the eye has its four as far: one division
		if (z != before) {
			cpu_divu_32_32_set(focal, z);
			ratio = _ratio_get();
			before = z;
		}

		const int32_t x = _perspective_get(eye[i][0], ratio), y = _perspective_get(eye[i][1], ratio);

		// A model's point is taken to the limit. A sprite would show another picture: it is left out
		if ((_dot_clamp(x) != x) || (_dot_clamp(y) != y)) {
			return false;
		}

		dots[i] = (dot_t){ .x = x, .y = y, .z = z };
		depth += z;
	}

	if (_is_face_out(camera, &dots[0], &dots[1], &dots[2], &dots[3])) {
		return false;
	}

	// CMDXA to CMDYD, as _chains_put writes them
	pair_t * const to = (pair_t *)cmdt;

	for (uint32_t i = 0; i < CORNERS; i++) {
		to[3 + i] = _corner_get(&dots[i].x, camera->centre_x, camera->centre_y);
	}

	if (far != NULL) {
		*far = depth / CORNERS;
	}

	return true;
}

__attribute__((noinline)) bool
bones_quad_build(vdp1_cmdt_t *cmdt, const bones_camera_t *camera, const int32_t corners[CORNERS][3], int32_t *far)
{
	int32_t eye[CORNERS][3];

	for (uint32_t i = 0; i < CORNERS; i++) {
		bones_camera_place_get(eye[i], camera, corners[i][0], corners[i][1], corners[i][2]);
	}

	return _corners_put(cmdt, camera, eye, far);
}

// A row's length, 2.14, rounded down: a bit of its square root at a time. Three squares of 16 bits fit 32.
static int32_t
_length_get(const int16_t *row)
{
	uint32_t square = (uint32_t)(row[0] * row[0]) + (uint32_t)(row[1] * row[1]) + (uint32_t)(row[2] * row[2]);
	uint32_t root = 0;

	for (uint32_t bit = 1UL << 30; bit != 0; bit >>= 2) {
		if (square >= (root + bit)) {
			square -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
	}

	return root;
}

__attribute__((noinline)) bool
bones_sprite_build(vdp1_cmdt_t *cmdt, const bones_camera_t *camera, const int32_t place[3], const bones_turn_t *turn,
    const bones_box_t *box, int32_t *far)
{
	const int32_t across[CORNERS] = { box->left, box->right, box->right, box->left };
	const int32_t down[CORNERS] = { box->top, box->top, box->bottom, box->bottom };
	// The eye's three rows, by the box's x and y: a bone's turn, with the two bits less that a model's loses (__bones_turn)
	int32_t rows[3][3] = { { 0 } };
	int32_t middle[3], eye[CORNERS][3];

	bones_camera_place_get(middle, camera, place[0], place[1], place[2]);

	if (turn != NULL) {
		bones_turn_t seen;

		bones_turn_multiply(&seen, &camera->turn, turn);

		for (uint32_t r = 0; r < 3; r++) {
			rows[r][0] = (seen.m[r][0] & ~3) << ROW_UP;
			rows[r][1] = (seen.m[r][1] & ~3) << ROW_UP;
		}
	} else {
		// Along the eye's x and y, as much longer or shorter as the camera's rows are
		rows[0][0] = (_length_get(camera->turn.m[0]) & ~3) << ROW_UP;
		rows[1][1] = (_length_get(camera->turn.m[1]) & ~3) << ROW_UP;
	}

	for (uint32_t i = 0; i < CORNERS; i++) {
		const int32_t point[3] = { across[i] << POINT_UP, down[i] << POINT_UP, 0 };
		const int32_t *row = rows[0];

		for (uint32_t r = 0; r < 3; r++) {
			eye[i][r] = middle[r] + mac_row_high(&row, point);
		}
	}

	if (!_corners_put(cmdt, camera, eye, far)) {
		return false;
	}

	// Two corners say a rectangle that is the right way round, which the VDP1 draws quicker (ST-013-R3, 7.5, p.121)
	const bool upright = (cmdt->cmd_ya == cmdt->cmd_yb) && (cmdt->cmd_yc == cmdt->cmd_yd) && (cmdt->cmd_xa == cmdt->cmd_xd) &&
	    (cmdt->cmd_xb == cmdt->cmd_xc) && (cmdt->cmd_xc >= cmdt->cmd_xa) && (cmdt->cmd_yc >= cmdt->cmd_ya);

	cmdt->cmd_ctrl = (cmdt->cmd_ctrl & CTRL_KEPT) | (upright ? CTRL_SCALED : CTRL_DISTORTED);

	return true;
}

void
bones_bone_set(bones_bone_t *bone, const int32_t turn[3][3], const int32_t place[3])
{
	// A bone's rows are z's, x's and y's, each 16.16 and 8 bits up: its high word over a point of 8.8 four bits up is 1/16
	for (uint32_t r = 0; r < 3; r++) {
		for (uint32_t k = 0; k < 3; k++) {
			bone->turn[(r + 1) % 3][k] = turn[r][k] * (1 << (ROW_UP - 2));
		}

		bone->place[r] = place[r];
		bone->light[r] = 0;
	}
}

// __bones_points_turn's rows, division and perspective, keeping the place from the eye that a model's point loses
__attribute__((noinline)) void
bones_points_project(bones_point_t *to, const bones_camera_t *camera, const bones_bone_t *bone, const int16_t *points,
    uint32_t count)
{
	const uint32_t focal = _focal_get(camera);
	const int32_t near = camera->near << DOT_SHIFT;
	const int32_t tx = bone->place[0], ty = bone->place[1], tz = bone->place[2];
	int32_t point[3];

	for (; count != 0; count--, to++) {
		const int32_t *row = bone->turn[0];

		point[0] = *points++ << POINT_UP;
		point[1] = *points++ << POINT_UP;
		point[2] = *points++ << POINT_UP;

		const int32_t far = mac_row_high(&row, point) + tz;
		const bool ahead = far >= near;

		// The division goes on beside what follows
		if (ahead) {
			cpu_divu_32_32_set(focal, far);
		}

		const int32_t across = mac_row_high(&row, point) + tx;
		const int32_t down = mac_row_high(&row, point) + ty;

		to->x = across;
		to->y = down;
		to->z = far;

		if (ahead) {
			_screen_set(&to->across, &to->down, across, down, _ratio_get());
		}
	}
}

void
bones_point_project(bones_point_t *point, const bones_camera_t *camera)
{
	if (point->z >= (camera->near << DOT_SHIFT)) {
		cpu_divu_32_32_set(_focal_get(camera), point->z);
		_screen_set(&point->across, &point->down, point->x, point->y, _ratio_get());
	}
}

void
bones_pose_frame_set(bones_pose_t *pose, uint32_t anim, int32_t frame)
{
	const bones_anim_t * const a = &pose->mesh->anims[anim];
	const uint32_t kept = (uint32_t)(frame >> BLEND_SHIFT) / a->step;
	const int32_t past = frame - (int32_t)((kept * a->step) << BLEND_SHIFT);

	pose->from = a->first + kept;
	pose->frame = pose->from;
	pose->ratio = BONES_ONE;

	if ((a->step > 1) && (past > 0) && (((kept + 1) * a->step) < a->frames)) {
		pose->frame++;
		pose->ratio = past / a->step;
	}
}

void
bones_parts_set(bones_parts_t *parts, const bones_mesh_t *mesh)
{
	const bones_face_t *f = mesh->faces;

	memset(parts, 0, sizeof(*parts));
	parts->known = true;

	for (uint32_t i = 0; i < mesh->faces_count; i++, f++) {
		const uint32_t shape = f->flags >> 8;

		if (shape >= BONES_PARTS) {
			parts->known = false;

			return;
		}

		if (parts->shapes[shape].face_end == 0) {
			parts->shapes[shape].face = i;
			parts->shapes[shape].point = UINT16_MAX;
		}

		parts->shapes[shape].face_end = i + 1;

		for (uint32_t k = 0; k < 4; k++) {
			if (f->points[k] < parts->shapes[shape].point) {
				parts->shapes[shape].point = f->points[k];
			}

			if (f->points[k] >= parts->shapes[shape].point_end) {
				parts->shapes[shape].point_end = f->points[k] + 1;
			}
		}
	}
}

bones_part_t
bones_part_get(const bones_parts_t *parts, const bones_mesh_t *mesh, uint32_t shapes)
{
	uint32_t face = UINT16_MAX, face_end = 0, point = UINT16_MAX, point_end = 0;

	for (uint32_t i = 0; parts->known && (i < BONES_PARTS); i++) {
		if ((((shapes >> i) & 1) == 0) || (parts->shapes[i].face_end == 0)) {
			continue;
		}

		face = (parts->shapes[i].face < face) ? parts->shapes[i].face : face;
		face_end = (parts->shapes[i].face_end > face_end) ? parts->shapes[i].face_end : face_end;
		point = (parts->shapes[i].point < point) ? parts->shapes[i].point : point;
		point_end = (parts->shapes[i].point_end > point_end) ? parts->shapes[i].point_end : point_end;
	}

	if (face_end == 0) {
		return (bones_part_t){ .faces = 0 };
	}

	// With more bones each one's points would have to be looked for
	return (bones_part_t){
		.face = face, .faces = face_end - face, .point = (mesh->bones_count == 1) ? point : 0,
		.points = (mesh->bones_count == 1) ? (point_end - point) : 0
	};
}
