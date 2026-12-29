/**
 *    Name:         occlude.c
 *    Description:  libmic3d's occluders and portals (#702): what a program says hides or frames a part of the view,
 *                  against which the cull (cull.c) tests each mesh's bounding sphere before a point is transformed. An
 *                  occluder is a flat four-sided face: a mesh wholly behind it, as the camera sees it, is left out. A
 *                  portal is an opening between two rooms: what is drawn between render_portal_enter and
 *                  render_portal_leave shows only inside the rectangle of the screen the opening takes.
 *    Version:      0.3.1
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.3.1: its calls stop while a list is posted, #1140);
 *                  24-12-2026 (0.3.0: reached by pointers, and a portal's faces clipped as the list is made, #1021)
 *                  24-12-2026 (0.2.0: a portal's faces clipped to its rectangle, #1016)
 *                  24-12-2026 (0.1.1: the quick test is told when there is one, #698)
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include "internal.h"

#define OCCLUDE_CORNERS		4
// An occluder's planes: one through the eye and each of its sides, and its own.
#define OCCLUDER_PLANES		(OCCLUDE_CORNERS + 1)
#define PORTAL_SIDES		4
// 1.0 in fix16.
#define OCCLUDE_ONE		0x00010000
// The dots an occluder's sides are drawn in, and a portal's out. A corner's screen point is the dot under its place
// (render.c, _screen_coord_calculate), up to a dot off it, and so is a mesh's point.
#define OCCLUDE_DOTS		2
// Under this scale, in fix16, those dots are past fix16's units: nothing is hidden, and a portal frames everything.
#define OCCLUDE_SCALE_MIN	8
#define OCCLUDE_INSET_MAX	(INT32_MAX / 2)
// A portal's side is as far out as this at most, dots across for one in front of the eye: past any screen's side (the
// narrowest field of view libmic3d takes a side of, render.c's OFF_DISTANCE_MIN, isn't), and its square fits.
#define PORTAL_SLOPE_SHIFT	6
#define PORTAL_SLOPE_MAX	(OCCLUDE_ONE << PORTAL_SLOPE_SHIFT)
// The bits a plane's normal keeps: its products with a point in fix16, three added, fit 64 bits.
#define PLANE_BITS		29
// The bits of a side or a corner whose cross product fits 64 bits, two products of them subtracted.
#define CROSS_BITS		30

// The points n . p >= offset, n whole numbers of any length and p in raw fix16.
typedef struct {
	int32_t normal[3];
	// n's length, rounded up.
	uint32_t length;
	int64_t offset;
} plane_t;

typedef struct {
	plane_t planes[OCCLUDER_PLANES];
} occluder_t;

// A side of a portal's rectangle, as cull.c's cull_side_t but one side alone: a point w in front of the eye is past it
// when its coordinate, turned to that side, is over slope * w + reach.
typedef struct {
	fix16_t slope;
	fix16_t secant;
	fix16_t reach;
} portal_side_t;

typedef struct {
	// x's most, x's least, y's most, y's least.
	portal_side_t sides[PORTAL_SIDES];
	// Nothing shows through it.
	bool closed;
	// No rectangle: the whole screen.
	bool whole;
	// The rectangle in dots, what its faces are drawn in (#1016): the opening's and the ones' outside it, the dots of
	// its sides too, with none of the two dots the sides above are out by.
	window_t window;
} portal_t;

// The frame's commands of indices first to end, less one, were drawn in a window (#1016).
typedef struct {
	uint16_t first;
	uint16_t end;
	window_t window;
} drawn_t;

typedef struct {
	occluder_t occluders[CONFIG_MIC3D_OCCLUDERS_COUNT];
	uint32_t occluders_count;
	portal_t portals[CONFIG_MIC3D_PORTALS_COUNT];
	uint32_t portals_count;
	drawn_t drawn[CONFIG_MIC3D_WINDOWS_COUNT];
	uint32_t drawn_count;
	// The last of them is still being drawn in.
	bool drawing;
} occlude_t;

static occlude_t _occlude;

static void _portal_window_cut(portal_t *portal, const fix16_vec3_t *view);
static void _portal_window_set(void);
static void _drawn_begin(const window_t *window);
static void _drawn_end(void);
static const drawn_t *_drawn_find(const drawn_t *last, uint32_t index);
static bool _cmdt_window_cut(vdp1_cmdt_t *cmdt, const window_t *window, bool *crosses);
static uint32_t _windows_iterate(void);
static inline bool _window_same(const window_t *a, const window_t *b);
static void _reset(void);
static void _frame_end(void);
static bool _any(void);
static bool _portal_closed(void);
static bool _portal_past(const cull_sphere_t *sphere);
static bool _hidden(const cull_sphere_t *sphere);
static fix16_t _inset_calculate(void);
static uint32_t _shift_calculate(const int64_t *values, uint32_t bits);
static void _cross(const fix16_vec3_t *a, const fix16_vec3_t *b, int64_t *result);
static void _plane_make(plane_t *plane, const int64_t *normal);
static void _plane_flip(plane_t *plane);
static inline int64_t _plane_dot(const plane_t *plane, const fix16_vec3_t *p);
static bool _occluder_make(occluder_t *occluder, const fix16_vec3_t *corners);
static inline bool _occluder_hides(const occluder_t *occluder, const cull_sphere_t *sphere, uint32_t reach);

static const occlude_ops_t _ops = {
	.reset = _reset,
	.frame_end = _frame_end,
	.any = _any,
	.portal_closed = _portal_closed,
	.portal_past = _portal_past,
	.hidden = _hidden
};

bool
render_occluder_add(const fix16_vec3_t *corners)
{
	POSTED_CHECK();

	assert(corners != NULL);

	__render_display_check();

	if (((__cull_options_get() & RENDER_CULL_OCCLUDERS) == 0) ||
	    (_occlude.occluders_count == CONFIG_MIC3D_OCCLUDERS_COUNT)) {
		return false;
	}

	fix16_vec3_t view[OCCLUDE_CORNERS];
	fix16_t near;
	fix16_t far;

	__cull_depths_get(&near, &far);

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		__cull_view_place(&corners[i], &view[i]);

		// What of it is cut by the near plane or past the far one isn't drawn, and hides nothing.
		if ((-view[i].z < near) || (-view[i].z >= far)) {
			return false;
		}
	}

	if (!_occluder_make(&_occlude.occluders[_occlude.occluders_count], view)) {
		return false;
	}

	_occlude.occluders_count++;

	__cull_occlude_set(&_ops);
	__cull_quick_update();

	return true;
}

bool
render_portal_enter(const fix16_vec3_t *corners)
{
	POSTED_CHECK();

	assert(corners != NULL);
	assert(_occlude.portals_count < CONFIG_MIC3D_PORTALS_COUNT);

	__render_display_check();

	const render_t * const render = __state.render;
	const portal_t * const outer =
	    (_occlude.portals_count == 0) ? NULL : &_occlude.portals[_occlude.portals_count - 1];
	portal_t * const portal = &_occlude.portals[_occlude.portals_count];

	_occlude.portals_count++;

	__cull_occlude_set(&_ops);
	__cull_quick_update();

	if (outer != NULL) {
		*portal = *outer;
	} else {
		portal->closed = false;
		portal->whole = true;
		portal->window = (window_t){
			.left = -render->clip_x,
			.right = render->clip_x,
			.top = -render->clip_y,
			.bottom = render->clip_y
		};
	}
	_portal_window_set();

	if (((__cull_options_get() & RENDER_CULL_PORTALS) == 0) || portal->closed) {
		return !portal->closed;
	}

	fix16_vec3_t view[OCCLUDE_CORNERS];
	uint32_t behind = 0;
	uint32_t before = 0;

	fix16_t near;
	fix16_t far;

	__cull_depths_get(&near, &far);

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		__cull_view_place(&corners[i], &view[i]);

		behind += (view[i].z >= 0);
		before += (-view[i].z < near);
	}

	const bool perspective = (render->camera_type == CAMERA_TYPE_PERSPECTIVE);

	if (behind == OCCLUDE_CORNERS) {
		portal->closed = true;

		return false;
	}

	// A corner at the eye's sides or behind it has no place on the screen, and one before the near plane can have the
	// eye nearly in the opening: what the opening frames is then what is outside it, which is always right.
	if (perspective && (before != 0)) {
		return true;
	}

	const fix16_t inset = _inset_calculate();

	fix16_t most[2] = { INT32_MIN, INT32_MIN };
	fix16_t least[2] = { INT32_MAX, INT32_MAX };

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		const fix16_t coords[2] = { view[i].x, view[i].y };
		const fix16_t depth = -view[i].z;

		for (uint32_t way = 0; way < 2; way++) {
			fix16_t at;

			at = coords[way];

			if (perspective) {
				const uint32_t distance = (at < 0) ? -(uint32_t)at : (uint32_t)at;

				if ((distance >> PORTAL_SLOPE_SHIFT) >= (uint32_t)depth) {
					at = (at < 0) ? -PORTAL_SLOPE_MAX : PORTAL_SLOPE_MAX;
				} else {
					at = fix16_div(at, depth);
				}
			}

			most[way] = max(most[way], at);
			least[way] = min(least[way], at);
		}
	}

	for (uint32_t i = 0; i < PORTAL_SIDES; i++) {
		const uint32_t way = i / 2;
		// Held in fix16: an orthographic camera's corner can be at its end.
		const int64_t side = (int64_t)(((i & 1) == 0) ? most[way] : -(int64_t)least[way]) + inset;
		const fix16_t at = (side > INT32_MAX) ? INT32_MAX : (fix16_t)side;
		portal_side_t * const own = &portal->sides[i];

		if (portal->whole || (at < (perspective ? own->slope : own->reach))) {
			own->slope = perspective ? at : 0;
			own->reach = perspective ? 0 : at;
			own->secant = perspective ? (fix16_t)__cull_sqrt_ceil(((uint64_t)OCCLUDE_ONE * OCCLUDE_ONE) +
			    (uint64_t)((int64_t)at * at)) : OCCLUDE_ONE;
		}
	}
	portal->whole = false;

	// The two rectangles, or a rectangle and the screen, apart: a side's most under its least.
	for (uint32_t way = 0; way < 2; way++) {
		const portal_side_t * const high = &portal->sides[way * 2];
		const portal_side_t * const low = &portal->sides[(way * 2) + 1];
		const int64_t room = (int64_t)high->slope + low->slope + high->reach + low->reach;

		if ((room < 0) || __cull_side_out(way, high->slope + high->reach) ||
		    __cull_side_out(way, low->slope + low->reach)) {
			portal->closed = true;
		}
	}

	if (!portal->closed) {
		_portal_window_cut(portal, view);
		_portal_window_set();
	}

	return !portal->closed;
}

void
render_portal_leave(void)
{
	POSTED_CHECK();

	assert(_occlude.portals_count > 0);

	_occlude.portals_count--;

	__cull_quick_update();
	_portal_window_set();
}

static bool
_any(void)
{
	return ((_occlude.occluders_count | _occlude.portals_count) != 0);
}

static void
_reset(void)
{
	_occlude.occluders_count = 0;
	_occlude.portals_count = 0;
	_occlude.drawn_count = 0;
	_occlude.drawing = false;
}

static void
_frame_end(void)
{
	// Every room entered is left before its frame ends.
	assert(_occlude.portals_count == 0);

	if (_occlude.occluders_count != 0) {
		_occlude.occluders_count = 0;

		// The next frame's meshes take the quick test again (#698)
		__cull_quick_update();
	}
}

static bool
_portal_closed(void)
{
	return (_occlude.portals_count != 0) && _occlude.portals[_occlude.portals_count - 1].closed;
}

static bool
_portal_past(const cull_sphere_t *sphere)
{
	if (_occlude.portals_count == 0) {
		return false;
	}

	const portal_t * const portal = &_occlude.portals[_occlude.portals_count - 1];

	if (portal->whole) {
		return portal->closed;
	}

	const fix16_t depth = -sphere->center.z;
	const int64_t coords[PORTAL_SIDES] = {
		sphere->center.x, -(int64_t)sphere->center.x, sphere->center.y, -(int64_t)sphere->center.y
	};

	for (uint32_t i = 0; i < PORTAL_SIDES; i++) {
		const portal_side_t * const side = &portal->sides[i];

		// A slope is at most 64 and two dots: each product under 2^54, and the coordinate's under 2^48.
		if (((coords[i] - side->reach) * OCCLUDE_ONE) >
		    (((int64_t)side->slope * depth) + ((int64_t)side->secant * sphere->radius))) {
			return true;
		}
	}

	return false;
}

static bool
_hidden(const cull_sphere_t *sphere)
{
	if (_occlude.occluders_count == 0) {
		return false;
	}

	const render_t * const render = __state.render;

	// Behind the eye nothing is hidden, and the dots an occluder is drawn in by are more units the farther it is.
	const fix16_t depth = -sphere->center.z;
	const fix16_t inset = _inset_calculate();

	if (depth <= 0) {
		return false;
	}

	const uint32_t dots = (render->camera_type == CAMERA_TYPE_PERSPECTIVE) ?
	    ((uint32_t)(((uint64_t)(uint32_t)inset * (uint32_t)depth) >> 16) + 1) : (uint32_t)inset;
	const uint32_t reach = (uint32_t)sphere->radius + dots;

	for (uint32_t i = 0; i < _occlude.occluders_count; i++) {
		if (_occluder_hides(&_occlude.occluders[i], sphere, reach)) {
			return true;
		}
	}

	return false;
}

// The part of the screen the opening's corners take, in view space and in front of the eye, of the one outside it.
static void
_portal_window_cut(portal_t *portal, const fix16_vec3_t *view)
{
	window_t * const window = &portal->window;
	window_t own = { .left = INT16_MAX, .right = INT16_MIN, .top = INT16_MAX, .bottom = INT16_MIN };

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		const int16_vec2_t point = __render_view_point_project(&view[i]);

		own.left = min(own.left, point.x);
		own.right = max(own.right, point.x);
		own.top = min(own.top, point.y);
		own.bottom = max(own.bottom, point.y);
	}

	window->left = max(window->left, own.left);
	window->right = min(window->right, own.right);
	window->top = max(window->top, own.top);
	window->bottom = min(window->bottom, own.bottom);

	if ((window->left > window->right) || (window->top > window->bottom)) {
		portal->closed = true;
	}
}

// What the next meshes' faces show in: the portal entered last's, when it has a rectangle.
static void
_portal_window_set(void)
{
	const portal_t * const portal =
	    (_occlude.portals_count == 0) ? NULL : &_occlude.portals[_occlude.portals_count - 1];
	const bool windowed = (portal != NULL) && !portal->whole && !portal->closed &&
	    ((__cull_options_get() & RENDER_CULL_PORTAL_FACES) != 0);

	_drawn_end();
	if (windowed) {
		_drawn_begin(&portal->window);
	}
}

// The commands from here on are drawn in a window.
static void
_drawn_begin(const window_t *window)
{
	const uint32_t first = __render_cmdts_count_get();
	const uint32_t count = _occlude.drawn_count;

	// Left and entered again with nothing between
	if ((count != 0) && (_occlude.drawn[count - 1].end == first) &&
	    _window_same(&_occlude.drawn[count - 1].window, window)) {
		_occlude.drawing = true;

		return;
	}

	if (count == CONFIG_MIC3D_WINDOWS_COUNT) {
		return;
	}

	_occlude.drawn[count].first = first;
	_occlude.drawn[count].window = *window;
	_occlude.drawn_count = count + 1;
	_occlude.drawing = true;
}

static void
_drawn_end(void)
{
	if (!_occlude.drawing) {
		return;
	}
	_occlude.drawing = false;

	drawn_t * const drawn = &_occlude.drawn[_occlude.drawn_count - 1];

	drawn->end = __render_cmdts_count_get();
	if (drawn->end == drawn->first) {
		_occlude.drawn_count--;

		return;
	}

	__state.render->windows_iterate = _windows_iterate;
}

// The window a command was drawn in, or NULL. Asked first of the last one's: the faces of a room are often together.
static const drawn_t *
_drawn_find(const drawn_t *last, uint32_t index)
{
	if ((last != NULL) && (index >= last->first) && (index < last->end)) {
		return last;
	}

	for (uint32_t i = 0; i < _occlude.drawn_count; i++) {
		const drawn_t * const drawn = &_occlude.drawn[i];

		if ((index >= drawn->first) && (index < drawn->end)) {
			return drawn;
		}
	}

	return NULL;
}

// Whether a command shows in its window. One that crosses its sides is given the VDP1's user clipping, drawn inside: it
// stays turned as it is on the whole screen, so the dots are the same.
static bool
_cmdt_window_cut(vdp1_cmdt_t *cmdt, const window_t *window, bool *crosses)
{
	int16_vec2_t box[OCCLUDE_CORNERS];
	const int16_vec2_t * const corners = __render_cmdt_corners_get(cmdt, box);

	int32_t left = corners[0].x;
	int32_t right = left;
	int32_t top = corners[0].y;
	int32_t bottom = top;

	for (uint32_t i = 1; i < OCCLUDE_CORNERS; i++) {
		const int32_t x = corners[i].x;
		const int32_t y = corners[i].y;

		left = min(left, x);
		right = max(right, x);
		top = min(top, y);
		bottom = max(bottom, y);
	}

	if ((right < window->left) || (left > window->right) || (bottom < window->top) || (top > window->bottom)) {
		return false;
	}

	*crosses = (left < window->left) || (right > window->right) || (top < window->top) || (bottom > window->bottom);
	if (*crosses) {
		cmdt->cmd_pmod = (cmdt->cmd_pmod & ~(PMOD_USER_CLIPPING_MASK | PMOD_PRE_CLIPPING_DISABLE)) |
		    PMOD_USER_CLIPPING_INSIDE;
	}

	return true;
}

// As sort.c's __sort_iterate, for a frame with commands drawn in a portal's window (#1016): the ones outside it are
// left out, and before one that crosses its sides goes a command that sets the VDP1's user clipping coordinates, which
// it has one of, when they are another window's. Returns how many it left out.
static uint32_t
_windows_iterate(void)
{
	render_t * const render = __state.render;
	sort_t * const sort = __state.sort;

	assert(sort->sort_lists_pool != NULL);

	const sort_single_t * const singles = sort->singles_pool;
	vdp1_cmdt_t * const cmdts = render->cmdts_pool;
	const uint32_t link_base = render->sort_link;
	sort_list_t * const first_list = sort->sort_lists_pool;

	vdp1_cmdt_t *last_cmdt = render->sort_cmdt;
	const drawn_t *drawn = NULL;
	const window_t *set = NULL;
	uint32_t left_out = 0;

	for (sort_list_t *list_head = &first_list[sort->max_depth]; list_head >= first_list; list_head--) {
		uint32_t index = list_head->head;

		list_head->head = 0;

		for (; index != 0; index = singles[index].next_single) {
			vdp1_cmdt_t * const cmdt = &cmdts[index - 1];
			const drawn_t * const own = _drawn_find(drawn, index - 1);

			if (own != NULL) {
				bool crosses;

				drawn = own;
				if (!_cmdt_window_cut(cmdt, &own->window, &crosses)) {
					left_out++;
					continue;
				}

				if (crosses && ((set == NULL) || !_window_same(set, &own->window))) {
					vdp1_cmdt_t * const window_cmdt = __render_window_cmdt_make(&own->window);

					set = &own->window;
					vdp1_cmdt_link_set(last_cmdt, (window_cmdt - cmdts) + link_base);
					last_cmdt = window_cmdt;
				}
			}

			vdp1_cmdt_link_set(last_cmdt, (index - 1) + link_base);
			last_cmdt = cmdt;
		}
	}

	// The list has one command at least, for render_end to end it with
	if (last_cmdt == render->sort_cmdt) {
		last_cmdt = __render_window_cmdt_make(&_occlude.drawn[0].window);
		vdp1_cmdt_link_set(render->sort_cmdt, (last_cmdt - cmdts) + link_base);
	}

	render->sort_cmdt = last_cmdt;
	_occlude.drawn_count = 0;

	return left_out;
}

static inline bool
_window_same(const window_t *a, const window_t *b)
{
	return (a->left == b->left) && (a->right == b->right) && (a->top == b->top) && (a->bottom == b->bottom);
}

// OCCLUDE_DOTS dots: with the perspective camera a slope, with the orthographic one units.
static fix16_t
_inset_calculate(void)
{
	const render_t * const render = __state.render;
	const fix16_t scale = (render->camera_type == CAMERA_TYPE_PERSPECTIVE) ? render->screen_distance :
	    render->ortho_size;

	return (scale < OCCLUDE_SCALE_MIN) ? OCCLUDE_INSET_MAX : (fix16_div(fix16_int32_from(OCCLUDE_DOTS), scale) + 1);
}

// How many bits the largest of three numbers has over `bits`.
static uint32_t
_shift_calculate(const int64_t *values, uint32_t bits)
{
	uint64_t all = 0;

	for (uint32_t i = 0; i < 3; i++) {
		all |= (uint64_t)((values[i] < 0) ? -values[i] : values[i]);
	}

	uint32_t shift = 0;

	while ((all >> shift) >= (1ULL << bits)) {
		shift++;
	}

	return shift;
}

static void
_cross(const fix16_vec3_t *a, const fix16_vec3_t *b, int64_t *result)
{
	const int64_t whole_a[3] = { a->x, a->y, a->z };
	const int64_t whole_b[3] = { b->x, b->y, b->z };
	const uint32_t shift_a = _shift_calculate(whole_a, CROSS_BITS);
	const uint32_t shift_b = _shift_calculate(whole_b, CROSS_BITS);

	const int64_t ax = a->x >> shift_a;
	const int64_t ay = a->y >> shift_a;
	const int64_t az = a->z >> shift_a;
	const int64_t bx = b->x >> shift_b;
	const int64_t by = b->y >> shift_b;
	const int64_t bz = b->z >> shift_b;

	result[0] = (ay * bz) - (az * by);
	result[1] = (az * bx) - (ax * bz);
	result[2] = (ax * by) - (ay * bx);
}

// A plane through the origin with this normal, cut to PLANE_BITS.
static void
_plane_make(plane_t *plane, const int64_t *normal)
{
	const uint32_t shift = _shift_calculate(normal, PLANE_BITS);

	uint64_t square = 0;

	for (uint32_t i = 0; i < 3; i++) {
		const int32_t n = (int32_t)(normal[i] >> shift);

		plane->normal[i] = n;
		square += (uint64_t)((int64_t)n * n);
	}

	plane->length = __cull_sqrt_ceil(square);
	plane->offset = 0;
}

static void
_plane_flip(plane_t *plane)
{
	for (uint32_t i = 0; i < 3; i++) {
		plane->normal[i] = -plane->normal[i];
	}
	plane->offset = -plane->offset;
}

static inline int64_t __always_inline
_plane_dot(const plane_t *plane, const fix16_vec3_t *p)
{
	return ((int64_t)plane->normal[0] * p->x) + ((int64_t)plane->normal[1] * p->y) +
	    ((int64_t)plane->normal[2] * p->z);
}

// The planes of an occluder from its corners in view space, all in front of the eye. False when it is seen edge on.
static bool
_occluder_make(occluder_t *occluder, const fix16_vec3_t *corners)
{
	const bool perspective = (__state.render->camera_type == CAMERA_TYPE_PERSPECTIVE);

	int64_t normal[3];

	// Its middle, a quarter of each corner: what is on the inner side of each side's plane.
	const fix16_vec3_t middle = {
		.x = (corners[0].x >> 2) + (corners[1].x >> 2) + (corners[2].x >> 2) + (corners[3].x >> 2),
		.y = (corners[0].y >> 2) + (corners[1].y >> 2) + (corners[2].y >> 2) + (corners[3].y >> 2),
		.z = (corners[0].z >> 2) + (corners[1].z >> 2) + (corners[2].z >> 2) + (corners[3].z >> 2)
	};

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		const fix16_vec3_t * const a = &corners[i];
		const fix16_vec3_t * const b = &corners[(i + 1) % OCCLUDE_CORNERS];
		plane_t * const plane = &occluder->planes[i];

		if (perspective) {
			_cross(a, b, normal);
			_plane_make(plane, normal);
		} else {
			// Along the axis, so its normal is the side's turned a quarter.
			normal[0] = (int64_t)b->y - a->y;
			normal[1] = (int64_t)a->x - b->x;
			normal[2] = 0;
			_plane_make(plane, normal);
			plane->offset = _plane_dot(plane, a);
		}

		if (_plane_dot(plane, &middle) < plane->offset) {
			_plane_flip(plane);
		}
	}

	// Its own, by its two diagonals, through its farthest corner: a face not quite flat hides what is behind all of it.
	const fix16_vec3_t across = {
		.x = (corners[2].x >> 1) - (corners[0].x >> 1),
		.y = (corners[2].y >> 1) - (corners[0].y >> 1),
		.z = (corners[2].z >> 1) - (corners[0].z >> 1)
	};
	const fix16_vec3_t down = {
		.x = (corners[3].x >> 1) - (corners[1].x >> 1),
		.y = (corners[3].y >> 1) - (corners[1].y >> 1),
		.z = (corners[3].z >> 1) - (corners[1].z >> 1)
	};

	plane_t * const own = &occluder->planes[OCCLUDE_CORNERS];

	_cross(&across, &down, normal);
	_plane_make(own, normal);

	// The eye is before it: the origin, or, with the orthographic camera, z's end.
	const int64_t facing = perspective ? _plane_dot(own, &middle) : -(int64_t)own->normal[2];

	if (facing == 0) {
		return false;
	}
	if (facing < 0) {
		_plane_flip(own);
	}

	int64_t farthest = INT64_MIN;

	for (uint32_t i = 0; i < OCCLUDE_CORNERS; i++) {
		farthest = max(farthest, _plane_dot(own, &corners[i]));
	}
	own->offset = farthest;

	return true;
}

static inline bool __always_inline
_occluder_hides(const occluder_t *occluder, const cull_sphere_t *sphere, uint32_t reach)
{
	for (uint32_t i = 0; i < OCCLUDER_PLANES; i++) {
		const plane_t * const plane = &occluder->planes[i];

		// The length is under 2^29.8 and the reach under 2^32: their product under 2^62.
		if ((_plane_dot(plane, &sphere->center) - plane->offset) < (int64_t)((uint64_t)plane->length * reach)) {
			return false;
		}
	}

	return true;
}
