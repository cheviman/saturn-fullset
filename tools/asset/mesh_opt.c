/**
 *    Name:         mesh_opt.c
 *    Description:  A model in fewer VDP1 commands (#699): pairs of triangles into quads, adjacent flat quads of one plane
 *                  into larger ones, and the faces in an order whose neighbours share points and characters.
 *    Version:      0.5.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.5.0: pairs whose character is drawn for them, --bake, #699)
 *                  27-12-2026 (0.4.0: which faces a face was made of, #1049)
 *                  26-12-2026 (0.3.0: a pair in every frame of an animated model, #1047)
 *                  24-12-2026 (0.2.0: the corners' colours, #957)
 *    Author:       Sebastian Toyos
 *
 *    The VDP1 draws a quad per command, and a triangle as a quad with two corners at one point (ST-013-R3 p. 127): two
 *    triangles in one quad cost half the commands.
 *
 *    Pairs. Two triangles go together when
 *      - they are of one material and share an edge, by the same two points, so with normals in the model they have the
 *        same ones on it, and go round it in opposite directions, so their fronts are on the same side;
 *      - their planes are within MESH_OPT_BEND, the sine of the angle between them. 1/64 is 0.9 degrees, half a step of a
 *        5-bit channel in the light a face turned that much more takes. The outline is the triangles' whatever the bend;
 *      - the quad's four corners turn the same way, each by a sine of MESH_OPT_TURN at least: the VDP1 fills from edge AD
 *        to edge BC, which on a concave quad goes outside it;
 *      - they have the same colour on each end of the shared edge, when the model carries light (#957). Between the
 *        corners the VDP1 puts the four colours as it puts the character, so inside the quad they are apart from the two
 *        triangles' by a quarter of the colours' B + D - A - C at most. No limit is set to that: the model says its
 *        light at the corners alone, and which diagonal cuts the quad was the exporter's choice, not the light's;
 *      - textured, the four texture coordinates are a rectangle's corners, the two triangles having the same ones on
 *        their shared edge, and the picture stays where the triangles put it, within a limit.
 *    That limit. The VDP1 draws the dot at (s, t) of the character, each 0 to 1, at the bilinear point of its corners:
 *    A + s (B - A) + t (D - A) + s t (A - B + C - D). The triangles A B C and A C D map it linearly, A + s (B - A) +
 *    t (C - B) in the first, where t <= s. The difference is t (1 - s) (B + D - A - C), and s (1 - t) times it in the
 *    second: longest where s = t = 1/2, on the middle of the diagonal, and a quarter of B + D - A - C there. A
 *    parallelogram has none. That displacement, through each triangle's own mapping, is so many dots of the picture, and
 *    more than the limit along the picture's width or height refuses the pair. MESH_OPT_WARP is half a dot: less than
 *    what choosing the nearest dot already moves it.
 *    Of the pairs that may be, the ones whose quad is nearest a rectangle go first, then the ones whose triangles have the
 *    fewest others, then the ones nearest in the file. A textured triangle has one candidate at most, the one across the
 *    diagonal of its rectangle, so if a model's can all pair, they do.
 *
 *    Pairs that are baked (--bake). When a quad has a character of its own, drawn from the picture for it (mesh_bake.c), its
 *    texture coordinates may be anything, and so may each triangle's on the edge they share. Two textured triangles that make
 *    no pair by the rules above then make one when their planes are within the limit given, MESH_OPT_BAKE_BEND degrees by default,
 *    and the rules of the corners' turns and colours hold. The model's shape is what is given up: the VDP1 draws one flat quad
 *    where there was a fold. The pairs of the rules above are made first, so what was cut from the picture still is. Then
 *    the least bent go first, in MESH_OPT_BEND_STEPS steps of the limit, and in a step the nearest to a rectangle.
 *
 *    Merges. Two flat faces, of one colour, the same on every corner of both, and not textured, go together when they are of one material, share an
 *    edge as above, their outline without the corners that lie on a straight line (within MESH_OPT_STRAIGHT of its
 *    length) has four at most and is convex by MESH_OPT_TURN, every plane of the faces in it is within MESH_OPT_BEND of
 *    one direction, and so is every normal of their corners, so no light is lost with the points that go. The most
 *    compact goes first. A merge is of MESH_OPT_MERGED faces at most: libmic3d sorts a face by one depth, its centre's
 *    by default, and the larger a face the more of the others it can be sorted wrong against.
 *    A corner taken off a straight line may still be a corner of a face beside it, in another plane or material. The two
 *    edges are then the same line with other end points, and drawn on whole dots may be one dot apart; the VDP1 draws
 *    both ends of every line it fills with, so faces that share an edge overlap on it.
 *
 *    The order. In each run of consecutive faces of one material, after a face goes the one that shares most with it, its
 *    character first and then its points, so the points a face needs are the ones just read. A run is never broken and a
 *    face never goes before an earlier one centred on the same point, so what a model draws over something else, which
 *    libmic3d's sort leaves in the file's order at one depth, stays over it. A quad made of two faces is where the first
 *    of them was.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "mesh_opt.h"

// The same doubles on every platform, as model.c.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

#define MESH_OPT_BEND (1.0 / 64.0)
#define MESH_OPT_TURN (1.0 / 64.0)
#define MESH_OPT_STRAIGHT (1.0 / 4096.0)
#define MESH_OPT_MERGED 16
// The steps a quad's shape is compared in: under them two shapes are as good.
#define MESH_OPT_SHAPE_STEPS 256.0
// The steps the bend of a baked pair is compared in, and where their shapes start: after every other pair's.
#define MESH_OPT_BEND_STEPS 5
#define MESH_OPT_BAKED_SHAPE 65536
// The corners of two quads less the shared edge's.
#define MESH_OPT_UNION (2 * MESH_OPT_CORNERS - 2)

typedef struct {
	double x, y, z;
} Vector;

static Vector
subtract(Vector a, Vector b)
{
	Vector r = { a.x - b.x, a.y - b.y, a.z - b.z };
	return r;
}

static Vector
cross(Vector a, Vector b)
{
	Vector r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	return r;
}

static double
dot(Vector a, Vector b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

static double
length(Vector a)
{
	return sqrt(dot(a, a));
}

static Vector
point_at(const double *vectors, int i)
{
	Vector r = { vectors[i * 3], vectors[i * 3 + 1], vectors[i * 3 + 2] };
	return r;
}

// A direction one long; no direction is the zero vector.
static Vector
direction(Vector a)
{
	double n = length(a);
	if (n > 0.0) {
		a.x /= n;
		a.y /= n;
		a.z /= n;
	}
	return a;
}

// Twice the area the corners enclose, along its normal (Newell's sum from the first corner).
static Vector
area_of(const MeshOptPoints *points, const int *corners, int count)
{
	Vector sum = { 0.0, 0.0, 0.0 };
	Vector first = point_at(points->positions, corners[0]);
	for (int i = 1; i + 1 < count; i++) {
		Vector n = cross(subtract(point_at(points->positions, corners[i]), first),
			subtract(point_at(points->positions, corners[i + 1]), first));
		sum.x += n.x;
		sum.y += n.y;
		sum.z += n.z;
	}
	return sum;
}

// The sine of the turn at b, from a b to b c, seen from the side normal, one long, points to.
static double
turn_at(Vector a, Vector b, Vector c, Vector normal)
{
	Vector in = direction(subtract(b, a));
	Vector out = direction(subtract(c, b));
	return dot(cross(in, out), normal);
}

static int
convex(const MeshOptPoints *points, const int *corners, int count)
{
	Vector normal = direction(area_of(points, corners, count));
	for (int i = 0; i < count; i++) {
		Vector a = point_at(points->positions, corners[(i + count - 1) % count]);
		Vector b = point_at(points->positions, corners[i]);
		Vector c = point_at(points->positions, corners[(i + 1) % count]);
		if (!(turn_at(a, b, c, normal) >= MESH_OPT_TURN)) {
			return 0;
		}
	}
	return 1;
}

// A direction and the sine every member is within of it. Joins b to a: 0 when the result would pass MESH_OPT_BEND. The
// sine of a sum is at most the sines' sum, so it never says less than what is there.
static int
cone_join(double *a, const double *b)
{
	Vector u = { a[0], a[1], a[2] };
	Vector v = { b[0], b[1], b[2] };
	double off = length(cross(u, v)) + b[3];
	if (!(dot(u, v) > 0.0) || off > MESH_OPT_BEND) {
		return 0;
	}
	a[3] = off > a[3] ? off : a[3];
	return 1;
}

static void
cone_start(double *cone, Vector v)
{
	v = direction(v);
	cone[0] = v.x;
	cone[1] = v.y;
	cone[2] = v.z;
	cone[3] = 0.0;
}

// A face's place among a point's faces: every face by the points it has. starts has count + 1 entries.
typedef struct {
	int *starts;
	int *faces;
} Around;

static void
around_free(Around *around)
{
	free(around->starts);
	free(around->faces);
}

static int
around_make(Around *around, const MeshOptPoints *points, const MeshOptFace *faces, int count)
{
	around->starts = (int *)calloc((size_t)points->count + 2, sizeof(int));
	around->faces = (int *)malloc(((size_t)count * MESH_OPT_CORNERS + 1) * sizeof(int));
	if (!around->starts || !around->faces) {
		around_free(around);
		return -1;
	}
	// Counted two places on, so filling leaves each start where it goes.
	int *starts = around->starts;
	for (int f = 0; f < count; f++) {
		for (int k = 0; !faces[f].removed && k < faces[f].count; k++) {
			starts[faces[f].corners[k] + 2]++;
		}
	}
	for (int p = 0; p < points->count; p++) {
		starts[p + 2] += starts[p + 1];
	}
	for (int f = 0; f < count; f++) {
		for (int k = 0; !faces[f].removed && k < faces[f].count; k++) {
			around->faces[starts[faces[f].corners[k] + 1]++] = f;
		}
	}
	return 0;
}

// The corner of face from which its edge goes from point p to point q, -1 none.
static int
edge_of(const MeshOptFace *face, int p, int q)
{
	for (int k = 0; k < face->count; k++) {
		if (face->corners[k] == p && face->corners[(k + 1) % face->count] == q) {
			return k;
		}
	}
	return -1;
}

// A texture coordinate of a face in its picture's dots.
static double
texel_at(const MeshOptPoints *points, const MeshOptFace *face, int corner, int k)
{
	return points->coords[face->coords[corner] * 2 + k] * face->size[k];
}

// The displacement e in the dots of a triangle's picture: the largest of the two directions'.
static double
texels_of(const MeshOptPoints *points, const MeshOptFace *t, Vector e)
{
	Vector origin = point_at(points->positions, t->corners[0]);
	Vector u = subtract(point_at(points->positions, t->corners[1]), origin);
	Vector v = subtract(point_at(points->positions, t->corners[2]), origin);
	double uu = dot(u, u), uv = dot(u, v), vv = dot(v, v);
	double eu = dot(e, u), ev = dot(e, v);
	double det = uu * vv - uv * uv;
	double s = (eu * vv - ev * uv) / det;
	double r = (ev * uu - eu * uv) / det;
	double most = 0.0;
	for (int k = 0; k < 2; k++) {
		double at = texel_at(points, t, 0, k);
		double moved = fabs(s * (texel_at(points, t, 1, k) - at) + r * (texel_at(points, t, 2, k) - at));
		most = moved > most ? moved : most;
	}
	return most;
}

// The pair of triangle a across its edge k with b, whose edge j is the same one: the quad, a's corners from its first with
// b's other corner put in the edge, and its shape, 0 for a rectangle. bake is the sine a pair to be baked may be bent by, less
// than 0 for one that isn't. Returns 0, or why it can't be.
static int
pair_make(const MeshOptPoints *points, const MeshOptFace *a, int k, const MeshOptFace *b, int j, double warp, double bake,
	MeshOptRectangle rectangle, const void *context, MeshOptFace *quad, int *shape, MeshOptReason *why, double *moved)
{
	Vector na = area_of(points, a->corners, 3);
	Vector nb = area_of(points, b->corners, 3);
	double sine = length(cross(direction(na), direction(nb)));
	*why = MESH_OPT_BENT;
	// A limit under the other pairs' would leave out flat ones, whose planes are as far as their coordinates' rounding.
	double bend = bake > MESH_OPT_BEND ? bake : MESH_OPT_BEND;
	if (!(dot(na, nb) > 0.0) || !(sine <= bend)) {
		return 1;
	}
	*quad = *a;
	quad->count = 0;
	// Where each corner of the shared edge is in b, going round the other way: b's edge j starts at a's edge's end.
	int from_b[MESH_OPT_CORNERS];
	for (int i = 0; i < 3; i++) {
		from_b[quad->count] = i == k ? (j + 1) % 3 : i == (k + 1) % 3 ? j : -1;
		quad->coords[quad->count] = a->coords[i];
		quad->colors[quad->count] = a->colors[i];
		quad->corners[quad->count++] = a->corners[i];
		if (i == k) {
			from_b[quad->count] = -1;
			quad->coords[quad->count] = b->coords[(j + 2) % 3];
			quad->colors[quad->count] = b->colors[(j + 2) % 3];
			quad->corners[quad->count++] = b->corners[(j + 2) % 3];
		}
	}
	quad->baked = bake >= 0.0;
	for (int i = 0; quad->baked && i < 3; i++) {
		// In the quad, a's corners after its edge's start are one place on, and b's other corner is in that place.
		quad->halves[0][i] = i + (i > k);
		quad->half_coords[0][i] = a->coords[i];
		quad->halves[1][i] = i == j ? (k + 2) % MESH_OPT_CORNERS : i == (j + 1) % 3 ? k : k + 1;
		quad->half_coords[1][i] = b->coords[i];
	}
	*why = MESH_OPT_CONCAVE;
	if (quad->corners[0] == quad->corners[2] || quad->corners[1] == quad->corners[3] || !convex(points, quad->corners, 4)) {
		return 1;
	}
	Vector p[MESH_OPT_CORNERS];
	for (int i = 0; i < MESH_OPT_CORNERS; i++) {
		p[i] = point_at(points->positions, quad->corners[i]);
	}
	*why = MESH_OPT_LIT;
	for (int i = 0; i < MESH_OPT_CORNERS; i++) {
		if (from_b[i] >= 0 && b->colors[from_b[i]] != quad->colors[i]) {
			return 1;
		}
	}
	if (a->textured && !quad->baked) {
		*why = MESH_OPT_NO_RECTANGLE;
		if (!rectangle(context, quad)) {
			return 1;
		}
		// The same with b's coordinates on the shared edge: both must be the same rectangle's corners.
		MeshOptFace other = *quad;
		for (int i = 0; i < MESH_OPT_CORNERS; i++) {
			if (from_b[i] >= 0) {
				other.coords[i] = b->coords[from_b[i]];
			}
			for (int c = 0; c < 2; c++) {
				if (floor(texel_at(points, &other, i, c) + 0.5) != floor(texel_at(points, quad, i, c) + 0.5)) {
					return 1;
				}
			}
		}
		if (!rectangle(context, &other)) {
			return 1;
		}
		Vector e = { (p[1].x + p[3].x - p[0].x - p[2].x) / 4.0, (p[1].y + p[3].y - p[0].y - p[2].y) / 4.0,
			(p[1].z + p[3].z - p[0].z - p[2].z) / 4.0 };
		double in_a = texels_of(points, a, e);
		double in_b = texels_of(points, b, e);
		*moved = in_a > in_b ? in_a : in_b;
		*why = MESH_OPT_WARPED;
		if (!(*moved <= warp)) {
			return 1;
		}
	}
	double sum = 0.0;
	for (int i = 0; i < MESH_OPT_CORNERS; i++) {
		double cosine = dot(direction(subtract(p[i], p[(i + 3) % 4])), direction(subtract(p[(i + 1) % 4], p[i])));
		sum += cosine * cosine;
	}
	*shape = (int)floor(sum * MESH_OPT_SHAPE_STEPS + 0.5);
	if (quad->baked) {
		int step = (int)floor(sine / bend * MESH_OPT_BEND_STEPS);
		*shape += MESH_OPT_BAKED_SHAPE + step * (int)(MESH_OPT_CORNERS * MESH_OPT_SHAPE_STEPS + 1.0);
	}
	return 0;
}

// The pair in every frame of an animated model: its shape and its picture's move are the worst of them.
static int
pair_frames(const MeshOptPoints *points, const MeshOptFace *a, int k, const MeshOptFace *b, int j, double warp,
	double bake, MeshOptRectangle rectangle, const void *context, MeshOptFace *quad, int *shape, MeshOptReason *why, double *moved)
{
	int failed = pair_make(points, a, k, b, j, warp, bake, rectangle, context, quad, shape, why, moved);
	for (int f = 0; !failed && f < points->frame_count; f++) {
		MeshOptPoints frame = *points;
		frame.positions = points->frames + (size_t)f * (size_t)points->count * 3;
		double frame_moved = 0.0;
		int frame_shape = 0;
		MeshOptFace same;
		failed = pair_make(&frame, a, k, b, j, warp, bake, rectangle, context, &same, &frame_shape, why, &frame_moved);
		*moved = failed || frame_moved > *moved ? frame_moved : *moved;
		*shape = frame_shape > *shape ? frame_shape : *shape;
	}
	return failed;
}

typedef struct {
	int a, b;
	int shape;
	MeshOptFace face;
} Candidate;

typedef struct {
	Candidate *items;
	int count, cap;
} Candidates;

static int
candidate_add(Candidates *list, int a, int b, int shape, const MeshOptFace *face)
{
	if (list->count == list->cap) {
		int cap = list->cap ? list->cap * 2 : 64;
		Candidate *more = (Candidate *)realloc(list->items, (size_t)cap * sizeof(Candidate));
		if (!more) {
			return -1;
		}
		list->items = more;
		list->cap = cap;
	}
	Candidate *c = &list->items[list->count++];
	c->a = a;
	c->b = b;
	c->shape = shape;
	c->face = *face;
	return 0;
}

// The best shape first; then the two nearest in the file, then the first: a whole order, so every qsort gives one.
static int
candidate_compare(const void *x, const void *y)
{
	const Candidate *a = (const Candidate *)x;
	const Candidate *b = (const Candidate *)y;
	if (a->shape != b->shape) {
		return a->shape < b->shape ? -1 : 1;
	}
	int near_a = abs(a->a - a->b), near_b = abs(b->a - b->b);
	if (near_a != near_b) {
		return near_a < near_b ? -1 : 1;
	}
	return a->a != b->a ? (a->a < b->a ? -1 : 1) : (a->b > b->b) - (a->b < b->b);
}

// Takes the removed faces out.
static int
faces_close_up(MeshOptFace *faces, int count)
{
	int kept = 0;
	for (int f = 0; f < count; f++) {
		if (!faces[f].removed) {
			faces[kept++] = faces[f];
		}
	}
	return kept;
}

// The candidates of each triangle: of[starts[f]] to of[starts[f + 1]], and the queue of those whose triangle has no other.
typedef struct {
	int *starts;
	int *of;
	int *queue;
	int queued;
} Choices;

// Face b is part of a from here on: their two rings into one.
static void
parts_join(const MeshOptFace *a, const MeshOptFace *b)
{
	if (a->ring) {
		int next = a->ring[a->part];
		a->ring[a->part] = b->ring[b->part];
		b->ring[b->part] = next;
	}
}

static int
candidate_open(const MeshOptFace *faces, const Candidate *c)
{
	return faces[c->a].count == 3 && faces[c->b].count == 3 && !faces[c->a].removed && !faces[c->b].removed;
}

// Makes the pair of a candidate, if both its triangles are still alone: the ones they could have gone with have one partner
// less, and one left with a single partner queues it.
static int
pair_take(MeshOptFace *faces, Candidates *list, int *partners, Choices *choices, int i)
{
	const Candidate *c = &list->items[i];
	if (!candidate_open(faces, c)) {
		return 0;
	}
	const int both[2] = { c->a, c->b };
	for (int e = 0; e < 2; e++) {
		for (int o = choices->starts[both[e]]; o < choices->starts[both[e] + 1]; o++) {
			const Candidate *lost = &list->items[choices->of[o]];
			int left = lost->a == both[e] ? lost->b : lost->a;
			if (--partners[left] != 1 || left == c->a || left == c->b) {
				continue;
			}
			for (int k = choices->starts[left]; k < choices->starts[left + 1]; k++) {
				const Candidate *last = &list->items[choices->of[k]];
				int with = last->a == left ? last->b : last->a;
				if (with != c->a && with != c->b && candidate_open(faces, last)) {
					choices->queue[choices->queued++] = choices->of[k];
				}
			}
		}
	}
	parts_join(&faces[c->a], &faces[c->b]);
	faces[c->a] = c->face;
	faces[c->b].removed = 1;
	return 1;
}

// Makes the pairs, the candidates in candidate_compare's order but for this: among the ones of one shape, first one whose
// triangle has no other partner, which would be left alone. Returns how many, -1 with no memory.
static int
pairs_take(MeshOptFace *faces, int count, Candidates *list, int *partners)
{
	if (list->count == 0) {
		return 0;
	}
	qsort(list->items, (size_t)list->count, sizeof(Candidate), candidate_compare);
	Choices choices = { NULL, NULL, NULL, 0 };
	choices.starts = (int *)calloc((size_t)count + 2, sizeof(int));
	choices.of = (int *)malloc((size_t)list->count * 2 * sizeof(int));
	// A triangle queues a candidate once, when its partners come down to one, and is one of two.
	choices.queue = (int *)malloc((size_t)list->count * 3 * sizeof(int));
	int pairs = -1;
	if (choices.starts && choices.of && choices.queue) {
		for (int i = 0; i < list->count; i++) {
			choices.starts[list->items[i].a + 2]++;
			choices.starts[list->items[i].b + 2]++;
		}
		for (int f = 0; f < count; f++) {
			choices.starts[f + 2] += choices.starts[f + 1];
		}
		for (int i = 0; i < list->count; i++) {
			choices.of[choices.starts[list->items[i].a + 1]++] = i;
			choices.of[choices.starts[list->items[i].b + 1]++] = i;
		}
		pairs = 0;
		for (int from = 0, to; from < list->count; from = to) {
			choices.queued = 0;
			for (to = from; to < list->count && list->items[to].shape == list->items[from].shape; to++) {
				const Candidate *c = &list->items[to];
				if (candidate_open(faces, c) && (partners[c->a] == 1 || partners[c->b] == 1)) {
					choices.queue[choices.queued++] = to;
				}
			}
			for (int i = from, q = 0; i < to || q < choices.queued;) {
				int next = q < choices.queued ? choices.queue[q++] : i++;
				// One queued of a worse shape waits for its own turn.
				if (next < to) {
					pairs += pair_take(faces, list, partners, &choices, next);
				}
			}
		}
	}
	free(choices.starts);
	free(choices.of);
	free(choices.queue);
	return pairs;
}

int
mesh_opt_pair(const MeshOptPoints *points, MeshOptFace *faces, int *count, double warp, double bake,
	MeshOptRectangle rectangle, const void *context)
{
	Around around;
	if (around_make(&around, points, faces, *count)) {
		return -1;
	}
	Candidates list = { NULL, 0, 0 };
	int *partners = (int *)calloc((size_t)*count + 1, sizeof(int));
	int failed = !partners;
	for (int f = 0; !failed && f < *count; f++) {
		MeshOptFace *a = &faces[f];
		a->reason = MESH_OPT_ALONE;
		if (a->count != 3 || a->level < MESH_OPT_PAIR) {
			continue;
		}
		if (a->fixed) {
			a->reason = MESH_OPT_FIXED;
			continue;
		}
		for (int k = 0; k < 3; k++) {
			int p = a->corners[k], q = a->corners[(k + 1) % 3];
			for (int i = around.starts[p]; !failed && i < around.starts[p + 1]; i++) {
				int g = around.faces[i];
				const MeshOptFace *b = &faces[g];
				int j = g != f && b->count == 3 && b->material == a->material && !b->fixed ? edge_of(b, q, p) : -1;
				if (j < 0) {
					continue;
				}
				MeshOptFace quad;
				MeshOptReason why;
				double moved = 0.0;
				int shape;
				// The one of the two that lets it move more decides.
				double own_a = a->limit < 0.0 ? warp : a->limit, own_b = b->limit < 0.0 ? warp : b->limit;
				double own = own_a > own_b ? own_a : own_b;
				if (pair_frames(points, a, k, b, j, own, -1.0, rectangle, context, &quad, &shape, &why, &moved)
					&& (!a->textured || bake < 0.0
						|| pair_frames(points, a, k, b, j, own, bake, rectangle, context, &quad, &shape, &why, &moved))) {
					if (why > a->reason || (why == MESH_OPT_WARPED && why == a->reason && moved < a->warp)) {
						a->reason = why;
						a->warp = moved;
					}
					continue;
				}
				a->reason = MESH_OPT_TAKEN;
				partners[f]++;
				if (f < g) {
					failed = candidate_add(&list, f, g, shape, &quad);
				}
			}
		}
	}
	around_free(&around);
	int pairs = failed ? 0 : pairs_take(faces, *count, &list, partners);
	free(partners);
	free(list.items);
	if (failed || pairs < 0) {
		return -1;
	}
	*count = faces_close_up(faces, *count);
	return pairs;
}

// The union of two faces across a's edge k and b's edge j, without the corners on a straight line; 0 when it can't be.
static int
merge_make(const MeshOptPoints *points, const MeshOptFace *a, int k, const MeshOptFace *b, int j, MeshOptFace *merged,
	int *shape)
{
	*merged = *a;
	merged->merged = a->merged + b->merged;
	if (merged->merged > MESH_OPT_MERGED || !cone_join(merged->plane, b->plane)
		|| (points->normals && !cone_join(merged->light, b->light))) {
		return 0;
	}
	int corners[MESH_OPT_UNION];
	int count = 0;
	for (int i = 0; i < a->count; i++) {
		corners[count++] = a->corners[(k + 1 + i) % a->count];
	}
	for (int i = 2; i < b->count; i++) {
		corners[count++] = b->corners[(j + i) % b->count];
	}
	// Only the shared edge's ends can have come onto a straight line: a's edge's end is the first corner, its start the last
	// of a's.
	int ends[2] = { a->corners[(k + 1) % a->count], a->corners[k] };
	for (int e = 0; e < 2; e++) {
		int i = 0;
		while (corners[i] != ends[e]) {
			i++;
		}
		Vector before = point_at(points->positions, corners[(i + count - 1) % count]);
		Vector at = point_at(points->positions, corners[i]);
		Vector after = point_at(points->positions, corners[(i + 1) % count]);
		Vector line = subtract(after, before);
		double off = length(cross(subtract(at, before), line));
		// The distance to the line, off / |line|, against the line's length.
		if (count > 3 && off <= MESH_OPT_STRAIGHT * dot(line, line)
			&& dot(subtract(at, before), subtract(after, at)) > 0.0) {
			memmove(&corners[i], &corners[i + 1], (size_t)(count - i - 1) * sizeof(int));
			count--;
		}
	}
	if (count > MESH_OPT_CORNERS || !convex(points, corners, count)) {
		return 0;
	}
	// The first corner a's first when it stays, so the sort's diagonal is the one it had.
	int first = 0;
	for (int i = 0; i < count; i++) {
		first = corners[i] == a->corners[0] ? i : first;
	}
	double around = 0.0;
	for (int i = 0; i < count; i++) {
		merged->corners[i] = corners[(first + i) % count];
		around += length(subtract(point_at(points->positions, corners[i]), point_at(points->positions, corners[(i + 1) % count])));
	}
	merged->count = count;
	// The perimeter's square over the area: 16 for a square, more for a strip.
	*shape = (int)floor(around * around / (length(area_of(points, merged->corners, count)) / 2.0) * 4.0 + 0.5);
	return 1;
}

int
mesh_opt_merge(const MeshOptPoints *points, MeshOptFace *faces, int *count)
{
	for (int f = 0; f < *count; f++) {
		MeshOptFace *face = &faces[f];
		face->merged = 1;
		cone_start(face->plane, area_of(points, face->corners, face->count));
		// A face that isn't convex, or has no area, or whose own corners are lit apart, stays as it is.
		face->level = face->level == MESH_OPT_MERGE && !face->textured && !face->fixed && convex(points, face->corners, face->count)
			? MESH_OPT_MERGE : face->level < MESH_OPT_PAIR ? face->level : MESH_OPT_PAIR;
		for (int k = 1; k < face->count; k++) {
			if (face->level == MESH_OPT_MERGE && face->colors[k] != face->colors[0]) {
				face->level = MESH_OPT_PAIR;
			}
		}
		for (int k = 0; points->normals && k < face->count; k++) {
			double one[4];
			cone_start(one, point_at(points->normals, face->corners[k]));
			if (k == 0) {
				memcpy(face->light, one, sizeof(one));
			}
			if (face->level == MESH_OPT_MERGE && !cone_join(face->light, one)) {
				face->level = MESH_OPT_PAIR;
			}
		}
	}
	int before = *count;
	int failed = 0;
	// Each round merges faces two at a time, the most compact first, so a floor of squares grows by its two sides.
	for (int again = 1; again && !failed;) {
		again = 0;
		Around around;
		if (around_make(&around, points, faces, *count)) {
			return -1;
		}
		Candidates list = { NULL, 0, 0 };
		for (int f = 0; !failed && f < *count; f++) {
			const MeshOptFace *a = &faces[f];
			for (int k = 0; !failed && a->level == MESH_OPT_MERGE && k < a->count; k++) {
				int p = a->corners[k], q = a->corners[(k + 1) % a->count];
				for (int i = around.starts[p]; !failed && i < around.starts[p + 1]; i++) {
					int g = around.faces[i];
					const MeshOptFace *b = &faces[g];
					int j = g > f && b->level == MESH_OPT_MERGE && b->material == a->material
						&& b->colors[0] == a->colors[0] ? edge_of(b, q, p) : -1;
					MeshOptFace merged;
					int shape;
					if (j >= 0 && merge_make(points, a, k, b, j, &merged, &shape)) {
						failed = candidate_add(&list, f, g, shape, &merged);
					}
				}
			}
		}
		around_free(&around);
		if (!failed && list.count > 0) {
			qsort(list.items, (size_t)list.count, sizeof(Candidate), candidate_compare);
			char *used = (char *)calloc((size_t)*count, 1);
			failed = !used;
			for (int i = 0; !failed && i < list.count; i++) {
				const Candidate *c = &list.items[i];
				if (used[c->a] || used[c->b]) {
					continue;
				}
				used[c->a] = used[c->b] = 1;
				parts_join(&faces[c->a], &faces[c->b]);
				faces[c->a] = c->face;
				faces[c->b].removed = 1;
				again = 1;
			}
			free(used);
			*count = faces_close_up(faces, *count);
		}
		free(list.items);
	}
	return failed ? -1 : before - *count;
}

// A face's centre as libmic3d sorts it by default, doubled: corners A and C.
static Vector
center_of(const MeshOptPoints *points, const MeshOptFace *face)
{
	Vector a = point_at(points->positions, face->corners[0]);
	Vector c = point_at(points->positions, face->corners[2]);
	Vector r = { a.x + c.x, a.y + c.y, a.z + c.z };
	return r;
}

typedef struct {
	Vector center;
	int face;
} Center;

static int
center_compare(const void *x, const void *y)
{
	const Center *a = (const Center *)x;
	const Center *b = (const Center *)y;
	if (a->center.x != b->center.x) {
		return a->center.x < b->center.x ? -1 : 1;
	}
	if (a->center.y != b->center.y) {
		return a->center.y < b->center.y ? -1 : 1;
	}
	if (a->center.z != b->center.z) {
		return a->center.z < b->center.z ? -1 : 1;
	}
	return (a->face > b->face) - (a->face < b->face);
}

int
mesh_opt_order(const MeshOptPoints *points, MeshOptFace *faces, int count)
{
	Around around;
	if (around_make(&around, points, faces, count)) {
		return -1;
	}
	size_t n = (size_t)count + 1;
	Center *centers = (Center *)malloc(n * sizeof(Center));
	int *after = (int *)malloc(n * sizeof(int));    // the face that must go before each one, -1 none
	char *placed = (char *)calloc(n, 1);
	MeshOptFace *ordered = (MeshOptFace *)malloc(n * sizeof(MeshOptFace));
	int failed = !centers || !after || !placed || !ordered;
	if (!failed) {
		for (int f = 0; f < count; f++) {
			centers[f].center = center_of(points, &faces[f]);
			centers[f].face = f;
		}
		qsort(centers, (size_t)count, sizeof(Center), center_compare);
		for (int i = 0; i < count; i++) {
			int same = i > 0 && centers[i].center.x == centers[i - 1].center.x && centers[i].center.y == centers[i - 1].center.y
				&& centers[i].center.z == centers[i - 1].center.z;
			after[centers[i].face] = same ? centers[i - 1].face : -1;
		}
	}
	for (int from = 0, to; !failed && from < count; from = to) {
		for (to = from; to < count && faces[to].material == faces[from].material; to++) {
		}
		int first = from;        // no face of the run before it is left
		int last = -1;
		for (int at = from; at < to; at++) {
			while (placed[first]) {
				first++;
			}
			int next = first;
			int most = 0;
			for (int k = 0; faces[from].level >= MESH_OPT_PAIR && last >= 0 && k < faces[last].count; k++) {
				int p = faces[last].corners[k];
				for (int i = around.starts[p]; i < around.starts[p + 1]; i++) {
					int g = around.faces[i];
					if (g < from || g >= to || placed[g] || (after[g] >= 0 && !placed[after[g]] && after[g] >= from)) {
						continue;
					}
					int shared = faces[g].textured && faces[g].slot == faces[last].slot ? 2 * MESH_OPT_CORNERS : 0;
					for (int c = 0; c < faces[g].count; c++) {
						for (int d = 0; d < faces[last].count; d++) {
							shared += faces[g].corners[c] == faces[last].corners[d];
						}
					}
					if (shared > most || (shared == most && g < next)) {
						most = shared;
						next = g;
					}
				}
			}
			// None beside it: the next one of its character.
			for (int g = first; faces[from].level >= MESH_OPT_PAIR && last >= 0 && faces[last].textured && most == 0 && g < to; g++) {
				if (!placed[g] && faces[g].slot == faces[last].slot
					&& (after[g] < from || placed[after[g]])) {
					next = g;
					break;
				}
			}
			placed[next] = 1;
			ordered[at] = faces[next];
			last = next;
		}
	}
	if (!failed) {
		memcpy(faces, ordered, (size_t)count * sizeof(MeshOptFace));
	}
	around_free(&around);
	free(centers);
	free(after);
	free(placed);
	free(ordered);
	return failed ? -1 : 0;
}
