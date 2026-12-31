/**
 *    Name:         bones_scene.c
 *    Description:  A scene of models of bones and loose commands in one order of depth, made by both SH-2s (#1162): what
 *                  mic3d/bones.h states of it. bones.c turns the bones and the points, and bones_faces.sx has the loop of the
 *                  faces for the SH-2
 *    Version:      0.3.1
 *    Created:      29-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The items are a list that both SH-2s take from, the next one each time. Each writes the faces of its items straight
 *    into commands of its own, and chains them by their depth; at the end the commands stay where they are, and the VDP1
 *    goes through them by their links. Until then a command's link is its chain's next, and its last word, which the VDP1
 *    doesn't read, its item's number: in a step of the depth what was added last is drawn first, as if one CPU did it all.
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#if defined(__sh__)
#include <cpu/cache.h>
#endif
#include <cpu/divu.h>

#include "bones_internal.h"

// The depth's steps: of two dots up to NEAR_STEPS of them and of sixteen from there on. A face's depth is four times a
// point's, in 1/16 of a dot.
#define STEPS			BONES_SCENE_STEPS
#define NEAR_STEPS		512
#define NEAR_SHIFT		(2 + DOT_SHIFT + 1)
#define FAR_SHIFT		(NEAR_SHIFT + 3)
// The focal's part that a camera's near side is at least.
#define NEAREST			16
#define POINT_BYTES		16
#define ROOM_ALIGNMENT		8

struct bones_scene_work {
	turning_t turning;
	behind_t behind;
	const bones_camera_t *camera;
	vdp1_cmdt_t *cmdts;
	uint32_t count, most;
	uint32_t number;		// of the item that is being drawn
	uint32_t bones_max, points_max;
	int16_t *first;			// STEPS of them, the furthest first
};

// BONES_SCENE_ROOM_SIZE's 20 pointers: 16 of them for this, and the point.
#define WORK_BYTES		(16 * sizeof(void *))
static_assert(sizeof(bones_scene_work_t) <= WORK_BYTES);
static_assert(BONES_SCENE_ROOM_SIZE(0, 0, 0) >= (WORK_BYTES + POINT_BYTES + (STEPS * sizeof(int16_t))));

// What both CPUs change is in memory and not in their caches (SH7604 hardware manual 8.3, table 8.2, p.216). An SH-2 reads
// what is through the cache after all it wrote; the PC, where the checks run, has to be told.
#if defined(__sh__)
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))
#define FENCE()
#else
#define THROUGH(p)		((volatile uint32_t *)(p))
#define FENCE()			__sync_synchronize()
#endif

bool
bones_scene_init(bones_scene_t *scene, const bones_scene_config_t *config)
{
	const uint32_t size = BONES_SCENE_ROOM_SIZE(config->bones_max, config->points_max, config->near_points_max);

	memset(scene, 0, sizeof(*scene));

	for (uint32_t i = 0; i < BONES_SCENE_WORKERS; i++) {
		uint8_t * const memory = config->rooms[i].memory;

		if ((memory == NULL) || (((uintptr_t)memory & 3) != 0) || (config->rooms[i].size < size)) {
			return false;
		}

		bones_scene_work_t * const work = (bones_scene_work_t *)memory;

		work->turning.point = (int32_t *)(memory + WORK_BYTES);
		work->turning.bones = (bones_bone_t *)(memory + WORK_BYTES + POINT_BYTES);
		work->turning.dots = (dot_t *)&work->turning.bones[config->bones_max];
		work->behind.places = (int32_t (*)[2])&work->turning.dots[config->points_max];
		work->behind.most = config->near_points_max;
		work->behind.count = 0;
		work->first = (int16_t *)&work->behind.places[config->near_points_max];
		work->bones_max = config->bones_max;
		work->points_max = config->points_max;
		scene->works[i] = work;
	}

	scene->items = config->items;
	scene->items_max = config->items_max;
	scene->memory_end = (uint8_t *)config->rooms[0].memory + config->rooms[0].size;

	return true;
}

void
bones_scene_begin(bones_scene_t *scene, const bones_camera_t *camera, vdp1_cmdt_t * const cmdts[BONES_SCENE_WORKERS],
    const uint32_t most[BONES_SCENE_WORKERS])
{
	assert(most[0] != 0);

	for (uint32_t i = 0; i < BONES_SCENE_WORKERS; i++) {
		scene->works[i]->camera = camera;
		scene->works[i]->cmdts = cmdts[i];
		scene->works[i]->most = most[i];
		scene->works[i]->count = 0;
		*THROUGH(&scene->wants[i]) = 0;
	}

	// The first is what comes before the scene's furthest, wherever that is
	scene->works[0]->count = 1;
	*THROUGH(&scene->turn) = 0;
	*THROUGH(&scene->next) = 0;
	scene->items_count = 0;
	scene->memory = (uint8_t *)&scene->works[0]->first[STEPS];
}

void *
bones_scene_memory_take(bones_scene_t *scene, uint32_t size)
{
	uint8_t * const taken = scene->memory;
	const uint32_t whole = (size + (ROOM_ALIGNMENT - 1)) & ~(uint32_t)(ROOM_ALIGNMENT - 1);

	if (whole > (uint32_t)(scene->memory_end - taken)) {
		return NULL;
	}

	scene->memory += whole;

	return taken;
}

bool
bones_scene_item_add(bones_scene_t *scene, bones_scene_draw_t draw, const void *what, uint32_t index)
{
	if (scene->items_count == scene->items_max) {
		return false;
	}

	scene->items[scene->items_count] = (bones_scene_item_t){ .draw = draw, .what = what, .index = index };
	scene->items_count++;

	return true;
}

// The next item's number. Peterson's lock: TAS.B isn't relied on between the two CPUs (cpu/job.h), and each writes only
// its own word and the turn.
static uint32_t
_item_take(bones_scene_t *scene, uint32_t worker)
{
	const uint32_t other = worker ^ 1;

	*THROUGH(&scene->wants[worker]) = 1;
	*THROUGH(&scene->turn) = other;
	FENCE();

	while ((*THROUGH(&scene->wants[other]) != 0) && (*THROUGH(&scene->turn) == other)) {
	}

	const uint32_t item = *THROUGH(&scene->next);

	*THROUGH(&scene->next) = item + 1;
	FENCE();
	*THROUGH(&scene->wants[worker]) = 0;

	return item;
}

bones_scene_work_t *
bones_scene_work_begin(bones_scene_t *scene, uint32_t worker)
{
	bones_scene_work_t * const work = scene->works[worker];

	memset(work->first, 0xFF, STEPS * sizeof(*work->first));
	// What isn't of an item goes over the first and under the rest
	work->number = 1;

	return work;
}

uint32_t
bones_scene_count_get(const bones_scene_t *scene, uint32_t worker)
{
	return scene->works[worker]->count;
}

bool
bones_scene_work_one(bones_scene_t *scene, uint32_t worker)
{
	bones_scene_work_t * const work = scene->works[worker];
	const uint32_t i = _item_take(scene, worker);

	if (i >= scene->items_count) {
		return false;
	}

	const bones_scene_item_t * const item = &scene->items[i];

	work->number = (i == 0) ? 0 : (i + 1);
	item->draw(work, item->what, item->index);

	return true;
}

void
bones_scene_work(bones_scene_t *scene, uint32_t worker)
{
	while (bones_scene_work_one(scene, worker)) {
	}
}

// The chain of what is as far, four times the distance of a point: never behind the eye.
static inline int16_t * __always_inline
_chain_get(bones_scene_work_t *work, uint32_t depth)
{
	uint32_t step = depth >> NEAR_SHIFT;

	if (step >= NEAR_STEPS) {
		step = (depth >> FAR_SHIFT) + (NEAR_STEPS - (NEAR_STEPS >> (FAR_SHIFT - NEAR_SHIFT)));
		step = (step >= STEPS) ? (STEPS - 1) : step;
	}

	return &work->first[STEPS - 1 - step];
}

static void
_command_chain(bones_scene_work_t *work, vdp1_cmdt_t *cmdt, int32_t depth)
{
	int16_t * const chain = _chain_get(work, (depth < 0) ? 0 : depth);

	cmdt->cmd_ctrl |= CTRL_JUMP;
	cmdt->cmd_link = *chain;
	cmdt->reserved = work->number;
	*chain = work->count;
	work->count++;
}

static inline void
_face_write(vdp1_cmdt_t *cmdt, const bones_pose_t *pose, const bones_face_t *f, const dot_t *a, const dot_t *b,
    const dot_t *c, const dot_t *d, uint16_t code, int32_t centre_x, int32_t centre_y)
{
	if (f->texture == 0) {
		cmdt->cmd_ctrl = CTRL_POLYGON;
		cmdt->cmd_pmod = PMOD_POLYGON | pose->mode;
	} else {
		const bones_texture_t * const texture = &pose->mesh->textures[f->texture - 1];

		cmdt->cmd_ctrl = CTRL_DISTORTED;
		cmdt->cmd_pmod = PMOD_TEXTURE | pose->mode;
		cmdt->cmd_srca = pose->character + texture->place;
		cmdt->cmd_size = texture->size;
	}

	cmdt->cmd_colr = code;
	cmdt->cmd_xa = (a->x >> DOT_SHIFT) + centre_x;
	cmdt->cmd_ya = (a->y >> DOT_SHIFT) + centre_y;
	cmdt->cmd_xb = (b->x >> DOT_SHIFT) + centre_x;
	cmdt->cmd_yb = (b->y >> DOT_SHIFT) + centre_y;
	cmdt->cmd_xc = (c->x >> DOT_SHIFT) + centre_x;
	cmdt->cmd_yc = (c->y >> DOT_SHIFT) + centre_y;
	cmdt->cmd_xd = (d->x >> DOT_SHIFT) + centre_x;
	cmdt->cmd_yd = (d->y >> DOT_SHIFT) + centre_y;
}

// The same as a / b: the compiler's is a call, 80 instructions long.
static inline int32_t
_divided_get(int32_t a, int32_t b)
{
	cpu_divu_32_32_set(a, b);

	return cpu_divu_quotient_get();
}

// Where a point is before the perspective, in 1/16 of a dot.
static void
_eye_get(const bones_scene_work_t *work, const dot_t *d, int32_t place[2])
{
	const bones_camera_t * const camera = work->camera;

	if (d->z < (camera->near << DOT_SHIFT)) {
		place[0] = work->behind.places[d->x][0];
		place[1] = work->behind.places[d->x][1];
	} else {
		place[0] = _divided_get(d->x * d->z, camera->focal << DOT_SHIFT);
		place[1] = _divided_get(d->y * d->z, camera->focal << DOT_SHIFT);
	}
}

static inline int32_t
_area_get(const dot_t *dots)
{
	return ((dots[2].x - dots[0].x) * (dots[3].y - dots[1].y)) - ((dots[2].y - dots[0].y) * (dots[3].x - dots[1].x));
}

// A face that goes behind the eye, with the corners that are there brought along its sides to the near side. Not inline:
// it is seldom needed, and the loop that calls it for a face needs the registers.
static __attribute__((noinline)) void
_cut_face_add(bones_scene_work_t *work, const bones_pose_t *pose, const bones_face_t *f, uint32_t code, bool ground)
{
	const bones_camera_t * const camera = work->camera;
	const dot_t * const dots = work->turning.dots;
	const int32_t near = camera->near << DOT_SHIFT;
	int32_t depth = 0, furthest = 0;
	uint32_t alone = CORNERS;
	bool done[CORNERS];
	dot_t to[CORNERS], other = { 0 };

	for (uint32_t i = 0; i < CORNERS; i++) {
		to[i] = dots[f->points[i]];
		done[i] = to[i].z >= near;
	}

	for (uint32_t i = 0; i < CORNERS; i++) {
		const dot_t * const p = &dots[f->points[i]];

		if (p->z >= near) {
			continue;
		}

		for (uint32_t side = 1; side < CORNERS; side += 2) {
			const dot_t * const q = &dots[f->points[(i + side) & 3]];
			dot_t * const cut = done[i] ? &other : &to[i];
			int32_t from[2], in[2];

			if (q->z < near) {
				continue;
			}

			_eye_get(work, p, from);
			_eye_get(work, q, in);

			const int32_t part = _divided_get((near - p->z) << RATIO_SHIFT, q->z - p->z);

			for (uint32_t k = 0; k < 2; k++) {
				// Eight dots' places less: their product with the part has to fit
				from[k] += (((in[k] - from[k]) >> 3) * part) >> (RATIO_SHIFT - 3);
			}

			cut->x = _dot_clamp(_divided_get(from[0] * camera->focal, camera->near));
			cut->y = _dot_clamp(_divided_get(from[1] * camera->focal, camera->near));
			cut->z = near;
			alone = done[i] ? i : alone;
			done[i] = true;
		}
	}

	for (uint32_t i = 0; i < CORNERS; i++) {
		if (!done[i]) {
			// Its two neighbours are behind too: one of them has its place by now, or the face isn't seen
			if (!done[(i + 1) & 3]) {
				return;
			}

			to[i] = to[(i + 1) & 3];
		}

		to[i].z = (to[i].z < near) ? near : to[i].z;
		depth += to[i].z;
		furthest = (to[i].z > furthest) ? to[i].z : furthest;
	}

	// The side that is seen is known once all its corners are ahead
	if ((_area_get(to) >= 0) && ((f->flags & BONES_FACE_TWO_SIDED) == 0)) {
		return;
	}

	// A corner that both its sides cut leaves five: the picture goes on the first four, and again on the rest
	for (uint32_t k = 0; (k < 2) && (work->count < work->most); k++) {
		if (k == 1) {
			if (alone == CORNERS) {
				return;
			}

			to[(alone + 1) & 3] = to[alone];
			to[(alone + 2) & 3] = to[(alone + 3) & 3];
			to[alone] = other;
		}

		if (_is_face_out(camera, &to[0], &to[1], &to[2], &to[3])) {
			continue;
		}

		vdp1_cmdt_t * const cmdt = &work->cmdts[work->count];

		_face_write(cmdt, pose, f, &to[0], &to[1], &to[2], &to[3], code, camera->centre_x, camera->centre_y);
		_command_chain(work, cmdt, (ground ? (furthest * 4) : depth) - _nearer_get(f));
	}
}

// One whose texture's rows go from a side that is ahead to one that isn't, in slices that show their own rows: with all of
// them on what is ahead, a railing's first bar would be its four. Each slice goes to a third nearer than the last: its rows
// are as high at its two ends as can be told. That lets it be nearer than the near side, whole. False if it isn't one of
// those.
static __attribute__((noinline)) bool
_slices_add(bones_scene_work_t *work, const bones_pose_t *pose, const bones_face_t *f, uint32_t code, bool ground)
{
	// The corners of the first row's edge and of the last's
	static const uint8_t ends[2][2] = { { 0, 1 }, { 3, 2 } };
	const bones_camera_t * const camera = work->camera;
	const dot_t * const dots = work->turning.dots;
	const int32_t near = camera->near << DOT_SHIFT, least = (camera->focal << DOT_SHIFT) / NEAREST;
	const int32_t a = dots[f->points[0]].z, b = dots[f->points[1]].z, c = dots[f->points[2]].z, d = dots[f->points[3]].z;
	const bool down = (a > d) && (b > c), up = (d > a) && (c > b);
	const int32_t from = down ? ((a < b) ? a : b) : ((c < d) ? c : d), until = down ? ((c > d) ? c : d) : ((a > b) ? a : b);

	if ((f->texture == 0) || (!down && !up) || (from < least) || (until >= near)) {
		return false;
	}

	const uint32_t size = pose->mesh->textures[f->texture - 1].size;
	const int32_t high = size & 0xFF, wide = size >> 8;
	// A character begins each 32 bytes (ST-013-R3, 6.5): wide is in 8 dots of a row, 4 bytes
	const int32_t rows = ((wide & 7) == 0) ? 1 : ((wide & 3) == 0) ? 2 : ((wide & 1) == 0) ? 4 : 8;
	const uint8_t * const first = ends[down ? 0 : 1], * const last = ends[down ? 1 : 0];
	int32_t place[2][2][2], away[2][2], done = 0;
	dot_t to[CORNERS];

	for (uint32_t k = 0; k < 2; k++) {
		const dot_t * const p = &dots[f->points[first[k]]], * const q = &dots[f->points[last[k]]];

		to[first[k]] = *p;
		_eye_get(work, p, place[0][k]);
		_eye_get(work, q, place[1][k]);

		if (p->z < near) {
			to[first[k]].x = _dot_clamp(_divided_get(place[0][k][0] * camera->focal, p->z >> DOT_SHIFT));
			to[first[k]].y = _dot_clamp(_divided_get(place[0][k][1] * camera->focal, p->z >> DOT_SHIFT));
		}

		away[0][k] = p->z;
		away[1][k] = q->z - p->z;
	}

	for (int32_t plane = (from > near) ? near : (from - (from / 3)); (done < high) && (work->count < work->most);
	    plane -= plane / 3) {
		// As many rows as there are up to the plane, whole ones, and the edge where they end
		const int32_t whole = _divided_get(((away[0][0] + away[0][1]) - (2 * plane)) * high, -(away[1][0] + away[1][1]));
		int32_t row = down ? (whole & -rows) : (high - ((high - whole + rows - 1) & -rows));
		int32_t depth = 0, furthest = 0;

		row = (row > done) ? row : down ? (done + rows) : (high - ((high - done - 1) & -rows));
		row = (row < high) ? row : high;

		for (uint32_t k = 0; k < 2; k++) {
			const dot_t * const p = &to[first[k]];
			dot_t * const q = &to[last[k]];
			const int32_t part = _divided_get(row << RATIO_SHIFT, high);
			const int32_t z = away[0][k] + ((away[1][k] * part) >> RATIO_SHIFT);
			int32_t at[2];

			if (z < least) {
				return true;
			}

			for (uint32_t i = 0; i < 2; i++) {
				// Eight dots' places less: their product with the part has to fit
				at[i] = place[0][k][i] + ((((place[1][k][i] - place[0][k][i]) >> 3) * part) >> (RATIO_SHIFT - 3));
				at[i] = _dot_clamp(_divided_get(at[i] * camera->focal, z >> DOT_SHIFT));
			}

			q->x = at[0];
			q->y = at[1];
			q->z = z;
			depth += p->z + z;
			furthest = (p->z > furthest) ? p->z : furthest;
			furthest = (z > furthest) ? z : furthest;
		}

		if ((_area_get(to) >= 0) && ((f->flags & BONES_FACE_TWO_SIDED) == 0)) {
			return true;
		}

		if (!_is_face_out(camera, &to[0], &to[1], &to[2], &to[3])) {
			vdp1_cmdt_t * const cmdt = &work->cmdts[work->count];

			_face_write(cmdt, pose, f, &to[0], &to[1], &to[2], &to[3], code, camera->centre_x, camera->centre_y);
			// CMDSRCA counts 8 bytes: two for each 8 dots by 4 rows
			cmdt->cmd_srca += ((down ? done : (high - row)) * wide) / 2;
			cmdt->cmd_size = (wide << 8) | (row - done);
			_command_chain(work, cmdt, (ground ? (furthest * 4) : depth) - _nearer_get(f));
		}

		done = row;
		to[first[0]] = to[last[0]];
		to[first[1]] = to[last[1]];
	}

	return true;
}

static inline int32_t
_furthest_get(const dot_t *a, const dot_t *b, const dot_t *c, const dot_t *d)
{
	const int32_t ab = (a->z > b->z) ? a->z : b->z, cd = (c->z > d->z) ? c->z : d->z;

	return (ab > cd) ? ab : cd;
}

// Which sides of the picture a corner is past, by a dot at the least: by the planes from the eye through each, which hold
// behind the near side too.
static inline uint32_t
_past_get(const bones_scene_work_t *work, const dot_t *d)
{
	const bones_camera_t * const camera = work->camera;
	int32_t x, y, wide, high;

	if (d->z < (camera->near << DOT_SHIFT)) {
		const int32_t * const place = work->behind.places[d->x];
		const int32_t focal = camera->focal, dot = focal << DOT_SHIFT;

		x = place[0] * focal;
		y = place[1] * focal;
		wide = (d->z * camera->half_width) + dot;
		high = (d->z * camera->half_height) + dot;
	} else {
		x = d->x;
		y = d->y;
		wide = (camera->half_width + 1) << DOT_SHIFT;
		high = (camera->half_height + 1) << DOT_SHIFT;
	}

	return ((x > wide) ? 1 : 0) | ((-x > wide) ? 2 : 0) | ((y > high) ? 4 : 0) | ((-y > high) ? 8 : 0);
}

// One with a corner nearer than the near side.
static __attribute__((noinline)) void
_near_face_add(bones_scene_work_t *work, const bones_pose_t *pose, const bones_face_t *f, const int8_t *n, bool ground)
{
	const dot_t * const dots = work->turning.dots;
	const dot_t * const a = &dots[f->points[0]], * const b = &dots[f->points[1]];
	const dot_t * const c = &dots[f->points[2]], * const d = &dots[f->points[3]];
	const int32_t furthest = _furthest_get(a, b, c, d);

	if (furthest < ((work->camera->focal << DOT_SHIFT) / NEAREST)) {
		return;
	}

	// Most of an arena's are beside the eye or under it: cutting them, to see that no piece shows, takes divisions
	if ((_past_get(work, a) & _past_get(work, b) & _past_get(work, c) & _past_get(work, d)) != 0) {
		return;
	}

	const uint32_t code = _code_get(pose, f, _shade_get(pose->light[0], pose->darkest, work->turning.bones[f->bone].light, n,
	    false));

	if (!_slices_add(work, pose, f, code, ground) && (furthest >= (work->camera->near << DOT_SHIFT))) {
		_cut_face_add(work, pose, f, code, ground);
	}
}

const bones_camera_t *
bones_scene_camera_set(bones_scene_work_t *work, const bones_camera_t *camera)
{
	const bones_camera_t * const before = work->camera;

	work->camera = camera;

	return before;
}

bones_bone_t *
bones_scene_bones_get(bones_scene_work_t *work)
{
	return work->turning.bones;
}

bool
bones_scene_model_add(bones_scene_work_t *work, const bones_pose_t *pose, bool ground)
{
	if (pose->mesh->bones_count > work->bones_max) {
		return false;
	}

	__bones_turn(work->turning.bones, work->camera, pose);

	return bones_scene_turned_add(work, pose, ground);
}

// The picture's centre, for a pair with a corner's two halves made positive, as bones_faces.sx shifts them: less what made
// them so, and less the carry of the lower half, which is there but above the picture's first line.
#define CORNER_UP		(0x8000 >> DOT_SHIFT)

static inline uint32_t
_centre_get(int32_t x, int32_t y)
{
	return ((uint32_t)(x - CORNER_UP - 1) << 16) + (uint16_t)(y - CORNER_UP);
}

static bool
_is_lit(const bones_bone_t *bones, uint32_t count)
{
	for (; count != 0; count--, bones++) {
		if ((bones->light[0] | bones->light[1] | bones->light[2]) != 0) {
			return true;
		}
	}

	return false;
}

// BONES_FACES_IN_C: bones_faces.sx's work by the C, to compare them on an SH-2 (sdk/tests/mic3d_bones)
#if defined(__sh__) && !defined(BONES_FACES_IN_C)
static_assert((offsetof(bones_faces_t, end) == 16) && (offsetof(bones_faces_t, near) == 32) &&
	(offsetof(bones_faces_t, number) == 60) && (offsetof(bones_faces_t, textured) == 64) &&
	(offsetof(bones_faces_t, shades) == 96) && (offsetof(bones_faces_t, face) == 100) &&
	(offsetof(bones_faces_t, centre) == 116), "bones_faces.sx goes by these");
static_assert((STEPS == 1024) && (NEAR_STEPS == 512) && (NEAR_SHIFT == 7) && (FAR_SHIFT == 10) && (DOT_SHIFT == 4) &&
	(BONES_SHADES == 16) && (BONES_TEXTURE_SHADES == 2) && (BONES_FACE_TWO_SIDED == 1) &&
	(BONES_FACE_NEARER(~0) == 0xFE), "bones_faces.sx goes by these");

void
__bones_faces_near_add(bones_faces_t *faces, const bones_face_t *face, const int8_t *normal)
{
	bones_scene_work_t * const work = faces->work;

	work->count = faces->count;
	_near_face_add(work, faces->pose, face, normal, faces->ground != 0);
	faces->count = work->count;
	faces->command = &work->cmdts[work->count];
}
#else
#define __bones_faces_add	_faces_add_c

// What bones_faces.sx does.
static void
_faces_add_c(bones_faces_t *faces)
{
	bones_scene_work_t * const work = faces->work;
	const bones_pose_t * const pose = faces->pose;
	const bones_mesh_t * const mesh = pose->mesh;
	const dot_t * const dots = faces->dots;
	const bones_bone_t * const bones = work->turning.bones;
	const int32_t near = faces->near, base = pose->light[0], darkest = pose->darkest;
	const int32_t half_width = faces->half_width, half_height = faces->half_height;
	const bones_camera_t * const camera = work->camera;
	const bool cut = near != INT32_MIN, lit = faces->lit != 0, ground = faces->ground != 0;
	const bones_face_t *f = faces->face;
	const int8_t *n = faces->normal;
	int32_t shade = faces->shade;

	for (; (f != faces->end) && (work->count < work->most); f++, n += NORMAL_NUMBERS) {
		const dot_t * const a = &dots[(int16_t)f->points[0]];
		const dot_t * const b = &dots[(int16_t)f->points[1]];
		const dot_t * const c = &dots[(int16_t)f->points[2]];
		const dot_t * const d = &dots[(int16_t)f->points[3]];

		if (cut && ((a->z < near) || (b->z < near) || (c->z < near) || (d->z < near))) {
			_near_face_add(work, pose, f, n, ground);

			continue;
		}

		// A dot is DOT_MOST from the centre at most: the differences are 16 bits, for the shorter product
		const int32_t area = ((int16_t)(c->x - a->x) * (int16_t)(d->y - b->y)) -
		    ((int16_t)(c->y - a->y) * (int16_t)(d->x - b->x));

		if ((area >= 0) && ((f->flags & BONES_FACE_TWO_SIDED) == 0)) {
			continue;
		}

		// Most have their first corner on the screen, and need no more
		if (((uint32_t)(a->x + half_width) > (uint32_t)faces->width) ||
		    ((uint32_t)(a->y + half_height) > (uint32_t)faces->height)) {
			if (_is_out(a->x, b->x, c->x, d->x, half_width) || _is_out(a->y, b->y, c->y, d->y, half_height)) {
				continue;
			}
		}

		const uint32_t count = work->count;
		vdp1_cmdt_t * const cmdt = &work->cmdts[count];
		pair_t * const pairs = (pair_t *)cmdt;

		pairs[3] = PAIR((a->x >> DOT_SHIFT) + camera->centre_x, (a->y >> DOT_SHIFT) + camera->centre_y);
		pairs[4] = PAIR((b->x >> DOT_SHIFT) + camera->centre_x, (b->y >> DOT_SHIFT) + camera->centre_y);
		pairs[5] = PAIR((c->x >> DOT_SHIFT) + camera->centre_x, (c->y >> DOT_SHIFT) + camera->centre_y);
		pairs[6] = PAIR((d->x >> DOT_SHIFT) + camera->centre_x, (d->y >> DOT_SHIFT) + camera->centre_y);

		const int32_t depth = (ground ? (_furthest_get(a, b, c, d) * 4) : (a->z + b->z + c->z + d->z)) - _nearer_get(f);
		int16_t * const chain = _chain_get(work, (depth < 0) ? 0 : depth);

		if (lit) {
			shade = _shade_get(base, darkest, bones[f->bone].light, n, area >= 0);
		}

		if (f->texture == 0) {
			pairs[0] = PAIR(CTRL_JUMP | CTRL_POLYGON, *chain);
			pairs[1] = PAIR(faces->flat_mode >> 16, _code_get(pose, f, shade));
		} else {
			const bones_texture_t * const texture = &mesh->textures[f->texture - 1];

			pairs[0] = PAIR(CTRL_JUMP | CTRL_DISTORTED, *chain);
			pairs[1] = PAIR(faces->textured_mode >> 16, _code_get(pose, f, shade));
			pairs[2] = PAIR(pose->character + texture->place, texture->size);
		}

		cmdt->reserved = work->number;
		*chain = count;
		work->count = count + 1;
	}

	faces->count = work->count;
}
#endif

bool
bones_scene_turned_add(bones_scene_work_t *work, const bones_pose_t *pose, bool ground)
{
	static const int8_t none[NORMAL_NUMBERS];
	const bones_mesh_t * const mesh = pose->mesh;
	const bones_camera_t * const camera = work->camera;
	const int32_t near = camera->near << DOT_SHIFT, base = pose->light[0], darkest = pose->darkest;
	const bones_bone_t * const bones = work->turning.bones;

	// bones_faces.sx reads a texture with a mov.l
	assert(((uintptr_t)mesh->textures & 3) == 0);

	if ((mesh->points_count > work->points_max) || (mesh->bones_count > work->bones_max)) {
		return false;
	}

	work->behind.count = 0;

	const bool cut = __bones_points_turn(&work->turning, camera, mesh, NULL, &work->behind);

	if (cut && (work->behind.count == work->behind.most)) {
		return false;
	}

	if ((mesh->faces_count == 0) || (work->count >= work->most)) {
		return true;
	}

	bones_faces_t faces = {
		.half_width = camera->half_width << DOT_SHIFT,
		.width = camera->half_width << (DOT_SHIFT + 1),
		.half_height = camera->half_height << DOT_SHIFT,
		.height = camera->half_height << (DOT_SHIFT + 1),
		.end = &mesh->faces[mesh->faces_count],
		.command_end = &work->cmdts[work->most],
		.count = work->count,
		.chain = &work->first[STEPS - 1],
		.near = cut ? near : INT32_MIN,
		// What has no light has the same shade all over
		.lit = _is_lit(bones, mesh->bones_count) ? 1 : 0,
		.ground = ground ? 1 : 0,
		.lights = bones[0].light,
		.base = base * 128,
		.darkest = darkest,
		.shade = _shade_get(base, darkest, (const int16_t[3]){ 0, 0, 0 }, none, false),
		.number = work->number,
		.textured = (uint32_t)(CTRL_JUMP | CTRL_DISTORTED) << 16,
		.textured_mode = (uint32_t)(PMOD_TEXTURE | pose->mode) << 16,
		.bank = pose->bank,
		.character = (uint32_t)pose->character << 16,
		.textures = &mesh->textures[-1],
		.flat = (uint32_t)(CTRL_JUMP | CTRL_POLYGON) << 16,
		.flat_mode = (uint32_t)(PMOD_POLYGON | pose->mode) << 16,
		.code = pose->code - darkest,
		.shades = BONES_SHADES - darkest,
		.face = mesh->faces,
		.dots = work->turning.dots,
		.normal = mesh->normals,
		.command = &work->cmdts[work->count],
		.centre = _centre_get(camera->centre_x, camera->centre_y),
		.work = work,
		.pose = pose
	};

	if (pose->shapes == BONES_SHAPES_ALL) {
		__bones_faces_add(&faces);
		work->count = faces.count;

		return true;
	}

	// The faces of a shape are together: those of each that is seen at a time
	for (const bones_face_t *f = mesh->faces; (f != faces.end) && (work->count < work->most);) {
		const uint32_t shape = f->flags >> 8;
		bones_faces_t part = faces;

		part.face = f;
		part.normal = &mesh->normals[(f - mesh->faces) * NORMAL_NUMBERS];

		while ((f != faces.end) && ((f->flags >> 8) == shape)) {
			f++;
		}

		if (((pose->shapes >> shape) & 1) != 0) {
			part.end = f;
			part.command = &work->cmdts[work->count];
			part.count = work->count;
			__bones_faces_add(&part);
			work->count = part.count;
		}
	}

	return true;
}

bool
bones_scene_cmdt_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, int32_t far)
{
	if (work->count >= work->most) {
		return false;
	}

	work->cmdts[work->count] = *cmdt;
	_command_chain(work, &work->cmdts[work->count], far * 4);

	return true;
}

// A loose one is built where it stays: its far, a mean of its four corners, times four is a face's sum of them.
bool
bones_scene_quad_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const int32_t corners[4][3])
{
	int32_t far;

	if (work->count >= work->most) {
		return false;
	}

	vdp1_cmdt_t * const to = &work->cmdts[work->count];

	*to = *cmdt;

	if (!bones_quad_build(to, work->camera, corners, &far)) {
		return false;
	}

	_command_chain(work, to, far * 4);

	return true;
}

bool
bones_scene_sprite_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const int32_t place[3], const bones_turn_t *turn,
    const bones_box_t *box)
{
	int32_t far;

	if (work->count >= work->most) {
		return false;
	}

	vdp1_cmdt_t * const to = &work->cmdts[work->count];

	*to = *cmdt;

	if (!bones_sprite_build(to, work->camera, place, turn, box, &far)) {
		return false;
	}

	_command_chain(work, to, far * 4);

	return true;
}

bool
bones_scene_points_quad_add(bones_scene_work_t *work, const vdp1_cmdt_t *cmdt, const bones_point_t *a,
    const bones_point_t *b, const bones_point_t *c, const bones_point_t *d, uint32_t options, int32_t offset)
{
	const bones_point_t * const corners[CORNERS] = { a, b, c, d };
	const bones_camera_t * const camera = work->camera;
	const int32_t near = camera->near << DOT_SHIFT;
	int32_t sum = 0, furthest = 0;
	dot_t dots[CORNERS];

	for (uint32_t i = 0; i < CORNERS; i++) {
		const bones_point_t * const p = corners[i];

		if (p->z < near) {
			return false;
		}

		dots[i] = (dot_t){ .x = p->across, .y = p->down, .z = p->z };
		sum += p->z;
		furthest = (p->z > furthest) ? p->z : furthest;
	}

	if ((work->count >= work->most) || _is_face_out(camera, &dots[0], &dots[1], &dots[2], &dots[3])) {
		return false;
	}

	if ((options & (BONES_QUAD_CULL_CLOCKWISE | BONES_QUAD_CULL_COUNTERCLOCKWISE)) != 0) {
		const int32_t area = _area_get(dots);

		if (((area > 0) && ((options & BONES_QUAD_CULL_CLOCKWISE) != 0)) ||
		    ((area < 0) && ((options & BONES_QUAD_CULL_COUNTERCLOCKWISE) != 0))) {
			return false;
		}
	}

	vdp1_cmdt_t * const to = &work->cmdts[work->count];
	pair_t * const pairs = (pair_t *)to;

	*to = *cmdt;

	for (uint32_t i = 0; i < CORNERS; i++) {
		pairs[3 + i] = _corner_get(&dots[i].x, camera->centre_x, camera->centre_y);
	}

	// A face's depth is the sum of its four, and a ground's four times its furthest
	const int32_t far = ((options & BONES_QUAD_FURTHEST) != 0) ? furthest : (sum / CORNERS);

	_command_chain(work, to, (far + offset) * 4);

	return true;
}

uint32_t
bones_scene_link(bones_scene_t *scene, uint32_t place, uint32_t most, uint32_t counts[BONES_SCENE_WORKERS])
{
	bones_scene_work_t * const * const works = scene->works;
	vdp1_cmdt_t * const cmdts[BONES_SCENE_WORKERS] = { works[0]->cmdts, works[1]->cmdts };
	const int16_t *first[BONES_SCENE_WORKERS] = { works[0]->first, works[1]->first };
	uint32_t places[BONES_SCENE_WORKERS], left = most;

	assert(most != 0);

	for (uint32_t i = 0; i < BONES_SCENE_WORKERS; i++) {
		places[i] = (i == 0) ? place : (places[0] + counts[0]);
		counts[i] = (works[i]->count < left) ? works[i]->count : left;
		left -= counts[i];
	}

	cmdts[0]->cmd_ctrl = CTRL_SKIP;

	uint16_t *link = &cmdts[0]->cmd_link;

	for (uint32_t step = STEPS; step != 0; step--) {
		int32_t at[BONES_SCENE_WORKERS] = { *first[0]++, *first[1]++ };

		while ((at[0] & at[1]) >= 0) {
			const uint32_t from = (at[0] < 0) ? 1 : (at[1] < 0) ? 0 :
			    (cmdts[1][at[1]].reserved > cmdts[0][at[0]].reserved) ? 1 : 0;
			const uint32_t taken = at[from];
			vdp1_cmdt_t * const cmdt = &cmdts[from][taken];

			at[from] = (int16_t)cmdt->cmd_link;

			// //? With more than the VDP1's memory has room for, each worker's last ones aren't drawn, however near
			if (taken < counts[from]) {
				*link = (places[from] + taken) << LINK_SHIFT;
				link = &cmdt->cmd_link;
			}
		}
	}

	const uint32_t after = places[1] + counts[1];

	*link = after << LINK_SHIFT;

	return after;
}
