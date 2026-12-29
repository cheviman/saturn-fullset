/**
 *    Name:         cull.c
 *    Description:  libmic3d's cull of a whole mesh (#870, #702): a mesh whose bounding sphere (mesh_t's bound) is
 *                  wholly before the near plane, past the far one or off a side of the screen is left out before
 *                  its points are transformed. A mesh left out is one none of whose faces would have been drawn, so
 *                  the command list is the same with the cull and without it. With it, the sphere of a mesh
 *                  (mesh_bound_make) and the last frame's counts.
 *                  The occluders' and the portals' tests (occlude.c) are asked here too.
 *    Version:      0.5.1
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.5.1: its calls stop while a list is posted, #1140);
 *                  24-12-2026 (0.5.0: the occluders and the portals by pointers, #1021);
 *                  24-12-2026 (0.4.0: the test without the count, #700);
 *                  24-12-2026 (0.3.0: a quick test for the frustum alone, and the whole one after it only for a mesh
 *                  it can't tell, #698);
 *                  24-12-2026 (0.2.0: the occluders and the portals, #702)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"

// 1.0 in fix16.
#define CULL_ONE		0x00010000
// The radius the tests take is the mesh's and a 2^CULL_GROWTH_SHIFT-th more, and CULL_SLACK steps of fix16. The
// growth, 64 steps a unit, is for the rows of the two rotations in fix16, which come out a few steps longer than 1: up
// to CULL_STRETCH_SLACK steps in their squares, half of them in their lengths, so as many in the two matrices'. The
// slack is for the two floors, the sphere's centre's and a point's: each coordinate up to a step low.
#define CULL_GROWTH_SHIFT	10
#define CULL_SLACK		8
#define CULL_STRETCH_SLACK	48
// A mesh this far from the world's 0 (16384 units), or with its centre this far from its own 0, could have its centre's
// place pass fix16, where a point's place doesn't: it is never left out.
#define CULL_WORLD_LIMIT	0x40000000
#define CULL_CENTER_LIMIT	0x20000000
// What the quick test allows each of a row's three products (_rows_rigid), either way: 16 steps, 24 of length in all,
// as the camera's. A power of two, so the six products' excesses are tested in one OR.
#define CULL_RIGID_SLACK	16
// From this length of a matrix's row, 32.0, squared, in fix16's product (2^32 a unit), on, a sum of its rows' products
// could pass fix16: a mesh with such a matrix is never left out.
#define CULL_ROW_LIMIT		(1024ULL << 32)
// The nearest depth no point is past, when no depth in fix16 is past the last sort list, and the farthest one that is
// before the first list, when none is.
#define CULL_FAR_NONE		INT32_MAX
#define CULL_NEAR_NONE		INT32_MIN

// What the tests take of the projection. A side's plane goes through the eye with the perspective camera: a point w
// in front of the eye is off it when |x| > slope * w, and a sphere when |x| > slope * w + secant * r, secant the length
// of the plane's (1, slope). With the orthographic camera it is parallel to the axis: |x| > reach + r. Both are the
// planes OUTCODE_OFF is told by (render.h), its margin of dots past the side (render.c, OFF_MARGIN).
typedef struct {
	fix16_t slope;
	fix16_t secant;
	fix16_t reach;
	// No plane: every sphere is inside it.
	bool none;
} cull_side_t;

// The view as the quick test takes it (__cull_mesh_seen), for the camera's type: in 32 bits, so with bounds, which
// _quick_out asks. A centre from its mesh's 0, the mesh in the world and the world in the camera's view each within
// 2048 units, and a matrix that doubles no length, make a place in the view under 1.7 * 2^29, and a side's sum under
// 2^31.
#define CULL_QUICK_RADIUS	0x08000000
#define CULL_QUICK_PLACE	0x08000000
#define CULL_QUICK_SLOPE	0x00014000
#define CULL_QUICK_REACH	0x20000000
// No TVMD: its bits 14 to 9 and 3 mean nothing (ST-058-R2, TVMD, p. 17), and no mode sets them.
#define CULL_QUICK_TVMD_NONE	0xFFFF
// CULL_SLACK, and the floors of the quick test's products, four of a step each.
#define CULL_QUICK_SLACK	(CULL_SLACK + 4)

// Whether the camera's matrix is one the quick test can leave a mesh out by, worked out at the first mesh out after it
// changes; at every one, when the program has the matrix to write (camera_shared).
typedef enum {
	CAMERA_QUICK_UNKNOWN,
	CAMERA_QUICK_NO,
	CAMERA_QUICK_YES
} camera_quick_t;

typedef struct {
	// The radii the test is made for are under this and over 0: CULL_QUICK_RADIUS, or 0 when none is, which takes the
	// frustum alone to test, more than one sort list and dots that aren't halved.
	uint32_t radius_limit;
	const fix16_mat43_t *camera;
	int32_t near;
	int32_t far;
	fix16_t slope_x;
	fix16_t secant_x;
	fix16_t reach_x;
	fix16_t slope_y;
	fix16_t secant_y;
	fix16_t reach_y;
	camera_quick_t camera_quick;
	// The TVMD the projection was last asked for, whole: as long as it is the same, so is the mode.
	uint16_t tvmd;
} cull_quick_t;

// What every mesh reads and counts first, where one pointer reaches it.
typedef struct {
	cull_quick_t quick;
	render_mesh_stats_t counts;
	render_cull_t culls;
	// One for each camera, CAMERA_TYPE_*'s, x's and y's.
	cull_side_t sides_x[2];
	cull_side_t sides_y[2];
	// A mesh is out when its farthest depth is under near, the near plane the sort lists were last worked out from
	// (render_sort_depth_set), and under render_t's near, which can have moved since; or when its nearest is far or more.
	int32_t near;
	int32_t far;
	// The camera's matrix whose stretch camera_stretch is (_stretch).
	fix16_mat33_t camera_rotation;
	uint32_t camera_stretch;
	// The program has the camera's matrix to write at any time (camera_matrix_get).
	bool camera_shared;
	render_mesh_stats_t last_counts;
	// The occluders' and the portals' tests, once the program has given one (__cull_occlude_set).
	const occlude_ops_t *occlude;
} cull_t;

static cull_t _cull;

// The product of the rows a and b point to, high its high word and low the product in fix16 but for that word's upper
// half, and both to the row after (_rows_rigid).
#define CULL_ROWS_PRODUCT                                                                                              \
	"\tclrmac\n"                                                                                                    \
	"\tmac.l @%[a]+, @%[b]+\n"                                                                                      \
	"\tmac.l @%[a]+, @%[b]+\n"                                                                                      \
	"\tmac.l @%[a]+, @%[b]+\n"                                                                                      \
	"\tsts mach, %[high]\n"                                                                                         \
	"\tsts macl, %[low]\n"                                                                                          \
	"\txtrct %[high], %[low]\n"

static inline void _center_place(const fix16_mat43_t *matrix, const fix16_vec3_t *point, fix16_vec3_t *result);
static inline bool _quick_out(const mesh_t *mesh, const fix16_mat43_t *world_matrix, int32_t spare, int32_t taken);
static void _display_ask(void);
static bool _camera_quick_update(void);
static inline bool _coords_under(const fix16_vec3_t *vector, uint32_t limit);
static inline bool _rows_short(const fix16_mat33_t *rotation);
static bool _rows_rigid(const fix16_mat33_t *rotation);
static bool _mesh_seen(const mesh_t *mesh, const fix16_mat43_t *world_matrix);
static inline bool _camera_rigid(const fix16_mat33_t *rotation);
static inline uint32_t _bits_fold(const fix16_vec3_t *vector);
static inline uint32_t _units_floor(fix16_t coord);
static inline fix16_t _radius_grow(uint32_t radius, uint32_t slack);
static render_cull_t _sphere_out(const cull_sphere_t *sphere);
static bool _frustum_past(const cull_sphere_t *sphere);
static inline bool _side_past(const cull_side_t *side, fix16_t coord, fix16_t depth, fix16_t radius);
static uint32_t _stretch(const fix16_mat43_t *world_matrix, const fix16_mat43_t *camera_matrix);
static void _camera_stretch_update(const fix16_mat33_t *rotation);
static inline bool _rotation_differs(const fix16_mat33_t *a, const fix16_mat33_t *b);
static inline uint64_t _row_square(const fix16_vec3_t *row);
static uint32_t _rotation_stretch(const fix16_mat33_t *rotation);
static fix16_t _radius_stretch(fix16_t radius, uint32_t stretch, uint32_t slack);

void
render_cull_set(render_cull_t culls)
{
	POSTED_CHECK();

	_cull.culls = culls;

	__cull_quick_update();
}

const render_mesh_stats_t *
render_mesh_stats_get(void)
{
	POSTED_CHECK();

	return &_cull.last_counts;
}

void
mesh_bound_make(mesh_t *mesh)
{
	POSTED_CHECK();

	assert(mesh != NULL);
	assert((mesh->points != NULL) || (mesh->points_count == 0));

	mesh->bound.center.x = 0;
	mesh->bound.center.y = 0;
	mesh->bound.center.z = 0;
	mesh->bound.radius = MESH_BOUND_NONE;

	if (mesh->points_count == 0) {
		return;
	}

	const fix16_vec3_t * const points = mesh->points;

	fix16_vec3_t least = points[0];
	fix16_vec3_t most = points[0];

	for (uint32_t i = 1; i < mesh->points_count; i++) {
		const fix16_vec3_t * const p = &points[i];

		least.x = min(least.x, p->x);
		least.y = min(least.y, p->y);
		least.z = min(least.z, p->z);
		most.x = max(most.x, p->x);
		most.y = max(most.y, p->y);
		most.z = max(most.z, p->z);
	}

	// Half of a side of the box, up to 2^31 steps, is its unsigned difference's half: no 64-bit sum.
	const fix16_vec3_t center = {
		.x = least.x + (fix16_t)(((uint32_t)most.x - (uint32_t)least.x) / 2),
		.y = least.y + (fix16_t)(((uint32_t)most.y - (uint32_t)least.y) / 2),
		.z = least.z + (fix16_t)(((uint32_t)most.z - (uint32_t)least.z) / 2)
	};

	uint64_t farthest = 0;

	for (uint32_t i = 0; i < mesh->points_count; i++) {
		// At most 2^31 each way from the centre, so the three squares' sum is under 2^64.
		const int64_t x = (int64_t)points[i].x - center.x;
		const int64_t y = (int64_t)points[i].y - center.y;
		const int64_t z = (int64_t)points[i].z - center.z;
		const uint64_t square = (uint64_t)(x * x) + (uint64_t)(y * y) + (uint64_t)(z * z);

		farthest = (square > farthest) ? square : farthest;
	}

	// A step more, so a mesh of one point has a sphere too. A sphere past fix16 is none.
	const uint32_t radius = __cull_sqrt_ceil(farthest);

	if (radius < (uint32_t)INT32_MAX) {
		mesh->bound.center = center;
		mesh->bound.radius = radius + 1;
	}
}

void
__cull_init(void)
{
	_cull.culls = RENDER_CULL_ALL;
	_cull.near = CULL_NEAR_NONE;
	_cull.far = CULL_FAR_NONE;
	memset(&_cull.camera_rotation, 0, sizeof(_cull.camera_rotation));
	_cull.camera_stretch = CULL_ONE;
	_cull.quick.camera_quick = CAMERA_QUICK_UNKNOWN;
	_cull.camera_shared = false;
	_cull.quick.radius_limit = 0;
	_cull.counts = (render_mesh_stats_t){ 0 };
	_cull.last_counts = (render_mesh_stats_t){ 0 };

	if (_cull.occlude != NULL) {
		_cull.occlude->reset();
	}
}

void
__cull_occlude_set(const occlude_ops_t *occlude)
{
	_cull.occlude = occlude;
}

void
__cull_sides_update(uint32_t margin)
{
	const render_t * const render = __state.render;

	const fix16_t slopes[2] = { render->off_slope_x, render->off_slope_y };
	const int32_t clips[2] = { render->clip_x, render->clip_y };
	cull_side_t * const sides[2] = { _cull.sides_x, _cull.sides_y };

	for (uint32_t way = 0; way < 2; way++) {
		cull_side_t * const perspective = &sides[way][CAMERA_TYPE_PERSPECTIVE];
		cull_side_t * const orthographic = &sides[way][CAMERA_TYPE_ORTHOGRAPHIC];
		const fix16_t slope = slopes[way];

		// The slope's square, a raw fix16's, is under 2^62, and 1's is 2^32.
		perspective->slope = slope;
		perspective->secant = (fix16_t)__cull_sqrt_ceil(((uint64_t)CULL_ONE * CULL_ONE) + ((uint64_t)slope * slope));
		perspective->reach = 0;
		// No slope: a screen too near the eye (render.c, OFF_DISTANCE_MIN).
		perspective->none = (slope == 0);

		// (clip + margin) / s in fix16, past it when the size's raw value, doubled, is no more than the dots.
		const int32_t dots = clips[way] + (int32_t)margin;

		orthographic->slope = 0;
		orthographic->secant = CULL_ONE;
		orthographic->none = (render->ortho_size <= (2 * dots));
		orthographic->reach = orthographic->none ? 0 : fix16_div(fix16_int32_from(dots), render->ortho_size);
	}

	__points_settings_update();
}

void
__cull_quick_update(void)
{
	const render_t * const render = __state.render;
	const cull_side_t * const side_x = &_cull.sides_x[render->camera_type];
	const cull_side_t * const side_y = &_cull.sides_y[render->camera_type];
	cull_quick_t * const quick = &_cull.quick;

	quick->camera = render->camera_matrix;
	quick->near = min(_cull.near, render->near);
	quick->far = _cull.far;
	quick->slope_x = side_x->slope;
	quick->secant_x = side_x->secant;
	quick->reach_x = side_x->reach;
	quick->slope_y = side_y->slope;
	quick->secant_y = side_y->secant;
	quick->reach_y = side_y->reach;

	const bool occlude = (_cull.occlude != NULL) && _cull.occlude->any();

	const bool ready = ((_cull.culls & RENDER_CULL_FRUSTUM) != 0) && !occlude && (_cull.near != CULL_NEAR_NONE) &&
	    (render->display.halved == DISPLAY_HALVED_NONE) && !side_x->none && !side_y->none &&
	    (side_x->slope < CULL_QUICK_SLOPE) && (side_y->slope < CULL_QUICK_SLOPE) &&
	    (side_x->reach < CULL_QUICK_REACH) && (side_y->reach < CULL_QUICK_REACH);

	quick->radius_limit = ready ? CULL_QUICK_RADIUS : 0;
	quick->tvmd = CULL_QUICK_TVMD_NONE;
}

// The depths a sort list tells (render.c's _depth_normalize): with s = depth_scale, negative, o = depth_offset and n
// lists, a point w in front of the eye is in list ((n - 1) * (floor(-s w) + o)) >> 16, all in raw fix16. It is past
// the last, n - 1, from the first w with floor(-s w) + o >= S, S the least with (n - 1) S >= n 2^16. No w before the
// near plane has a list of 0 or more: o is floor(s near), so floor(-s w) + o <= -s (w - near) < 0. With one list
// alone, every point is in it.
void
__cull_depth_update(void)
{
	const render_t * const render = __state.render;

	_cull.near = CULL_NEAR_NONE;
	_cull.far = CULL_FAR_NONE;

	if (render->sort_count < 2) {
		__points_settings_update();

		return;
	}

	_cull.near = render->near;

	const uint32_t last = render->sort_count - 1;
	const int32_t least = (((uint32_t)render->sort_count << 16) + last - 1) / last;

	const int64_t scaled = (int64_t)least - render->depth_offset;
	const int64_t scale = -(int64_t)render->depth_scale;

	// (scaled << 16) / scale, rounded up, when it is a depth fix16 holds: the divider stops the program otherwise.
	if ((scale > 0) && (scaled > 0) && (scaled <= INT32_MAX) && (scaled < (scale << 15)) && (scale <= INT32_MAX)) {
		const fix16_t depth = fix16_div((fix16_t)scaled, (fix16_t)scale);

		_cull.far = (depth < INT32_MAX) ? (depth + 1) : CULL_FAR_NONE;
	}

	__points_settings_update();
}

// The test every mesh pays (#698), in as little code as it can be: the frustum alone, in 32 bits. What it says is seen
// is drawn, which is always right; what it says is out is asked again, for what it leaves aside (_quick_out). A sum
// that passes 32 bits can say either, and is caught there. The mesh's centre goes by the world's matrix and then the
// camera's, which costs less than the matrices' product a mesh out would waste.
bool
__cull_mesh_seen(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
	const cull_quick_t * const quick = &_cull.quick;

	if (vdp2_regs_get()->tvmd != quick->tvmd) {
		_display_ask();
	}

	const fix16_t radius = mesh->bound.radius;

	_cull.counts.meshes++;

	if ((uint32_t)(radius - 1) >= quick->radius_limit) {
		// A mesh with no bound is drawn, and with a limit there is no portal it could be behind
		if ((radius <= MESH_BOUND_NONE) && (quick->radius_limit != 0)) {
			_cull.counts.points += mesh->points_count;

			return true;
		}

		return _mesh_seen(mesh, world_matrix);
	}

	fix16_vec3_t world;

	_center_place(world_matrix, &mesh->bound.center, &world);

	// The camera's rows as each is needed, the depth's first: a mesh out by it pays for no more
	const fix16_t *row = &quick->camera->rotation.row[2].x;
	const fix16_t *coord = &world.x;

	const fix16_t depth = -__row_point_transform(&row, &coord, 2, 0, true);
	const fix16_t grown = radius + ((uint32_t)radius >> CULL_GROWTH_SHIFT) + CULL_QUICK_SLACK;

	// How far the centre is past the plane that says the mesh is out, and how far its sphere takes back
	int32_t past;
	int32_t taken = grown;

	if ((depth + grown) < quick->near) {
		past = quick->near - depth;
	} else if ((depth - grown) >= quick->far) {
		past = depth - quick->far;
	} else {
		const fix16_t x = __row_point_transform(&row, &coord, 0, 1, true);

		past = abs(x) - fix16_mul(quick->slope_x, depth) - quick->reach_x;
		taken = fix16_mul(quick->secant_x, grown);

		if (past <= taken) {
			const fix16_t y = __row_point_transform(&row, &coord, 1, 2, false);

			past = abs(y) - fix16_mul(quick->slope_y, depth) - quick->reach_y;
			taken = fix16_mul(quick->secant_y, grown);

			if (past <= taken) {
				_cull.counts.points += mesh->points_count;

				return true;
			}
		}
	}

	return _quick_out(mesh, world_matrix, past - taken, taken);
}

// A mesh the quick test says is out, seen or not, spare its distance to the plane it is past and taken its radius
// there: out when its numbers fit that test and no matrix stretches its sphere to the view, and asked in full if not.
// Most are out by more than a sphere of twice the radius would be, and for them it is enough that no matrix doubles a
// length, a third of the work of asking for a rotation.
static inline bool __always_inline
_quick_out(const mesh_t *mesh, const fix16_mat43_t *world_matrix, int32_t spare, int32_t taken)
{
	const fix16_vec3_t * const center = &mesh->bound.center;

	if (_coords_under(center, CULL_QUICK_PLACE) && _coords_under(&world_matrix->translation, CULL_QUICK_PLACE) &&
	    ((_cull.quick.camera_quick == CAMERA_QUICK_YES) || _camera_quick_update())) {
		// The floors of the centre's own part in the two matrices' product, a step a unit of each coordinate, which
		// the plane's length can near double
		if ((((spare - taken) >= (2 * 3 * (CULL_QUICK_PLACE >> 16))) && _rows_short(&world_matrix->rotation)) ||
		    ((spare > (int32_t)(2 * (_units_floor(center->x) + _units_floor(center->y) + _units_floor(center->z) + 3))) &&
		        _rows_rigid(&world_matrix->rotation))) {
			_cull.counts.frustum++;

			return false;
		}
	}

	return _mesh_seen(mesh, world_matrix);
}

// The display mode may have changed since the last mesh: the projection is worked out again if it did.
static void __noinline
_display_ask(void)
{
	__render_display_check();

	_cull.quick.tvmd = vdp2_regs_get()->tvmd;
}

static bool __noinline
_camera_quick_update(void)
{
	const fix16_mat43_t * const camera = __state.render->camera_matrix;

	if (_cull.quick.camera_quick == CAMERA_QUICK_NO) {
		return false;
	}

	const bool quick = _camera_rigid(&camera->rotation) && _coords_under(&camera->translation, CULL_QUICK_PLACE);

	if (!_cull.camera_shared) {
		_cull.quick.camera_quick = quick ? CAMERA_QUICK_YES : CAMERA_QUICK_NO;
	}

	return quick;
}

void
__cull_camera_changed(bool shared)
{
	_cull.quick.camera_quick = CAMERA_QUICK_UNKNOWN;
	_cull.camera_shared = _cull.camera_shared || shared;
}

// The whole test: every option, any stretch, in 64 bits.
static bool __noinline
_mesh_seen(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
	const mesh_bound_t * const bound = &mesh->bound;

	// Nothing shows through the portal, wherever the mesh is
	if ((_cull.occlude != NULL) && ((_cull.culls & RENDER_CULL_PORTALS) != 0) && _cull.occlude->portal_closed()) {
		_cull.counts.portals++;

		return false;
	}

	if ((_cull.culls == RENDER_CULL_NONE) || (bound->radius <= MESH_BOUND_NONE) ||
	    (_bits_fold(&world_matrix->translation) >= CULL_WORLD_LIMIT) ||
	    (_bits_fold(&bound->center) >= CULL_CENTER_LIMIT)) {
		_cull.counts.points += mesh->points_count;

		return true;
	}

	const render_t * const render = __state.render;

	// The world's matrix and then the camera's, half the work of the two matrices' product, which the mesh's points
	// take only when it is seen. Each step of the product is floored, so a point of the mesh is off by up to a
	// 2^16th of its coordinates' sum more than its centre here: the growth holds the radius' part, and slack the centre's.
	fix16_vec3_t center;
	cull_sphere_t sphere;

	fix16_mat43_pos3_mul(world_matrix, &bound->center, &center);
	__cull_view_place(&center, &sphere.center);

	const uint32_t slack = CULL_SLACK + _units_floor(bound->center.x) + _units_floor(bound->center.y) +
	    _units_floor(bound->center.z);

	sphere.radius = _radius_grow(bound->radius, slack);

	// The radius is the mesh's own while no way of the matrices is longer than 1, as a rotation's: only a mesh about to
	// be left out pays for asking, and one they stretch is tested again with the radius stretched.
	render_cull_t by;
	by = _sphere_out(&sphere);

	if (by != RENDER_CULL_NONE) {
		const uint32_t stretch = _stretch(world_matrix, render->camera_matrix);

		if (stretch != CULL_ONE) {
			sphere.radius = _radius_stretch(bound->radius, stretch, slack);
			by = (sphere.radius != 0) ? _sphere_out(&sphere) : RENDER_CULL_NONE;
		}

		if (by != RENDER_CULL_NONE) {
			_cull.counts.frustum += (by == RENDER_CULL_FRUSTUM);
			_cull.counts.portals += (by == RENDER_CULL_PORTALS);
			_cull.counts.occluders += (by == RENDER_CULL_OCCLUDERS);

			return false;
		}
	}

	_cull.counts.points += mesh->points_count;

	return true;
}

bool
__cull_mesh_asked(const mesh_t *mesh, const fix16_mat43_t *world_matrix)
{
	const render_mesh_stats_t counts = _cull.counts;
	const bool seen = __cull_mesh_seen(mesh, world_matrix);

	_cull.counts = counts;

	return seen;
}

void
__cull_frame_end(void)
{
	_cull.last_counts = _cull.counts;
	_cull.counts = (render_mesh_stats_t){ 0 };

	if (_cull.occlude != NULL) {
		_cull.occlude->frame_end();
	}
}

render_cull_t
__cull_options_get(void)
{
	return _cull.culls;
}

void
__cull_view_place(const fix16_vec3_t *world, fix16_vec3_t *view)
{
	const render_t * const render = __state.render;

	fix16_mat43_pos3_mul(render->camera_matrix, world, view);

	if (render->display.halved == DISPLAY_HALVED_X) {
		view->x >>= 1;
	} else if (render->display.halved == DISPLAY_HALVED_Y) {
		view->y >>= 1;
	}
}

void
__cull_depths_get(fix16_t *near, fix16_t *far)
{
	*near = max(_cull.near, __state.render->near);
	*far = _cull.far;
}

bool
__cull_side_out(uint32_t way, fix16_t coord)
{
	const cull_side_t * const sides = (way == 0) ? _cull.sides_x : _cull.sides_y;
	const cull_side_t * const side = &sides[__state.render->camera_type];

	return !side->none && (coord < -(side->slope + side->reach));
}

// The first test that says none of a sphere is seen, of the options on, or RENDER_CULL_NONE.
static render_cull_t
_sphere_out(const cull_sphere_t *sphere)
{
	const render_cull_t culls = _cull.culls;

	if (((culls & RENDER_CULL_FRUSTUM) != 0) && _frustum_past(sphere)) {
		return RENDER_CULL_FRUSTUM;
	}

	if (_cull.occlude == NULL) {
		return RENDER_CULL_NONE;
	}

	if (((culls & RENDER_CULL_PORTALS) != 0) && _cull.occlude->portal_past(sphere)) {
		return RENDER_CULL_PORTALS;
	}

	if (((culls & RENDER_CULL_OCCLUDERS) != 0) && _cull.occlude->hidden(sphere)) {
		return RENDER_CULL_OCCLUDERS;
	}

	return RENDER_CULL_NONE;
}

uint32_t
__cull_sqrt_ceil(uint64_t value)
{
	uint64_t root = 0;
	uint64_t rest = value;

	for (uint64_t bit = 1ULL << 62; bit != 0; bit >>= 2) {
		if (rest >= (root + bit)) {
			rest -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
	}

	// A square past (2^32 - 1)^2 would round up past 32 bits: held there.
	return ((rest != 0) && (root != UINT32_MAX)) ? ((uint32_t)root + 1) : (uint32_t)root;
}

// A point times a matrix, as fix16_mat43_pos3_mul's, each of the three sums of products floored by 2^16. In a loop,
// which is two lines of the cache where the three rows one after the other are six: a mesh's work is larger than that,
// so its code comes from memory again for every mesh. The coordinates are read again for each row, so result isn't
// point.
static inline void __always_inline
_center_place(const fix16_mat43_t *matrix, const fix16_vec3_t *point, fix16_vec3_t *result)
{
	const fix16_t *row = &matrix->rotation.row[0].x;
	const fix16_t *translation = &matrix->translation.x;
	const fix16_t *coord = &point->x;
	fix16_t *out = &result->x;
	uint32_t rows = 3;
	uint32_t high;
	uint32_t low;

	__declare_asm("1:\tclrmac\n"
		      "\tmac.l @%[row]+, @%[coord]+\n"
		      "\tmac.l @%[row]+, @%[coord]+\n"
		      "\tmac.l @%[row]+, @%[coord]+\n"
		      "\tadd #-12, %[coord]\n"
		      "\tdt %[rows]\n"
		      "\tsts mach, %[high]\n"
		      "\tsts macl, %[low]\n"
		      "\txtrct %[high], %[low]\n"
		      "\tmov.l @%[translation]+, %[high]\n"
		      "\tadd %[high], %[low]\n"
		      "\tmov.l %[low], @%[out]\n"
		      "\tbf/s 1b\n"
		      "\tadd #4, %[out]\n"
		      : [row] "+r" (row), [coord] "+r" (coord), [translation] "+r" (translation), [out] "+r" (out),
			[rows] "+r" (rows), [high] "=&r" (high), [low] "=&r" (low), "=m" (*result)
		      : "m" (*matrix), "m" (*point)
		      : "mach", "macl", "t");
}

// Whether each coordinate is from -limit up to limit, a power of two.
static inline bool __always_inline
_coords_under(const fix16_vec3_t *vector, uint32_t limit)
{
	return ((((uint32_t)vector->x + limit) | ((uint32_t)vector->y + limit) | ((uint32_t)vector->z + limit)) <
	    (2 * limit));
}

// Whether a matrix makes no distance twice as long: the squares of its nine numbers add up to under 4, and a rotation's
// to 3. The sum's high word after each row, so one that passed 64 bits doesn't come out small: a row's squares are
// under 2^64, and what is kept of the rows before it is under 4.
static inline bool __always_inline
_rows_short(const fix16_mat33_t *rotation)
{
	const fix16_t *a = &rotation->row[0].x;
	const fix16_t *b = a;
	uint32_t high;
	uint32_t bits;

	__declare_asm("\tclrmac\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tsts mach, %[bits]\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tsts mach, %[high]\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tmac.l @%[a]+, @%[b]+\n"
		      "\tor %[high], %[bits]\n"
		      "\tsts mach, %[high]\n"
		      "\tor %[high], %[bits]\n"
		      : [a] "+r" (a), [b] "+r" (b), [high] "=&r" (high), [bits] "=&r" (bits)
		      : "m" (*rotation)
		      : "mach", "macl");

	return (bits < 4);
}

// Whether a matrix makes no distance longer, but for fix16's steps: its rows' products as a rotation's, 1 each with
// itself and 0 with another, each within CULL_RIGID_SLACK, so no row's sum passes 1 and CULL_STRETCH_SLACK
// (_rotation_stretch). One that shortens is said to be stretched, and is asked in full. Each product, less what it
// should be and the slack more, is under twice the slack when it is right, and so is the OR of the six; a row's with
// itself has its high word in the OR too, 1 at most, as a long row's could come out right without it. With the rows no
// longer than 1, a product of two can't pass 32 bits.
static bool __noinline
_rows_rigid(const fix16_mat33_t *rotation)
{
	const fix16_t *a = &rotation->row[0].x;
	const fix16_t *b = a;
	const uint32_t one = CULL_RIGID_SLACK - CULL_ONE;
	uint32_t high;
	uint32_t low;
	uint32_t bits = 0;

	__declare_asm("\t.rept 3\n"
		      CULL_ROWS_PRODUCT
		      "\tadd %[one], %[low]\n"
		      "\tor %[high], %[bits]\n"
		      "\tor %[low], %[bits]\n"
		      "\t.endr\n"
		      // The first row with the second, the second with the third
		      "\tadd #-36, %[a]\n"
		      "\tadd #-24, %[b]\n"
		      "\t.rept 2\n"
		      CULL_ROWS_PRODUCT
		      "\tadd %[slack], %[low]\n"
		      "\tor %[low], %[bits]\n"
		      "\t.endr\n"
		      // The third with the first
		      "\tadd #-36, %[b]\n"
		      CULL_ROWS_PRODUCT
		      "\tadd %[slack], %[low]\n"
		      "\tor %[low], %[bits]\n"
		      : [a] "+r" (a), [b] "+r" (b), [high] "=&r" (high), [low] "=&r" (low), [bits] "+r" (bits)
		      : [one] "r" (one), [slack] "i" (CULL_RIGID_SLACK), "m" (*rotation)
		      : "mach", "macl");

	return (bits < (2 * CULL_RIGID_SLACK));
}

static inline bool __always_inline
_camera_rigid(const fix16_mat33_t *rotation)
{
	if (_rotation_differs(&_cull.camera_rotation, rotation)) {
		_camera_stretch_update(rotation);
	}

	return (_cull.camera_stretch == CULL_ONE);
}

static void __noinline
_camera_stretch_update(const fix16_mat33_t *rotation)
{
	_cull.camera_rotation = *rotation;
	_cull.camera_stretch = _rotation_stretch(rotation);
}

// No less than any of the coordinates' distances from 0, less a step for the ones under it.
static inline uint32_t __always_inline
_bits_fold(const fix16_vec3_t *vector)
{
	return (uint32_t)((vector->x ^ (vector->x >> 31)) | (vector->y ^ (vector->y >> 31)) |
	    (vector->z ^ (vector->z >> 31)));
}

// The whole units a coordinate is from 0, rounded down.
static inline uint32_t __always_inline
_units_floor(fix16_t coord)
{
	return ((coord < 0) ? -(uint32_t)coord : (uint32_t)coord) >> 16;
}

// A radius, its growth and slack, held in fix16.
static inline fix16_t __always_inline
_radius_grow(uint32_t radius, uint32_t slack)
{
	const uint32_t sum = radius + (radius >> CULL_GROWTH_SHIFT) + slack;

	return (sum > (uint32_t)INT32_MAX) ? INT32_MAX : (fix16_t)sum;
}

// The sphere wholly out of the view: before the near plane, past the last sort list, or past a side, OUTCODE_OFF's
// margin past it, where no face, nor any piece a cut leaves of one, is on the screen (render.h, #928).
static bool
_frustum_past(const cull_sphere_t *sphere)
{
	const render_t * const render = __state.render;

	const fix16_t depth = -sphere->center.z;
	const fix16_t radius = sphere->radius;

	// In 64 bits: a depth and a radius in fix16 can add up past it.
	const int64_t farthest = (int64_t)depth + radius;

	if (((farthest < _cull.near) && (farthest < render->near)) || (((int64_t)depth - radius) >= _cull.far)) {
		return true;
	}

	const camera_type_t camera = render->camera_type;

	return _side_past(&_cull.sides_x[camera], sphere->center.x, depth, radius) ||
	    _side_past(&_cull.sides_y[camera], sphere->center.y, depth, radius);
}

static inline bool __always_inline
_side_past(const cull_side_t *side, fix16_t coord, fix16_t depth, fix16_t radius)
{
	if (side->none) {
		return false;
	}

	const uint32_t distance = (coord < 0) ? -(uint32_t)coord : (uint32_t)coord;

	// Under 2^63: a slope is under 2^31 / sqrt(2) (render.c, OFF_DISTANCE_MIN), and so are its secant and each product
	// under 2^62.
	return (((int64_t)distance << 16) >
	    (((int64_t)side->slope * depth) + ((int64_t)side->secant * radius) + ((int64_t)side->reach << 16)));
}

// How much longer the two matrices together can make a distance, in fix16: CULL_ONE when neither can but for fix16's
// steps, or 0 when it isn't known. The camera's own is kept with the matrix it is of: a program can write it at any
// time (camera_matrix_get), and seldom does.
static uint32_t
_stretch(const fix16_mat43_t *world_matrix, const fix16_mat43_t *camera_matrix)
{
	(void)_camera_rigid(&camera_matrix->rotation);

	const uint32_t world_stretch = _rotation_stretch(&world_matrix->rotation);

	if (_cull.camera_stretch == CULL_ONE) {
		return world_stretch;
	}

	// Each under 32 * sqrt(3) * sqrt(3), so the product fits.
	return (uint32_t)((((uint64_t)world_stretch * _cull.camera_stretch) + CULL_ONE - 1) >> 16);
}

static inline bool __always_inline
_rotation_differs(const fix16_mat33_t *a, const fix16_mat33_t *b)
{
	uint32_t bits = 0;

	for (uint32_t i = 0; i < 3; i++) {
		bits |= a->row[i].x ^ b->row[i].x;
		bits |= a->row[i].y ^ b->row[i].y;
		bits |= a->row[i].z ^ b->row[i].z;
	}

	return (bits != 0);
}

// A row's length squared, 2^32 a unit: three squares of up to 2^62, so it fits.
static inline uint64_t __always_inline
_row_square(const fix16_vec3_t *row)
{
	return (uint64_t)((int64_t)row->x * row->x) + (uint64_t)((int64_t)row->y * row->y) +
	    (uint64_t)((int64_t)row->z * row->z);
}

// A matrix's: the square of the longest is at most the largest sum of a row of M M', M the matrix (its norm is no more
// than the largest of its rows' sums), which is 1 for a rotation and s^2 for one scaled by s.
static uint32_t
_rotation_stretch(const fix16_mat33_t *rotation)
{
	const fix16_vec3_t * const row = rotation->row;

	const uint64_t square_x = _row_square(&row[0]);
	const uint64_t square_y = _row_square(&row[1]);
	const uint64_t square_z = _row_square(&row[2]);

	// The limit is a power of two, so the OR reaches it when one does.
	if ((square_x | square_y | square_z) >= CULL_ROW_LIMIT) {
		return 0;
	}

	const fix16_t xx = (fix16_t)(square_x >> 16);
	const fix16_t yy = (fix16_t)(square_y >> 16);
	const fix16_t zz = (fix16_t)(square_z >> 16);
	const fix16_t xy = abs(fix16_vec3_inline_dot(&row[0], &row[1]));
	const fix16_t xz = abs(fix16_vec3_inline_dot(&row[0], &row[2]));
	const fix16_t yz = abs(fix16_vec3_inline_dot(&row[1], &row[2]));

	const fix16_t square = max(max(xx + xy + xz, yy + xy + yz), zz + xz + yz);

	if (square <= (CULL_ONE + CULL_STRETCH_SLACK)) {
		return CULL_ONE;
	}

	// The root in raw fix16 of a raw fix16 is the root of it times 2^16, and a step a product for their floors.
	return __cull_sqrt_ceil((uint64_t)((uint32_t)square + 3) << 16);
}

// The radius of the sphere a mesh's becomes when its matrices stretch it, or 0 when that isn't known or passes fix16.
// The slack is of the coordinates' floors, which the camera's matrix stretches too.
static fix16_t
_radius_stretch(fix16_t radius, uint32_t stretch, uint32_t slack)
{
	const uint64_t stretched = (((uint64_t)(uint32_t)radius * stretch) >> 16) + 1;
	const uint64_t stretched_slack = (((uint64_t)slack * stretch) >> 16) + slack;

	if ((stretch == 0) || ((stretched + stretched_slack) > (uint64_t)INT32_MAX)) {
		return 0;
	}

	return _radius_grow((uint32_t)stretched, (uint32_t)stretched_slack);
}
