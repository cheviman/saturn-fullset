/**
 *    Name:         mesh_view.c
 *    Description:  A model seen from a fixed side (#1048): the view's file, the exact picture from each place of it and the
 *                  order of the faces that draws it (mesh_view.h).
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.2.0: mesh_view_project, #1051); 27-12-2026 (0.1.1: the faces from the place that has the most, and the polygons, #1050)
 *    Author:       Sebastian Toyos
 *
 *    The file is lines of a name and its numbers; # starts a comment. The camera's place is told in the model's own axes, as
 *    libmic3d has them, Y up, and it goes round the Y axis:
 *      distance <units> [<units>]           from the axis: one value, or the least and the most
 *      height <units> [<units>]             the eye's Y
 *      turn <degrees> [<degrees>]           from +Z, which is 0, to +X, which is 90; the second can be past 360
 *      steps <count>                        how many places are looked at along each of those with two values, 5
 *      target <x> <y> <z>                   the point in the middle of the screen, the model's own middle if not given
 *      fov <degrees> <dots>                 render_perspective_set's angle and the screen's width, 90 and 352
 *      light <x> <y> <z> <red> <green> <blue>   one of up to three: the way it goes, and its colour, 0 to 31 a channel
 *
 *    A PICTURE is worked out from each place, the quads walked dot by dot as the VDP1 does (vdp1_quad.c) between the corners
 *    libmic3d gives it, whole dots cut down. The exact one has in each dot the nearest of the faces that look at the camera.
 *    Of two faces that are as near as each other to a dot's own depth, as they are along an edge they share, either is right.
 *    What the screen's edge would leave out counts as seen: the model can be anywhere on it.
 *
 *    THE LIST has the faces that are the exact picture's in any dot from any place. All of them are drawn from every place,
 *    without asking which way they look, so one that is seen from one end of the range only must be covered at the other.
 *    Where a dot is face A's and B covers it, A goes after B: how many dots ask that of each two faces is counted over all the
 *    places. The next face drawn is each time one that nothing left to draw has to come before. When there is none, the faces
 *    left cover each other in a ring, and the one that leaves the fewest dots wrong goes. Then each face is tried at every
 *    other place of the list, and moved while that leaves fewer.
 *    //? The places between the ones looked at aren't: a range wide for its steps can show a face there that isn't written.
 */

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mesh_view.h"
#include "vdp1_quad.h"

#define VIEW_LINE_MAX 512
#define VIEW_NUMBERS_MAX 6
#define VIEW_STEPS 5
#define VIEW_STEPS_MAX 64
#define VIEW_PLACES_MAX 4096
#define VIEW_FOV 90.0
#define VIEW_WIDTH 352.0
#define FIX16_ONE 0x10000
#define CHANNEL_MAX 31
#define CHANNEL_BITS 5
#define COLOR_RGB 0x8000
// A Gouraud entry that leaves a channel as it is (VDP1 User's Manual ST-013-R3, Table 5.3, p. 64).
#define ENTRY_NEUTRAL 16
// The most times the list is gone over to move its faces.
#define ORDER_PASSES 32
#define PI 3.14159265358979323846

typedef struct {
	double eye[3];
	double axes[3][3];    // right, up and ahead
	double distance, height, turn;
} Place;

// The picture being worked out: a box of dots, and in each the nearest face and one over its distance, how much that
// changes from a dot to the next, and the last face drawn.
typedef struct {
	int x, y, w, h;
	int *nearest;
	double *depth;
	double *slope;
	int *drawn;
	size_t cap;
	int face;             // the one being walked
	double face_slope;
	int seen;             // counted: what this face adds
	int marks;
} Picture;

// The faces as they are from a place.
typedef struct {
	int (*dots)[2];       // each point's
	double *depths;
	double *slopes;       // each face's
	uint8_t *fronts;      // it looks at the camera
} Shapes;

// What each two faces ask: before[a * count + b], the dots that want a after b.
typedef struct {
	const int *index;     // each face's row, -1 none
	uint32_t *after;
	int count;
} Wants;

