/**
 *    Name:         mesh_levels.c
 *    Description:  A model with fewer faces (#1015), for its levels of detail: the least missed go first, and the ones left
 *                  keep their material, their picture and their colours.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.1.1: said of a triangle with a character of its own, --bake, #699)
 *    Author:       Sebastian Toyos
 *
 *    The method is published, and is written here from what the papers describe: no program's code was read or copied, so
 *    there is no licence but this repository's.
 *      - What a change costs: M. Garland and P. Heckbert, "Surface Simplification Using Quadric Error Metrics", SIGGRAPH
 *        1997. Each point keeps the sum of the squared distances to the planes of the faces that met at it, by their area,
 *        and at a border, or where two materials meet, to a plane that stands on that edge, LEVEL_EDGE times as much, so
 *        the outline and the drawing of the colours cost to move too. Points go only onto other points, the paper's subset
 *        placement: none is made, so every one has the place and the normal the model gives it.
 *      - What a change is: J. Daniels, C. Silva, J. Shepherd and E. Cohen, "Quadrilateral Mesh Simplification", SIGGRAPH
 *        Asia 2008, which takes quads off and leaves quads:
 *          a chord, the row of quads that goes from edge to opposite edge, taken out whole and its two sides sewn. It ends
 *            at a border, at a triangle, which goes with it, or where it began. A chord of faces with a picture ends at a
 *            quad with none too, which is left a triangle: a cask's staves go without what its lid is made of;
 *          a quad closed along a diagonal, two of its opposite corners made one. A point it leaves between two quads
 *            alone goes too, with the smaller of them;
 *        and for a triangle, an edge closed, the first paper's. When none of these can be done, an edge of a quad with no
 *        picture is closed too, which takes no face off but leaves triangles that can go.
 *
 *    Why quads: the VDP1 draws a picture as a character on four corners, the whole of it (model.c). A textured face can't
 *    lose a corner, for its picture would be squashed into the other three. So a textured face is there with its four
 *    corners, wherever they went, and its whole picture, or it isn't there. A triangle whose character was drawn for it
 *    (--bake) is the same with its three, and goes as a flat one does, by an edge closed.
 *
 *    What is kept: every face left is one of the model's, with its material, its picture, its corners' order and so its
 *    front. A corner that went to another point has that point's normal, of its normals the nearest to the corner's own, and
 *    the light the point had on a face of the same material. No face turns over: its front is within 90 degrees of the
 *    model's, and no change turns it more than 60 (LEVEL_FACING). None gets thinner, more concave or more bent than
 *    LEVEL_CORNER and LEVEL_FLAT say, but one that was already, which gets no worse.
 *    What is given up: the pictures of the faces that go, and the size of the others', which stretch over their room: a wall
 *    of bricks has fewer and larger bricks, and a picture cut over many faces loses the parts of those that went. The
 *    light and the shape between the points left; and in the last levels, the small and thin parts. A picture that moves
 *    costs the squared distance it goes by its area, over LEVEL_PICTURE.
 *
 *    How far a level is from the model, by which model.c gives each its size on the screen, is the farthest any point is
 *    from the nearest face left that draws what a face that met at it did, for each of them: its material and, with a
 *    picture, its character. With none left it is from where the point went. So the outline, the edges between colours and
 *    each part of a picture cut over many faces are where they were but for that much. A picture repeated face after face
 *    may be larger or slide along them, and the light may change, and neither is in it.
 *
 *    Everything goes by the faces' and points' numbers in the model, and of two changes that cost the same the first goes,
 *    so every platform makes the same levels.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "mesh_levels.h"

// The same doubles on every platform, as model.c.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

// The weights and limits are this tool's choices.
#define LEVEL_EDGE 64.0
#define LEVEL_PICTURE 16.0
// Of changes that move no surface, the one that moves its points least: a face with no picture's, over this.
#define LEVEL_TIE 1024.0
// The least cosine between a face's front before a change and after it; the least sine of a corner; the least cosine between
// the plane at a corner and the face's.
#define LEVEL_FACING 0.5
#define LEVEL_CORNER (1.0 / 16.0)
#define LEVEL_FLAT 0.5
// The most faces round a point that goes or is gone to: the hub of a wheel of more spokes stays, or each spoke would look
// at all the others.
#define LEVEL_RING 128

#define QUAD MESH_OPT_CORNERS
#define TRIANGLE 3
// A quadric's ten sums, the upper half of a symmetric matrix of four.
#define QUADRIC 10
#define NONE -1
// Of face_moved, a face that can't be; of face_across, more than one face.
#define REFUSED -2

// The changes looked at from each face: a triangle's three edges, or a quad's two diagonals, the two chords through it and,
// only when nothing else can be done, its four edges.
#define SLOTS 8
#define SLOT_CHORD 2
#define SLOT_EDGE 4

typedef struct {
	double x, y, z;
} Vector;

// A place of the model, whatever points it has there.
typedef struct {
	Vector at;
	double quadric[QUADRIC];
	int *ring;               // the faces round it
	int ring_count, ring_cap;
	int point;               // its first point; the others by next_point
	int to;                  // where it went, itself while it is here
	int moves;               // where the change being looked at takes it, itself when it stays
} Vertex;

typedef struct {
	int at[QUAD];            // its corners, vertices
	int points[QUAD];        // and which of their points
	uint32_t colors[QUAD];
	int count;               // 3 or 4
	int sides;               // how many of its corners are at a place of their own: 3 for a textured face the model closed
	int material;
	int textured;
	int slot;                // its character, 0 with no picture
	int alive;
	Vector front;            // in the model, one long
	double cost[SLOTS];      // each change's, less than 0 for none
	int flip[SLOTS];         // the change goes the other way
	int stale[SLOTS];        // the cost must be looked at again
	int seen;                // the run's marks
} Face;

// What a face comes to when a change is done.
typedef struct {
	int face;
	int count;               // 0 when it closes
	int at[QUAD];
	int points[QUAD];
	uint32_t colors[QUAD];
} Moved;

typedef struct {
	int from, to;
} Move;

struct MeshLevels {
	const MeshOptPoints *points;
	Vertex *vertices;
	int vertex_count;
	int *next_point;         // of the same vertex, NONE after the last
	Face *faces;
	int face_count;
	int alive;
	int loose;               // nothing else can be done: a quad's edges may close
	int mark;                // counts up: a face seen with an older mark isn't seen
	Move *moves;             // the change being looked at
	int move_count, move_cap;
	int *chord;              // the faces of the last chord walked, and which of each one's it is
	int *chord_way;
	int *near;
	int near_count;
	Moved *moved;
	int *looks;              // the model's faces round each vertex, one of the ones that draw the same: from looks_first[v] to
	int *looks_first;        // the next's
	int no_memory;
};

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

// One long, or zeros when it has no length.
static Vector
unit(Vector a)
{
	double l = length(a);
	Vector r = { 0.0, 0.0, 0.0 };
	if (l > 0.0) {
		r.x = a.x / l;
		r.y = a.y / l;
		r.z = a.z / l;
	}
	return r;
}

// Along a face's front, twice its area long: (C - A) x (D - B), a triangle's D its C.
static Vector
area_of(const Vector *p, int count)
{
	return cross(subtract(p[2], p[0]), subtract(p[count - 1], p[1]));
}

// Adds to a quadric weight times the squared distance to the plane through at whose direction, one long, is n.
static void
quadric_add(double *q, Vector n, Vector at, double weight)
{
	const double plane[4] = { n.x, n.y, n.z, -dot(n, at) };
	int i = 0;
	for (int a = 0; a < 4; a++) {
		for (int b = a; b < 4; b++) {
			q[i++] += plane[a] * plane[b] * weight;
		}
	}
}

// Two quadrics' sum at v. It can't be less than 0 but for its roundings.
static double
quadrics_at(const double *a, const double *b, Vector v)
{
	const double with[4] = { v.x, v.y, v.z, 1.0 };
	double sum = 0.0;
	int i = 0;
	for (int r = 0; r < 4; r++) {
		for (int c = r; c < 4; c++, i++) {
			sum += (a[i] + b[i]) * with[r] * with[c] * (r == c ? 1.0 : 2.0);
		}
	}
	return sum > 0.0 ? sum : 0.0;
}

static void
ring_add(MeshLevels *run, int v, int f)
{
	Vertex *vertex = &run->vertices[v];
	for (int i = 0; i < vertex->ring_count; i++) {
		if (vertex->ring[i] == f) {
			return;
		}
	}
	if (vertex->ring_count == vertex->ring_cap) {
		int cap = vertex->ring_cap ? vertex->ring_cap * 2 : 8;
		int *grown = (int *)realloc(vertex->ring, (size_t)cap * sizeof(int));
		if (!grown) {
			run->no_memory = 1;
			return;
		}
		vertex->ring = grown;
		vertex->ring_cap = cap;
	}
	vertex->ring[vertex->ring_count++] = f;
}

static void
ring_drop(MeshLevels *run, int v, int f)
{
	Vertex *vertex = &run->vertices[v];
	int n = 0;
	for (int i = 0; i < vertex->ring_count; i++) {
		if (vertex->ring[i] != f) {
			vertex->ring[n++] = vertex->ring[i];
		}
	}
	vertex->ring_count = n;
}

// Adds to the change that a vertex goes onto another. 0, or 1 when it can't: it goes to a third already.
static int
move_add(MeshLevels *run, int from, int to)
{
	Vertex *vertex = &run->vertices[from];
	if (from == to || vertex->moves == to) {
		return 0;
	}
	if (vertex->moves != from) {
		return 1;
	}
	if (run->move_count == run->move_cap) {
		int cap = run->move_cap ? run->move_cap * 2 : 16;
		Move *grown = (Move *)realloc(run->moves, (size_t)cap * sizeof(Move));
		if (!grown) {
			run->no_memory = 1;
			return 1;
		}
		run->moves = grown;
		run->move_cap = cap;
	}
	run->moves[run->move_count].from = from;
	run->moves[run->move_count++].to = to;
	vertex->moves = to;
	return 0;
}

static void
moves_clear(MeshLevels *run)
{
	for (int i = 0; i < run->move_count; i++) {
		run->vertices[run->moves[i].from].moves = run->moves[i].from;
	}
	run->move_count = 0;
}

// What a face comes to with the change: the vertices of its corners into at and which corner each was into from, and how
// many they are. 0 when it closes, REFUSED when it would be a picture on three corners.
static int
face_moved(const MeshLevels *run, const Face *face, int *at, int *from)
{
	int all[QUAD];
	for (int k = 0; k < face->count; k++) {
		all[k] = run->vertices[face->at[k]].moves;
	}
	if (face->count == QUAD && (all[0] == all[2] || all[1] == all[3])) {
		return 0;
	}
	int sides = 0;
	for (int k = 0; k < face->count; k++) {
		if (all[k] != all[(k + 1) % face->count]) {
			at[sides] = all[k];
			from[sides++] = k;
		}
	}
	if (sides < TRIANGLE) {
		return 0;
	}
	if (!face->textured) {
		return sides;
	}
	if (sides < face->sides) {
		return REFUSED;
	}
	for (int k = 0; k < face->count; k++) {
		at[k] = all[k];
		from[k] = k;
	}
	return face->count;
}

static void
corners_at(const MeshLevels *run, const int *at, int count, Vector *p)
{
	for (int k = 0; k < count; k++) {
		p[k] = run->vertices[at[k]].at;
	}
}

// How sound a face of front n is: the least sine of its corners, less than 0 at one that turns in, and the least cosine
// between the plane at a corner and the face's.
static void
shape_of(const Vector *p, int count, Vector n, double *shape)
{
	shape[0] = 1.0;
	shape[1] = 1.0;
	for (int k = 0; k < count; k++) {
		Vector in = subtract(p[k], p[(k + count - 1) % count]);
		Vector out = subtract(p[(k + 1) % count], p[k]);
		Vector turn = cross(in, out);
		double sides = length(in) * length(out);
		double sine = sides > 0.0 ? dot(turn, n) / sides : 0.0;
		double flat = dot(unit(turn), n);
		shape[0] = sine < shape[0] ? sine : shape[0];
		shape[1] = flat < shape[1] ? flat : shape[1];
	}
}

// The face stays as sound with the change as shape_of's limits, or as it was. count corners at at.
static int
shape_keeps(const MeshLevels *run, const Face *face, const int *at, int count)
{
	static const double least[2] = { LEVEL_CORNER, LEVEL_FLAT };
	Vector old[QUAD], p[QUAD];
	double was[2], is[2];
	corners_at(run, face->at, face->count, old);
	corners_at(run, at, count, p);
	Vector before = unit(area_of(old, face->count));
	Vector after = unit(area_of(p, count));
	// Written so that no number at all fails too, here and below. A face with no area has no front, and fails.
	if (!(dot(after, before) >= LEVEL_FACING) || !(dot(after, face->front) > 0.0)) {
		return 0;
	}
	shape_of(old, face->count, before, was);
	shape_of(p, count, after, is);
	for (int s = 0; s < 2; s++) {
		if (!(is[s] >= (was[s] < least[s] ? was[s] : least[s]))) {
			return 0;
		}
	}
	return 1;
}

// The edges at vertex v that two faces have the same way round, as they are, or with the change at the vertex v is to be:
// two faces with an edge the same way lie on each other, or three meet there. REFUSED past LEVEL_RING faces.
static int
edges_twice(MeshLevels *run, int v, int moved)
{
	int out[LEVEL_RING * 2], in[LEVEL_RING * 2];
	int n = 0;
	int twice = 0;
	int mark = ++run->mark;
	for (int m = NONE; m < (moved ? run->move_count : 0); m++) {
		if (m != NONE && run->moves[m].to != v) {
			continue;
		}
		const Vertex *vertex = &run->vertices[m == NONE ? v : run->moves[m].from];
		for (int r = 0; r < vertex->ring_count; r++) {
			Face *face = &run->faces[vertex->ring[r]];
			if (face->seen == mark) {
				continue;
			}
			face->seen = mark;
			int at[QUAD], from[QUAD];
			int count = face->count;
			if (moved) {
				count = face_moved(run, face, at, from);
			} else {
				memcpy(at, face->at, sizeof(at));
			}
			for (int k = 0; k < count; k++) {
				if (at[k] != v || at[(k + 1) % count] == v) {
					continue;
				}
				// A closed corner has v twice in a row: the edge that comes in is the first one's.
				int before = (k + count - 1) % count;
				if (at[before] == v) {
					before = (before + count - 1) % count;
				}
				if (n == LEVEL_RING * 2) {
					return REFUSED;
				}
				out[n] = at[(k + 1) % count];
				in[n++] = at[before];
			}
		}
	}
	for (int i = 0; i < n; i++) {
		for (int j = 0; j < i; j++) {
			twice += (out[i] == out[j]) + (in[i] == in[j]);
		}
	}
	return twice;
}

// A vertex the change leaves between two quads that share both its edges: it goes to the far corner of the smaller, which
// closes, or the two would lie on each other's edges with nothing to hold it.
static void
between_close(MeshLevels *run, int w)
{
	const Vertex *vertex = &run->vertices[w];
	if (vertex->moves != w) {
		return;
	}
	int faces[2], far_corner[2], before[2], after[2];
	double area[2];
	int n = 0;
	for (int r = 0; r < vertex->ring_count; r++) {
		int at[QUAD], from[QUAD];
		const Face *face = &run->faces[vertex->ring[r]];
		int count = face_moved(run, face, at, from);
		if (count == 0) {
			continue;
		}
		if (n == 2 || count != QUAD || face->sides != QUAD) {
			return;
		}
		for (int k = 0; k < QUAD; k++) {
			if (at[k] == w) {
				after[n] = at[(k + 1) % QUAD];
				far_corner[n] = at[(k + 2) % QUAD];
				before[n] = at[(k + 3) % QUAD];
			}
		}
		Vector p[QUAD];
		corners_at(run, at, QUAD, p);
		area[n] = length(area_of(p, QUAD));
		faces[n++] = vertex->ring[r];
	}
	if (n < 2 || before[0] != after[1] || after[0] != before[1]) {
		return;
	}
	int goes = area[0] < area[1] || (area[0] == area[1] && faces[0] > faces[1]) ? 0 : 1;
	(void)move_add(run, w, far_corner[goes]);
}

// The change's cost for each face it takes off, or the whole of one that takes none, less than 0 when it can't be done.
static double
change_cost(MeshLevels *run)
{
	if (run->move_count == 0) {
		return -1.0;
	}
	double cost = 0.0;
	int gone = 0;
	int mark = ++run->mark;
	for (int m = 0; m < run->move_count; m++) {
		const Vertex *from = &run->vertices[run->moves[m].from];
		const Vertex *to = &run->vertices[run->moves[m].to];
		if (to->moves != run->moves[m].to || from->ring_count > LEVEL_RING || to->ring_count > LEVEL_RING) {
			return -1.0;
		}
		cost += quadrics_at(from->quadric, to->quadric, to->at);
		Vector way = subtract(to->at, from->at);
		for (int r = 0; r < from->ring_count; r++) {
			Face *face = &run->faces[from->ring[r]];
			Vector p[QUAD];
			corners_at(run, face->at, face->count, p);
			cost += dot(way, way) * length(area_of(p, face->count)) / (face->textured ? LEVEL_PICTURE : LEVEL_TIE);
			if (face->seen == mark) {
				continue;
			}
			face->seen = mark;
			int at[QUAD], corner[QUAD];
			int count = face_moved(run, face, at, corner);
			if (count == 0) {
				gone++;
			} else if (count == REFUSED || !shape_keeps(run, face, at, count)) {
				return -1.0;
			}
		}
	}
	// The last face stays: a level is something to draw.
	if ((gone == 0 && !run->loose) || gone >= run->alive) {
		return -1.0;
	}
	for (int m = 0; m < run->move_count; m++) {
		int v = run->moves[m].to;
		int first = 1;
		for (int j = 0; j < m; j++) {
			first = first && run->moves[j].to != v;
		}
		if (!first) {
			continue;
		}
		int before = edges_twice(run, v, 0);
		for (int j = 0; j < run->move_count; j++) {
			before += run->moves[j].to == v ? edges_twice(run, run->moves[j].from, 0) : 0;
		}
		int after = edges_twice(run, v, 1);
		if (after == REFUSED || after > before) {
			return -1.0;
		}
	}
	return gone > 0 ? cost / gone : cost;
}

// The face beside f on its edge from a to b, which it has from b to a: NONE at a border, REFUSED when there are more
// or it has it the same way.
static int
face_across(const MeshLevels *run, int f, int a, int b)
{
	const Vertex *vertex = &run->vertices[a];
	int found = NONE;
	for (int r = 0; r < vertex->ring_count; r++) {
		int g = vertex->ring[r];
		const Face *face = &run->faces[g];
		for (int k = 0; g != f && k < face->count; k++) {
			int p = face->at[k];
			int q = face->at[(k + 1) % face->count];
			if (p == a && q == b) {
				return REFUSED;
			}
			if (p == b && q == a) {
				if (found != NONE) {
					return REFUSED;
				}
				found = g;
			}
		}
	}
	return found;
}

// The chord through quad f, by its edge from corner way and the opposite one: its faces into chord, and into the change the
// vertices of one side onto the other's, flip the other way. With pictures it ends at the faces that have none. Returns how
// many faces it is of, less than 0 and as many when it can't be sewn: it crosses or touches itself, or three faces meet on
// it.
static int
chord_walk(MeshLevels *run, int f, int way, int flip, int pictures)
{
	int mark = ++run->mark;
	int count = 0;
	int good = 1;
	const int first[2] = { run->faces[f].at[way], run->faces[f].at[way + 1] };
	good = move_add(run, first[flip], first[1 - flip]) == 0;
	for (int half = 0; good && half < 2; half++) {
		int g = f;
		int k = way + half * 2;
		for (;;) {
			Face *face = &run->faces[g];
			if (g != f || half == 0) {
				if (face->seen == mark) {
					good = 0;
					break;
				}
				face->seen = mark;
				run->chord[count] = g;
				run->chord_way[count++] = k & 1;
			}
			// In by its edge from corner k, out by the opposite one, whose ends are here in the order of the first's: the
			// chord's two sides, which going backward are the other way round.
			int side[2] = { face->at[(k + 3) % QUAD], face->at[(k + 2) % QUAD] };
			int next = side[0] == side[1] ? NONE : face_across(run, g, side[1], side[0]);
			if (half == 0 && next == f && side[0] == first[0] && side[1] == first[1]) {
				// It came back to where it began: there is no other half.
				half = 1;
				break;
			}
			int other = half == 0 ? flip : 1 - flip;
			if (move_add(run, side[other], side[1 - other]) || next == REFUSED) {
				good = 0;
				break;
			}
			if (next == NONE || run->faces[next].count == TRIANGLE || (pictures && !run->faces[next].textured)) {
				break;
			}
			g = next;
			for (k = 0; k < QUAD && !(run->faces[g].at[k] == side[0] && run->faces[g].at[(k + 1) % QUAD] == side[1]); k++) {
			}
			if (k == QUAD) {
				good = 0;
				break;
			}
		}
	}
	for (int m = 0; good && m < run->move_count; m++) {
		good = run->vertices[run->moves[m].to].moves == run->moves[m].to;
	}
	return good ? count : -count;
}

// Puts a slot's change in the run. 0 when there is none.
static int
slot_change(MeshLevels *run, int f, int slot, int flip)
{
	const Face *face = &run->faces[f];
	if (face->count == TRIANGLE) {
		int ends[2] = { slot, (slot + 1) % TRIANGLE };
		return slot < TRIANGLE && move_add(run, face->at[ends[flip]], face->at[ends[1 - flip]]) == 0;
	}
	if (slot >= SLOT_EDGE) {
		int ends[2] = { slot - SLOT_EDGE, (slot - SLOT_EDGE + 1) % QUAD };
		return !face->textured && move_add(run, face->at[ends[flip]], face->at[ends[1 - flip]]) == 0;
	}
	if (slot >= SLOT_CHORD) {
		return chord_walk(run, f, slot - SLOT_CHORD, flip, face->textured) > 0;
	}
	int ends[2] = { slot, slot + 2 };
	if (move_add(run, face->at[ends[flip]], face->at[ends[1 - flip]])) {
		return 0;
	}
	between_close(run, face->at[(slot + 1) % QUAD]);
	between_close(run, face->at[(slot + 3) % QUAD]);
	return 1;
}

// The cost of a slot's change, the cheaper way of the two. A chord's is kept by the face it was looked at from: the
// others on it have none of their own.
static void
slot_look(MeshLevels *run, int f, int slot)
{
	Face *face = &run->faces[f];
	face->cost[slot] = -1.0;
	face->stale[slot] = 0;
	for (int flip = 0; flip < 2; flip++) {
		double cost = slot_change(run, f, slot, flip) ? change_cost(run) : -1.0;
		moves_clear(run);
		if (cost >= 0.0 && (face->cost[slot] < 0.0 || cost < face->cost[slot])) {
			face->cost[slot] = cost;
			face->flip[slot] = flip;
		}
	}
	if (face->count == TRIANGLE || slot < SLOT_CHORD || slot >= SLOT_EDGE) {
		return;
	}
	int count = chord_walk(run, f, slot - SLOT_CHORD, 0, face->textured);
	moves_clear(run);
	for (int i = 1; i < count; i++) {
		Face *other = &run->faces[run->chord[i]];
		if (other->textured != face->textured) {
			// Its own chord is of the faces with a picture alone.
			continue;
		}
		other->cost[SLOT_CHORD + run->chord_way[i]] = -1.0;
		other->stale[SLOT_CHORD + run->chord_way[i]] = 0;
	}
}

// A face whose changes must be looked at again, and its chords' on every face of them.
static void
face_stale(MeshLevels *run, int f)
{
	Face *face = &run->faces[f];
	for (int s = SLOT_CHORD; face->count == QUAD && s < SLOT_EDGE; s++) {
		int count = face->stale[s] ? 0 : abs(chord_walk(run, f, s - SLOT_CHORD, 0, 0));
		moves_clear(run);
		for (int i = 0; i < count; i++) {
			run->faces[run->chord[i]].stale[SLOT_CHORD + run->chord_way[i]] = 1;
		}
	}
	for (int s = 0; s < SLOTS; s++) {
		face->stale[s] = 1;
	}
}

static void
near_add(MeshLevels *run, int v, int mark)
{
	const Vertex *vertex = &run->vertices[v];
	for (int r = 0; r < vertex->ring_count; r++) {
		Face *face = &run->faces[vertex->ring[r]];
		if (face->seen != mark) {
			face->seen = mark;
			run->near[run->near_count++] = vertex->ring[r];
		}
	}
}

// The faces of the change into near, first, and returns how many; then the ones whose changes it can touch, two faces on:
// a quad's diagonal looks at the far corner of a neighbour.
static int
near_find(MeshLevels *run)
{
	int mark = ++run->mark;
	run->near_count = 0;
	for (int m = 0; m < run->move_count; m++) {
		near_add(run, run->moves[m].from, mark);
		near_add(run, run->moves[m].to, mark);
	}
	int changed = run->near_count;
	int from = 0;
	for (int step = 0; step < 2; step++) {
		int to = run->near_count;
		for (int i = from; i < to; i++) {
			const Face *face = &run->faces[run->near[i]];
			for (int k = 0; k < face->count; k++) {
				// Nothing goes to or from a hub, so what is beyond it is as it was.
				if (run->vertices[face->at[k]].ring_count <= LEVEL_RING) {
					near_add(run, face->at[k], mark);
				}
			}
		}
		from = to;
	}
	return changed;
}

// The point of vertex v whose normal is nearest to point p's, of the same ones the first.
static int
point_nearest(const MeshLevels *run, int v, int p)
{
	const double *normals = run->points->normals;
	int best = run->vertices[v].point;
	if (!normals) {
		return best;
	}
	Vector own = { normals[p * 3], normals[p * 3 + 1], normals[p * 3 + 2] };
	double most = -2.0;
	for (int q = best; q != NONE; q = run->next_point[q]) {
		Vector other = { normals[q * 3], normals[q * 3 + 1], normals[q * 3 + 2] };
		double same = dot(unit(own), unit(other));
		if (same > most) {
			most = same;
			best = q;
		}
	}
	return best;
}

// The colour vertex v has on a face of face's material, of several on the one whose front is nearest to its own, and of
// those the first; or own when there is none.
static uint32_t
color_at(const MeshLevels *run, const Face *face, int v, uint32_t own)
{
	const Vertex *vertex = &run->vertices[v];
	uint32_t color = own;
	double most = -2.0;
	int first = NONE;
	for (int r = 0; r < vertex->ring_count; r++) {
		int g = vertex->ring[r];
		const Face *other = &run->faces[g];
		double same = dot(face->front, other->front);
		if (other->material != face->material || !(same > most || (same == most && g < first))) {
			continue;
		}
		for (int k = 0; k < other->count; k++) {
			if (other->at[k] == v) {
				most = same;
				first = g;
				color = other->colors[k];
				break;
			}
		}
	}
	return color;
}

static void
change_do(MeshLevels *run)
{
	int changed = near_find(run);
	// near_find's marks and the chords' are the same counter's: the list is what is kept.
	Move *moves = run->moves;
	int move_count = run->move_count;
	run->moves = NULL;
	run->move_count = 0;
	run->move_cap = 0;
	for (int m = 0; m < move_count; m++) {
		run->vertices[moves[m].from].moves = moves[m].from;
	}
	for (int i = 0; i < run->near_count; i++) {
		face_stale(run, run->near[i]);
	}
	free(run->moves);
	run->moves = moves;
	run->move_count = move_count;
	run->move_cap = move_count;
	for (int m = 0; m < move_count; m++) {
		run->vertices[moves[m].from].moves = moves[m].to;
	}

	// All of them first, while each vertex has the colours it had.
	for (int i = 0; i < changed; i++) {
		const Face *face = &run->faces[run->near[i]];
		Moved *moved = &run->moved[i];
		int from[QUAD];
		moved->face = run->near[i];
		moved->count = face_moved(run, face, moved->at, from);
		for (int k = 0; k < moved->count; k++) {
			int same = moved->at[k] == face->at[from[k]];
			moved->points[k] = same ? face->points[from[k]] : point_nearest(run, moved->at[k], face->points[from[k]]);
			moved->colors[k] = same ? face->colors[from[k]] : color_at(run, face, moved->at[k], face->colors[from[k]]);
		}
	}
	for (int i = 0; i < changed; i++) {
		const Moved *moved = &run->moved[i];
		Face *face = &run->faces[moved->face];
		for (int k = 0; k < face->count; k++) {
			ring_drop(run, face->at[k], moved->face);
		}
		if (moved->count == 0) {
			face->alive = 0;
			run->alive--;
			continue;
		}
		face->sides = moved->count < face->sides ? moved->count : face->sides;
		face->count = moved->count;
		for (int k = 0; k < face->count; k++) {
			face->at[k] = moved->at[k];
			face->points[k] = moved->points[k];
			face->colors[k] = moved->colors[k];
			ring_add(run, face->at[k], moved->face);
		}
	}
	for (int m = 0; m < run->move_count; m++) {
		Vertex *from = &run->vertices[run->moves[m].from];
		Vertex *to = &run->vertices[run->moves[m].to];
		from->to = run->moves[m].to;
		for (int q = 0; q < QUADRIC; q++) {
			to->quadric[q] += from->quadric[q];
		}
	}
	moves_clear(run);
}

// How far the search for a change has gone since the last one: the ones that take a face off; the quads' edges too; and
// again with every cost looked at, as a chord that can't be walked whole can't be marked whole either.
enum { SEARCH_FACES, SEARCH_EDGES, SEARCH_ALL };

int
mesh_levels_reduce(MeshLevels *run, int most)
{
	int search = SEARCH_FACES;
	while (!run->no_memory && run->alive > most) {
		run->loose = search != SEARCH_FACES;
		int slots = run->loose ? SLOTS : SLOT_EDGE;
		int best = NONE;
		int slot = 0;
		for (int f = 0; f < run->face_count; f++) {
			Face *face = &run->faces[f];
			for (int s = 0; face->alive && s < slots; s++) {
				if (face->stale[s]) {
					slot_look(run, f, s);
				}
			}
		}
		for (int f = 0; f < run->face_count; f++) {
			const Face *face = &run->faces[f];
			for (int s = 0; face->alive && s < slots; s++) {
				if (face->cost[s] >= 0.0 && (best == NONE || face->cost[s] < run->faces[best].cost[slot])) {
					best = f;
					slot = s;
				}
			}
		}
		if (best == NONE) {
			if (search == SEARCH_ALL) {
				break;
			}
			search++;
			for (int f = 0; search == SEARCH_ALL && f < run->face_count; f++) {
				for (int s = 0; s < SLOTS; s++) {
					run->faces[f].stale[s] = 1;
				}
			}
			continue;
		}
		// As it is now, not as it was looked at: the same but where a mark was missed, which is put right and chosen again.
		Face *face = &run->faces[best];
		double cost = slot_change(run, best, slot, face->flip[slot]) ? change_cost(run) : -1.0;
		if (cost != face->cost[slot]) {
			moves_clear(run);
			slot_look(run, best, slot);
			continue;
		}
		change_do(run);
		search = SEARCH_FACES;
	}
	return run->no_memory ? -1 : run->alive;
}

void
mesh_levels_faces(const MeshLevels *run, MeshOptFace *out)
{
	for (int f = 0; f < run->face_count; f++) {
		const Face *face = &run->faces[f];
		if (!face->alive) {
			continue;
		}
		memset(out, 0, sizeof(*out));
		out->count = face->count;
		out->material = face->material;
		out->textured = face->textured;
		out->source = f;
		for (int k = 0; k < QUAD; k++) {
			int corner = k < face->count ? k : TRIANGLE - 1;
			out->corners[k] = face->points[corner];
			out->colors[k] = face->colors[corner];
		}
		out++;
	}
}

// The squared distance from p to the segment from a to b.
static double
segment_distance(Vector p, Vector a, Vector b)
{
	Vector ab = subtract(b, a);
	Vector ap = subtract(p, a);
	double whole = dot(ab, ab);
	double t = whole > 0.0 ? dot(ap, ab) / whole : 0.0;
	t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
	Vector off = { ap.x - ab.x * t, ap.y - ab.y * t, ap.z - ab.z * t };
	return dot(off, off);
}

// The squared distance from p to a triangle: to its plane when p is over it, or to the nearest edge.
static double
triangle_distance(Vector p, Vector a, Vector b, Vector c)
{
	Vector n = cross(subtract(b, a), subtract(c, a));
	double area = dot(n, n);
	if (area > 0.0 && dot(cross(subtract(b, a), subtract(p, a)), n) >= 0.0 && dot(cross(subtract(c, b), subtract(p, b)), n) >= 0.0
		&& dot(cross(subtract(a, c), subtract(p, c)), n) >= 0.0) {
		double off = dot(subtract(p, a), n);
		return off * off / area;
	}
	double d = segment_distance(p, a, b);
	double other = segment_distance(p, b, c);
	d = other < d ? other : d;
	other = segment_distance(p, c, a);
	return other < d ? other : d;
}

static int
looks_same(const Face *a, const Face *b)
{
	return a->material == b->material && a->slot == b->slot;
}

// The squared distance from p to the nearest face left that draws what look does, or far2 when it is less.
static double
look_distance(const MeshLevels *run, Vector p, const Face *look, double far2)
{
	double least = far2;
	for (int f = 0; f < run->face_count; f++) {
		const Face *face = &run->faces[f];
		if (!face->alive || !looks_same(face, look)) {
			continue;
		}
		Vector q[QUAD];
		corners_at(run, face->at, face->count, q);
		for (int t = 0; t < face->count - 2; t++) {
			double d = triangle_distance(p, q[0], q[t + 1], q[t + 2]);
			least = d < least ? d : least;
		}
	}
	return least;
}

double
mesh_levels_error(const MeshLevels *run)
{
	double most = 0.0;
	for (int v = 0; v < run->vertex_count; v++) {
		const Vertex *vertex = &run->vertices[v];
		int to = v;
		while (run->vertices[to].to != to) {
			to = run->vertices[to].to;
		}
		Vector way = subtract(run->vertices[to].at, vertex->at);
		double gone = dot(way, way);
		for (int i = run->looks_first[v]; gone > most && i < run->looks_first[v + 1]; i++) {
			double d = look_distance(run, vertex->at, &run->faces[run->looks[i]], gone);
			most = d > most ? d : most;
		}
	}
	return sqrt(most);
}

// A point and where it is, to put together the ones at one place.
typedef struct {
	Vector at;
	int point;
} Placed;

static int
placed_compare(const void *left, const void *right)
{
	const Placed *a = (const Placed *)left;
	const Placed *b = (const Placed *)right;
	const double p[3] = { a->at.x, a->at.y, a->at.z };
	const double q[3] = { b->at.x, b->at.y, b->at.z };
	for (int k = 0; k < 3; k++) {
		if (p[k] != q[k]) {
			return p[k] < q[k] ? -1 : 1;
		}
	}
	return (a->point > b->point) - (a->point < b->point);
}

// The vertices, numbered by their first points', and each point's into vertex_of.
static int
vertices_make(MeshLevels *run, int *vertex_of)
{
	int count = run->points->count;
	Placed *placed = (Placed *)malloc(((size_t)count + 1) * sizeof(Placed));
	if (!placed) {
		return 1;
	}
	for (int i = 0; i < count; i++) {
		// 0.0 added makes -0.0 the same place as 0.0.
		placed[i].at.x = run->points->positions[i * 3] + 0.0;
		placed[i].at.y = run->points->positions[i * 3 + 1] + 0.0;
		placed[i].at.z = run->points->positions[i * 3 + 2] + 0.0;
		placed[i].point = i;
		run->next_point[i] = NONE;
	}
	qsort(placed, (size_t)count, sizeof(Placed), placed_compare);
	for (int i = 0; i < count; i++) {
		int same = i > 0 && placed[i].at.x == placed[i - 1].at.x && placed[i].at.y == placed[i - 1].at.y
			&& placed[i].at.z == placed[i - 1].at.z;
		vertex_of[placed[i].point] = same ? vertex_of[placed[i - 1].point] : placed[i].point;
		if (same) {
			run->next_point[placed[i - 1].point] = placed[i].point;
		}
	}
	free(placed);
	// Till here a vertex is its first point's number, which is no more than any of its points'.
	for (int i = 0; i < count; i++) {
		if (vertex_of[i] != i) {
			vertex_of[i] = vertex_of[vertex_of[i]];
			continue;
		}
		Vertex *vertex = &run->vertices[run->vertex_count];
		vertex->at.x = run->points->positions[i * 3] + 0.0;
		vertex->at.y = run->points->positions[i * 3 + 1] + 0.0;
		vertex->at.z = run->points->positions[i * 3 + 2] + 0.0;
		vertex->point = i;
		vertex->to = run->vertex_count;
		vertex->moves = run->vertex_count;
		vertex_of[i] = run->vertex_count++;
	}
	return 0;
}

// The edge from corner k of face f ends there, or another material begins: a plane stands on it, square to the face.
static void
edge_quadric(MeshLevels *run, int f, int k)
{
	const Face *face = &run->faces[f];
	int a = face->at[k];
	int b = face->at[(k + 1) % face->count];
	if (a == b) {
		return;
	}
	int g = face_across(run, f, a, b);
	if (g >= 0 && run->faces[g].material == face->material) {
		return;
	}
	Vector edge = subtract(run->vertices[b].at, run->vertices[a].at);
	Vector n = unit(cross(edge, face->front));
	quadric_add(run->vertices[a].quadric, n, run->vertices[a].at, dot(edge, edge) * LEVEL_EDGE);
	quadric_add(run->vertices[b].quadric, n, run->vertices[a].at, dot(edge, edge) * LEVEL_EDGE);
}

// The faces round each vertex, one of the ones that draw the same.
static int
looks_make(MeshLevels *run)
{
	size_t total = 0;
	for (int v = 0; v < run->vertex_count; v++) {
		total += (size_t)run->vertices[v].ring_count;
	}
	run->looks = (int *)malloc((total + 1) * sizeof(int));
	run->looks_first = (int *)malloc(((size_t)run->vertex_count + 1) * sizeof(int));
	if (!run->looks || !run->looks_first) {
		return 1;
	}
	int n = 0;
	for (int v = 0; v < run->vertex_count; v++) {
		const Vertex *vertex = &run->vertices[v];
		int first = n;
		run->looks_first[v] = first;
		for (int r = 0; r < vertex->ring_count; r++) {
			int known = 0;
			for (int i = first; i < n && !known; i++) {
				known = looks_same(&run->faces[run->looks[i]], &run->faces[vertex->ring[r]]);
			}
			if (!known) {
				run->looks[n++] = vertex->ring[r];
			}
		}
	}
	run->looks_first[run->vertex_count] = n;
	return 0;
}

// A face as the run keeps it: alive when it has an area.
static void
face_make(MeshLevels *run, int f, const MeshOptFace *in, const int *vertex_of)
{
	Face *face = &run->faces[f];
	face->material = in->material;
	face->textured = in->textured;
	face->slot = in->textured ? in->slot : 0;
	int all[QUAD];
	for (int k = 0; k < in->count; k++) {
		all[k] = vertex_of[in->corners[k]];
	}
	for (int k = 0; k < in->count; k++) {
		int alone = all[k] != all[(k + 1) % in->count];
		face->sides += alone;
		// A polygon with two corners at one place is a triangle; a picture has the four.
		if (alone || in->textured) {
			face->at[face->count] = all[k];
			face->points[face->count] = in->corners[k];
			face->colors[face->count++] = in->colors[k];
		}
	}
	if (face->sides < TRIANGLE) {
		return;
	}
	Vector p[QUAD];
	corners_at(run, face->at, face->count, p);
	Vector area = area_of(p, face->count);
	face->front = unit(area);
	face->alive = length(area) > 0.0;
	if (!face->alive) {
		return;
	}
	run->alive++;
	for (int k = 0; k < face->count; k++) {
		Vertex *vertex = &run->vertices[face->at[k]];
		ring_add(run, face->at[k], f);
		quadric_add(vertex->quadric, face->front, vertex->at, length(area) / 2.0);
	}
	for (int s = 0; s < SLOTS; s++) {
		face->cost[s] = -1.0;
		face->stale[s] = 1;
	}
}

MeshLevels *
mesh_levels_new(const MeshOptPoints *points, const MeshOptFace *faces, int count)
{
	MeshLevels *run = (MeshLevels *)calloc(1, sizeof(MeshLevels));
	int *vertex_of = (int *)malloc(((size_t)points->count + 1) * sizeof(int));
	if (!run || !vertex_of) {
		free(run);
		free(vertex_of);
		return NULL;
	}
	size_t room = (size_t)count + 1;
	run->points = points;
	run->face_count = count;
	run->vertices = (Vertex *)calloc((size_t)points->count + 1, sizeof(Vertex));
	run->next_point = (int *)malloc(((size_t)points->count + 1) * sizeof(int));
	run->faces = (Face *)calloc(room, sizeof(Face));
	run->chord = (int *)malloc(room * sizeof(int));
	run->chord_way = (int *)malloc(room * sizeof(int));
	run->near = (int *)malloc(room * sizeof(int));
	run->moved = (Moved *)malloc(room * sizeof(Moved));
	int failed = !run->vertices || !run->next_point || !run->faces || !run->chord || !run->chord_way || !run->near
		|| !run->moved || vertices_make(run, vertex_of);
	for (int f = 0; !failed && f < count; f++) {
		face_make(run, f, &faces[f], vertex_of);
	}
	for (int f = 0; !failed && !run->no_memory && f < count; f++) {
		for (int k = 0; run->faces[f].alive && k < run->faces[f].count; k++) {
			edge_quadric(run, f, k);
		}
	}
	failed = failed || run->no_memory || looks_make(run);
	free(vertex_of);
	if (failed) {
		mesh_levels_free(run);
		return NULL;
	}
	return run;
}

void
mesh_levels_free(MeshLevels *run)
{
	if (!run) {
		return;
	}
	for (int v = 0; run->vertices && v < run->vertex_count; v++) {
		free(run->vertices[v].ring);
	}
	free(run->vertices);
	free(run->next_point);
	free(run->faces);
	free(run->moves);
	free(run->chord);
	free(run->chord_way);
	free(run->near);
	free(run->moved);
	free(run->looks);
	free(run->looks_first);
	free(run);
}