typedef struct {
	Picture *picture;
	const Shapes *shapes;
	Wants *wants;
} Walk;

static void
out_of_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

static void *
take(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		out_of_memory();
	}
	return p;
}

static int
view_fail(const char *path, int line, const char *why)
{
	fprintf(stderr, "satasset: %s:%d: %s\n", path, line, why);
	return 1;
}

static const char *
light_set(MeshView *view, const double *n)
{
	if (view->light_count == MESH_VIEW_LIGHTS) {
		return "more than three lights: libmic3d has three";
	}
	MeshViewLight *light = &view->lights[view->light_count++];
	double length = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (!(length > 0.0)) {
		return "a light that goes nowhere";
	}
	for (int k = 0; k < 3; k++) {
		light->dir[k] = (int32_t)floor(n[k] / length * FIX16_ONE + 0.5);
		if (n[3 + k] < 0.0 || n[3 + k] > CHANNEL_MAX || floor(n[3 + k]) != n[3 + k]) {
			return "a light's colour is three whole numbers of 0 to 31";
		}
		light->color[k] = (int)n[3 + k];
	}
	return NULL;
}

// A line's numbers into the view; given has a bit a name already met.
static const char *
view_line(MeshView *view, const char *name, const double *n, int count, unsigned *given)
{
	static const struct {
		const char *name;
		int least, most;
	} lines[] = {
		{ "distance", 1, 2 }, { "height", 1, 2 }, { "turn", 1, 2 }, { "steps", 1, 1 }, { "target", 3, 3 }, { "fov", 2, 2 },
		{ "light", 6, 6 }
	};
	enum { DISTANCE, HEIGHT, TURN, STEPS, TARGET, FOV, LIGHT, LINES };
	int at = 0;
	while (at < LINES && strcmp(lines[at].name, name) != 0) {
		at++;
	}
	if (at == LINES) {
		return "a line is distance, height, turn, steps, target, fov or light and its numbers";
	}
	if (count < lines[at].least || count > lines[at].most) {
		return "not as many numbers as the line takes";
	}
	if (at != LIGHT && (*given & (1u << at)) != 0) {
		return "given twice";
	}
	*given |= 1u << at;
	double *range = at == DISTANCE ? view->distance : at == HEIGHT ? view->height : view->turn;
	switch (at) {
	case DISTANCE:
	case HEIGHT:
	case TURN:
		range[0] = n[0];
		range[1] = n[count - 1];
		if (range[1] < range[0]) {
			return "the second is less than the first";
		}
		if (at == DISTANCE && !(range[0] > 0.0)) {
			return "a distance is more than 0";
		}
		if (at == TURN && range[1] - range[0] > 360.0) {
			return "more than a whole turn";
		}
		return NULL;
	case STEPS:
		if (floor(n[0]) != n[0] || n[0] < 2.0 || n[0] > VIEW_STEPS_MAX) {
			return "steps are 2 to 64";
		}
		view->steps = (int)n[0];
		return NULL;
	case TARGET:
		memcpy(view->target, n, sizeof(view->target));
		view->targeted = 1;
		return NULL;
	case FOV:
		if (!(n[0] > 0.0 && n[0] < 180.0) || !(n[1] > 0.0)) {
			return "an angle of 0 to 180 degrees and a width in dots";
		}
		view->screen = n[1] / 2.0 / tan(n[0] / 360.0 * PI);
		return NULL;
	default:
		return light_set(view, n);
	}
}

static int
range_places(const MeshView *view, const double *range)
{
	return range[1] > range[0] ? view->steps : 1;
}

static int
places_count(const MeshView *view)
{
	return range_places(view, view->distance) * range_places(view, view->height) * range_places(view, view->turn);
}

int
mesh_view_read(const char *path, MeshView *view)
{
	memset(view, 0, sizeof(*view));
	view->steps = VIEW_STEPS;
	view->screen = VIEW_WIDTH / 2.0 / tan(VIEW_FOV / 360.0 * PI);
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "satasset: %s: %s\n", path, strerror(errno));
		return 1;
	}
	char text[VIEW_LINE_MAX];
	unsigned given = 0;
	int failed = 0;
	for (int line = 1; !failed && fgets(text, sizeof(text), f); line++) {
		if (strlen(text) == sizeof(text) - 1 && text[sizeof(text) - 2] != '\n') {
			failed = view_fail(path, line, "a line too long");
			break;
		}
		text[strcspn(text, "#")] = '\0';
		char *name = strtok(text, " \t\r\n");
		if (!name) {
			continue;
		}
		double numbers[VIEW_NUMBERS_MAX];
		int count = 0;
		const char *why = NULL;
		for (char *word = strtok(NULL, " \t\r\n"); word && !why; word = strtok(NULL, " \t\r\n")) {
			char *end;
			double value = strtod(word, &end);
			if (*end != '\0' || !isfinite(value) || fabs(value) > 32767.0) {
				why = "not a number, or one out of libmic3d's";
			} else if (count == VIEW_NUMBERS_MAX) {
				why = "not as many numbers as the line takes";
			} else {
				numbers[count++] = value;
			}
		}
		why = why ? why : view_line(view, name, numbers, count, &given);
		failed = why ? view_fail(path, line, why) : 0;
	}
	fclose(f);
	if (!failed && (given & 7u) != 7u) {
		fprintf(stderr, "satasset: %s: it lacks the camera's %s\n", path,
			(given & 1u) == 0 ? "distance" : (given & 2u) == 0 ? "height" : "turn");
		failed = 1;
	}
	if (!failed && places_count(view) > VIEW_PLACES_MAX) {
		fprintf(stderr, "satasset: %s: %d places to look at the model from, more than %d: fewer steps\n", path, places_count(view),
			VIEW_PLACES_MAX);
		failed = 1;
	}
	return failed;
}

static double
range_at(const double *range, int i, int count)
{
	return count > 1 ? range[0] + (range[1] - range[0]) * i / (count - 1) : range[0];
}

static double
dot3(const double *a, const double *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// The eye's axes from the point it looks at.
static void
axes_make(Place *place, const double *target)
{
	double turn = place->turn / 180.0 * PI;
	double *right = place->axes[0], *up = place->axes[1], *ahead = place->axes[2];
	for (int k = 0; k < 3; k++) {
		ahead[k] = target[k] - place->eye[k];
	}
	double length = sqrt(dot3(ahead, ahead));
	for (int k = 0; k < 3; k++) {
		ahead[k] /= length > 0.0 ? length : 1.0;
	}
	double flat = hypot(ahead[0], ahead[2]);
	// Straight up or down there is no right: the turn's says it.
	right[0] = flat > 1e-9 ? -ahead[2] / flat : cos(turn);
	right[1] = 0.0;
	right[2] = flat > 1e-9 ? ahead[0] / flat : -sin(turn);
	up[0] = right[1] * ahead[2] - right[2] * ahead[1];
	up[1] = right[2] * ahead[0] - right[0] * ahead[2];
	up[2] = right[0] * ahead[1] - right[1] * ahead[0];
}

// The camera at a place of the range, looking at the target.
static void
place_make(const MeshView *view, const double *target, int i, Place *place)
{
	int distances = range_places(view, view->distance), heights = range_places(view, view->height);
	int turns = range_places(view, view->turn);
	place->distance = range_at(view->distance, i % distances, distances);
	place->height = range_at(view->height, i / distances % heights, heights);
	place->turn = range_at(view->turn, i / distances / heights, turns);
	double turn = place->turn / 180.0 * PI;
	place->eye[0] = sin(turn) * place->distance;
	place->eye[1] = place->height;
	place->eye[2] = cos(turn) * place->distance;
	axes_make(place, target);
}

void
mesh_view_project(const MeshView *view, const MeshViewCost *from, const double *point, double *seen)
{
	Place place;
	place.turn = from->turn;
	memcpy(place.eye, from->eye, sizeof(place.eye));
	axes_make(&place, from->target);
	double ahead[3];
	for (int k = 0; k < 3; k++) {
		ahead[k] = point[k] - place.eye[k];
	}
	seen[2] = dot3(ahead, place.axes[2]);
	seen[0] = dot3(ahead, place.axes[0]) * view->screen / seen[2];
	seen[1] = -dot3(ahead, place.axes[1]) * view->screen / seen[2];
}

static void
target_of(const MeshView *view, const MeshViewFrame *frame, double *target)
{
	memcpy(target, view->target, sizeof(view->target));
	for (int k = 0; !view->targeted && k < 3; k++) {
		int32_t least = INT32_MAX, most = INT32_MIN;
		for (int i = 0; i < frame->point_count; i++) {
			int32_t value = frame->points[i * 3 + k];
			least = value < least ? value : least;
			most = value > most ? value : most;
		}
		target[k] = ((double)least + most) / 2.0 / FIX16_ONE;
	}
}

static void
shapes_new(Shapes *shapes, const MeshViewFrame *frame)
{
	shapes->dots = (int (*)[2])take((size_t)frame->point_count, sizeof(*shapes->dots));
	shapes->depths = (double *)take((size_t)frame->point_count, sizeof(double));
	shapes->slopes = (double *)take((size_t)frame->face_count, sizeof(double));
	shapes->fronts = (uint8_t *)take((size_t)frame->face_count, 1);
}

static void
shapes_free(Shapes *shapes)
{
	free(shapes->dots);
	free(shapes->depths);
	free(shapes->slopes);
	free(shapes->fronts);
}

static void
face_corners(const MeshViewFrame *frame, const Shapes *shapes, int f, int (*corners)[2], double *depths)
{
	for (int k = 0; k < MESH_VIEW_CORNERS; k++) {
		int p = frame->corners[f][k];
		corners[k][0] = shapes->dots[p][0];
		corners[k][1] = shapes->dots[p][1];
		depths[k] = shapes->depths[p];
	}
}

// One over the distance goes as a plane does on the screen: how much it changes in a dot across and a dot down.
static double
face_slope(const int (*c)[2], const double *depths)
{
	double most = 0.0;
	for (int k = 0; k < 2; k++) {
		// Corners A, B and C, and then A, C and D
		const int *a = c[0], *b = c[1 + k], *d = c[2 + k];
		double ux = b[0] - a[0], uy = b[1] - a[1], vx = d[0] - a[0], vy = d[1] - a[1];
		double du = depths[1 + k] - depths[0], dv = depths[2 + k] - depths[0];
		double area = ux * vy - uy * vx;
		if (area == 0.0) {
			continue;
		}
		double slope = fabs((du * vy - dv * uy) / area) + fabs((dv * ux - du * vx) / area);
		most = slope > most ? slope : most;
	}
	return most;
}

// The frame from a place. 1 with the reason on stderr when a point is at the camera or behind it, or too far to a side.
static int
shapes_make(const MeshView *view, const char *path, const MeshViewFrame *frame, const Place *place, Shapes *shapes, Picture *picture)
{
	int least[2] = { INT32_MAX, INT32_MAX }, most[2] = { INT32_MIN, INT32_MIN };
	for (int i = 0; i < frame->point_count; i++) {
		double from[3];
		for (int k = 0; k < 3; k++) {
			from[k] = (double)frame->points[i * 3 + k] / FIX16_ONE - place->eye[k];
		}
		double far = dot3(from, place->axes[2]);
		double x = floor(dot3(from, place->axes[0]) * view->screen / far);
		double y = floor(-dot3(from, place->axes[1]) * view->screen / far);
		if (!(far > 0.0) || fabs(x) >= 1023.0 || fabs(y) >= 1023.0) {
			fprintf(stderr, "satasset: %s: from distance %g, height %g and turn %g a point of the model, %g %g %g, is %s\n", path,
				place->distance, place->height, place->turn, from[0] + place->eye[0], from[1] + place->eye[1],
				from[2] + place->eye[2], far > 0.0 ? "out of the coordinates the VDP1 draws" : "behind the camera");
			return 1;
		}
		shapes->dots[i][0] = (int)x;
		shapes->dots[i][1] = (int)y;
		shapes->depths[i] = 1.0 / far;
		for (int k = 0; k < 2; k++) {
			least[k] = shapes->dots[i][k] < least[k] ? shapes->dots[i][k] : least[k];
			most[k] = shapes->dots[i][k] > most[k] ? shapes->dots[i][k] : most[k];
		}
	}
	for (int f = 0; f < frame->face_count; f++) {
		int c[MESH_VIEW_CORNERS][2];
		double depths[MESH_VIEW_CORNERS];
		face_corners(frame, shapes, f, c, depths);
		shapes->slopes[f] = face_slope((const int (*)[2])c, depths);
		// libmic3d's own test of the way a face looks, on the same whole dots (render.c, _face_backface_cull_test)
		shapes->fronts[f] = (c[2][0] - c[0][0]) * (c[3][1] - c[1][1]) < (c[2][1] - c[0][1]) * (c[3][0] - c[1][0]);
	}
	picture->x = least[0];
	picture->y = least[1];
	picture->w = most[0] - least[0] + 1;
	picture->h = most[1] - least[1] + 1;
	size_t size = (size_t)picture->w * (size_t)picture->h;
	if (size > picture->cap) {
		free(picture->nearest);
		free(picture->depth);
		free(picture->slope);
		free(picture->drawn);
		picture->nearest = (int *)take(size, sizeof(int));
		picture->depth = (double *)take(size, sizeof(double));
		picture->slope = (double *)take(size, sizeof(double));
		picture->drawn = (int *)take(size, sizeof(int));
		picture->cap = size;
	}
	for (size_t i = 0; i < size; i++) {
		picture->nearest[i] = -1;
		picture->drawn[i] = -1;
		picture->depth[i] = 0.0;
		picture->slope[i] = 0.0;
	}
	return 0;
}

static void
picture_free(Picture *picture)
{
	free(picture->nearest);
	free(picture->depth);
	free(picture->slope);
	free(picture->drawn);
}

// The dot a walk is at. A quad that isn't flat, or folded over itself, can step a dot out of its corners' box.
static size_t
picture_dot(const Picture *p, int x, int y)
{
	if (x < p->x || y < p->y || x >= p->x + p->w || y >= p->y + p->h) {
		return SIZE_MAX;
	}
	return (size_t)(y - p->y) * (size_t)p->w + (size_t)(x - p->x);
}

static void
dot_nearest(void *context, int x, int y, double depth)
{
	Picture *p = ((Walk *)context)->picture;
	size_t at = picture_dot(p, x, y);
	if (at != SIZE_MAX && depth > p->depth[at]) {
		p->depth[at] = depth;
		p->slope[at] = p->face_slope;
		p->nearest[at] = p->face;
	}
}

// Whether the face being walked may be the one the picture has here: it is, or it looks at the camera and is as near.
static int
dot_right(const Walk *walk, size_t at, double depth)
{
	const Picture *p = walk->picture;
	return p->nearest[at] == p->face
		|| (walk->shapes->fronts[p->face] && p->depth[at] - depth <= p->slope[at] + p->face_slope);
}

static void
dot_wants(void *context, int x, int y, double depth)
{
	Walk *walk = (Walk *)context;
	Picture *p = walk->picture;
	size_t at = picture_dot(p, x, y);
	// drawn is the last face that came by here: a face counts once a dot.
	if (at == SIZE_MAX || p->nearest[at] < 0 || p->drawn[at] == p->face || dot_right(walk, at, depth)) {
		return;
	}
	p->drawn[at] = p->face;
	Wants *wants = walk->wants;
	int over = wants->index[p->nearest[at]], under = wants->index[p->face];
	wants->after[(size_t)over * (size_t)wants->count + (size_t)under]++;
}

// The list's own picture, over the exact one: marks is how many dots are wrong as it is.
static void
dot_draw(void *context, int x, int y, double depth)
{
	Walk *walk = (Walk *)context;
	Picture *p = walk->picture;
	size_t at = picture_dot(p, x, y);
	if (at == SIZE_MAX) {
		return;
	}
	// 1 a dot that is right, 2 one that isn't
	int right = p->nearest[at] >= 0 && dot_right(walk, at, depth);
	p->drawn[at] = right ? 1 : 2;
}

static void
face_walk(const MeshViewFrame *frame, Walk *walk, int f, Vdp1QuadDot dot, Vdp1QuadWalk *cost)
{
	int corners[MESH_VIEW_CORNERS][2];
	double depths[MESH_VIEW_CORNERS];
	face_corners(frame, walk->shapes, f, corners, depths);
	walk->picture->face = f;
	walk->picture->face_slope = walk->shapes->slopes[f];
	vdp1_quad_walk((const int (*)[2])corners, depths, frame->widths[f], frame->lookups[f], frame->gourauds[f], dot, walk, cost);
}

static void
picture_exact(const MeshViewFrame *frame, Walk *walk)
{
	Vdp1QuadWalk cost = { 0, 0, 0 };
	for (int f = 0; f < frame->face_count; f++) {
		if (walk->shapes->fronts[f]) {
			face_walk(frame, walk, f, dot_nearest, &cost);
		}
	}
}

static MeshViewCost
cost_new(const Place *place, const double *target, int faces, const Vdp1QuadWalk *walk)
{
	MeshViewCost cost = { faces, faces, 0, walk->dots, walk->time, 0, place->distance, place->height, place->turn,
		{ place->eye[0], place->eye[1], place->eye[2] }, { target[0], target[1], target[2] } };
	return cost;
}

// A list's picture over the exact one's, which walk's picture already holds.
static void
faces_draw(const MeshViewFrame *frame, Walk *walk, const int *faces, int count, Vdp1QuadWalk *cost)
{
	Picture *p = walk->picture;
	memset(p->drawn, 0, (size_t)p->w * (size_t)p->h * sizeof(int));
	for (int i = 0; i < count; i++) {
		face_walk(frame, walk, faces[i], dot_draw, cost);
	}
}

// The dots faces_draw left that aren't the exact picture's. Adds the exact one's dots to all, when it isn't NULL.
static long
dots_wrong(const Picture *p, long *all)
{
	long wrong = 0;
	for (size_t i = 0; i < (size_t)p->w * (size_t)p->h; i++) {
		// A dot no face of the list draws is the background's
		wrong += p->drawn[i] == 2 || (p->nearest[i] >= 0 && p->drawn[i] == 0);
		if (all) {
			*all += p->nearest[i] >= 0;
		}
	}
	return wrong;
}

int
mesh_view_cost(const MeshView *view, const char *path, const MeshViewFrame *frame, MeshViewCost *most,
	const MeshViewList *list, MeshViewCost *listed)
{
	double target[3];
	target_of(view, frame, target);
	Shapes shapes;
	Picture picture;
	memset(&picture, 0, sizeof(picture));
	shapes_new(&shapes, frame);
	memset(most, 0, sizeof(*most));
	most->time = -1;
	int faces_most = 0;
	int failed = 0;
	Place best;
	memset(&best, 0, sizeof(best));
	for (int i = 0; !failed && i < places_count(view); i++) {
		Place place;
		place_make(view, target, i, &place);
		failed = shapes_make(view, path, frame, &place, &shapes, &picture);
		Vdp1QuadWalk cost = { 0, 0, 0 };
		int faces = 0, polygons = 0;
		for (int f = 0; !failed && f < frame->face_count; f++) {
			if (shapes.fronts[f]) {
				int corners[MESH_VIEW_CORNERS][2];
				double depths[MESH_VIEW_CORNERS];
				face_corners(frame, &shapes, f, corners, depths);
				vdp1_quad_walk((const int (*)[2])corners, NULL, frame->widths[f], frame->lookups[f], frame->gourauds[f], NULL, NULL, &cost);
				faces++;
				polygons += frame->widths[f] == 0;
			}
		}
		faces_most = faces > faces_most ? faces : faces_most;
		if (!failed && cost.time > most->time) {
			*most = cost_new(&place, target, faces, &cost);
			most->polygons = polygons;
			best = place;
		}
	}
	most->faces_most = faces_most;
	if (!failed && list) {
		Walk walk = { &picture, &shapes, NULL };
		Vdp1QuadWalk cost = { 0, 0, 0 };
		failed = shapes_make(view, path, frame, &best, &shapes, &picture);
		if (!failed) {
			picture_exact(frame, &walk);
			faces_draw(frame, &walk, list->faces, list->count, &cost);
			*listed = cost_new(&best, target, list->count, &cost);
			listed->wrong = dots_wrong(&picture, NULL);
			for (int i = 0; i < list->count; i++) {
				listed->polygons += frame->widths[list->faces[i]] == 0;
			}
		}
	}
	shapes_free(&shapes);
	picture_free(&picture);
	return failed;
}

// The dots that are wrong with face a drawn before b: the ones that ask for a after b.
static uint32_t
wants_after(const Wants *wants, int a, int b)
{
	return wants->after[(size_t)a * (size_t)wants->count + (size_t)b];
}

// Puts the faces in order, as rows of wants. Returns how many went while one they must follow was still to come.
static int
order_make(const Wants *wants, int *order)
{
	int count = wants->count, rings = 0;
	// What drawing each now would leave wrong: the dots that want it after a face not drawn yet.
	uint64_t *cost = (uint64_t *)take((size_t)count, sizeof(uint64_t));
	uint8_t *done = (uint8_t *)take((size_t)count, 1);
	for (int a = 0; a < count; a++) {
		for (int b = 0; b < count; b++) {
			cost[a] += wants_after(wants, a, b);
		}
	}
	for (int n = 0; n < count; n++) {
		int next = -1;
		for (int a = 0; a < count; a++) {
			if (!done[a] && (next < 0 || cost[a] < cost[next])) {
				next = a;
			}
		}
		rings += cost[next] > 0;
		done[next] = 1;
		order[n] = next;
		for (int a = 0; a < count; a++) {
			cost[a] -= wants_after(wants, a, next);
		}
	}
	free(cost);
	free(done);
	// Each face at the best of the other places: moved over the ones between, it changes sides with each of them.
	for (int pass = 0, moved = 1; moved && pass < ORDER_PASSES; pass++) {
		moved = 0;
		for (int from = 0; from < count; from++) {
			int a = order[from], best = from;
			int64_t least = 0;
			for (int way = -1; way <= 1; way += 2) {
				int64_t change = 0;
				for (int to = from + way; to >= 0 && to < count; to += way) {
					int b = order[to];
					// Later, a goes after b, which asked for it or for the other way round.
					int64_t gain = (int64_t)wants_after(wants, b, a) - (int64_t)wants_after(wants, a, b);
					change += way > 0 ? gain : -gain;
					if (change < least) {
						least = change;
						best = to;
					}
				}
			}
			if (best != from) {
				int step = best > from ? 1 : -1;
				for (int k = from; k != best; k += step) {
					order[k] = order[k + step];
				}
				order[best] = a;
				moved = 1;
			}
		}
	}
	return rings;
}

// What the list draws from a place against the exact picture, which walk's picture already holds.
static void
list_check(const MeshViewFrame *frame, Walk *walk, const Place *place, const double *target, MeshViewList *list)
{
	Vdp1QuadWalk cost = { 0, 0, 0 };
	faces_draw(frame, walk, list->faces, list->count, &cost);
	MeshViewCost here = cost_new(place, target, list->count, &cost);
	here.wrong = dots_wrong(walk->picture, &list->picture);
	list->wrong += here.wrong;
	if (list->places == 0 || here.wrong > list->worst.wrong) {
		list->worst = here;
	}
	if (list->places == 0 || here.time > list->most.time) {
		list->most = here;
	}
	list->places++;
}

int
mesh_view_list(const MeshView *view, const char *path, const MeshViewFrame *frame, MeshViewList *list)
{
	memset(list, 0, sizeof(*list));
	int places = places_count(view);
	double target[3];
	target_of(view, frame, target);
	Shapes shapes;
	Picture picture;
	memset(&picture, 0, sizeof(picture));
	shapes_new(&shapes, frame);
	Walk walk = { &picture, &shapes, NULL };
	int *index = (int *)take((size_t)frame->face_count, sizeof(int));
	int failed = 0;
	// The faces that are seen
	for (int i = 0; !failed && i < places; i++) {
		Place place;
		place_make(view, target, i, &place);
		failed = shapes_make(view, path, frame, &place, &shapes, &picture);
		if (!failed) {
			picture_exact(frame, &walk);
			for (size_t d = 0; d < (size_t)picture.w * (size_t)picture.h; d++) {
				if (picture.nearest[d] >= 0) {
					index[picture.nearest[d]] = 1;
				}
			}
		}
	}
	int count = 0;
	int *faces = (int *)take((size_t)frame->face_count, sizeof(int));
	for (int f = 0; f < frame->face_count; f++) {
		if (index[f]) {
			faces[count] = f;
			index[f] = count++;
		} else {
			index[f] = -1;
		}
	}
	// What they ask of each other
	Wants wants = { index, (uint32_t *)take((size_t)count * (size_t)count, sizeof(uint32_t)), count };
	walk.wants = &wants;
	for (int i = 0; !failed && i < places; i++) {
		Place place;
		place_make(view, target, i, &place);
		failed = shapes_make(view, path, frame, &place, &shapes, &picture);
		if (!failed) {
			Vdp1QuadWalk cost = { 0, 0, 0 };
			picture_exact(frame, &walk);
			for (int n = 0; n < count; n++) {
				face_walk(frame, &walk, faces[n], dot_wants, &cost);
			}
		}
	}
	if (!failed) {
		int *order = (int *)take((size_t)count, sizeof(int));
		list->rings = order_make(&wants, order);
		list->faces = (int *)take((size_t)count, sizeof(int));
		list->count = count;
		for (int n = 0; n < count; n++) {
			list->faces[n] = faces[order[n]];
		}
		free(order);
	}
	for (int i = 0; !failed && i < places; i++) {
		Place place;
		place_make(view, target, i, &place);
		failed = shapes_make(view, path, frame, &place, &shapes, &picture);
		if (!failed) {
			picture_exact(frame, &walk);
			list_check(frame, &walk, &place, target, list);
		}
	}
	free(wants.after);
	free(faces);
	free(index);
	shapes_free(&shapes);
	picture_free(&picture);
	return failed;
}

// fix16's product, floored.
static int32_t
fix16_product(int64_t a, int64_t b)
{
	int64_t product = a * b;
	return (int32_t)(product >= 0 ? product / FIX16_ONE : -((-product + FIX16_ONE - 1) / FIX16_ONE));
}

uint16_t
mesh_view_shade(const MeshView *view, const int32_t *normal, uint16_t color)
{
	if ((color & COLOR_RGB) == 0 || view->light_count == 0) {
		return color;
	}
	int64_t reach[MESH_VIEW_LIGHTS] = { 0, 0, 0 };
	for (int l = 0; l < view->light_count; l++) {
		int64_t sum = 0;
		for (int k = 0; k < 3; k++) {
			sum += (int64_t)view->lights[l].dir[k] * normal[k];
		}
		int32_t against = -fix16_product(sum, 1);
		reach[l] = against > 0 ? against : 0;
	}
	unsigned out = COLOR_RGB;
	for (int k = 0; k < 3; k++) {
		int64_t sum = 0;
		for (int l = 0; l < view->light_count; l++) {
			sum += view->lights[l].color[k] * reach[l];
		}
		// Whole levels: a light's colours are whole numbers, so the sum in fix16 is the entry and its fraction
		int entry = sum >= (int64_t)CHANNEL_MAX * FIX16_ONE ? CHANNEL_MAX : (int)(sum / FIX16_ONE);
		int channel = ((color >> (k * CHANNEL_BITS)) & CHANNEL_MAX) + entry - ENTRY_NEUTRAL;
		channel = channel < 0 ? 0 : channel > CHANNEL_MAX ? CHANNEL_MAX : channel;
		out |= (unsigned)channel << (k * CHANNEL_BITS);
	}
	return (uint16_t)out;
}
