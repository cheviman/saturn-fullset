/**
 *    Name:         mesh_decide.c
 *    Description:  A model's decisions (#1049): the text into decisions, and each of them into the model.
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: a face's rectangle of a picture, #1083)
 *    Author:       Sebastian Toyos
 *
 *    A point of the file is a place: every vertex of the model that is there in every frame. A model has several at one
 *    where its faces have other normals or texture coordinates (a hard edge, a seam), and a decision about the place is
 *    about them all. The place is looked for once, where the point's line is, and then goes with its vertices wherever
 *    later lines take them.
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mesh_decide.h"

#define CORNERS MESH_DOC_CORNERS
#define TRIANGLE 3
#define AXES 3

// How near a point's line has to be to a vertex, in parts of the model's size: what nine digits of a coordinate and an
// exporter's rounding to six leave, far under the distance of two points of a model that will be seen.
#define NEAR_PARTS 1e-5
// Texture coordinates and colours, 0 to 1, that are the same: under a tenth of a dot of the largest character.
#define SAME_COORD 1e-4
// What a mirror may make of a model: far over what 16-bit indices hold, and under what memory does.
#define FACES_MAX 262144
#define TOKENS_MAX 32
// The most of a file that is read as decisions.
#define FILE_MAX_BYTES (64 * 1024 * 1024)

// ------------------------------------------------------------------------------------------------------------------ text

typedef struct {
	const char *s;        // a number or a word; a quoted name without its quotes
	int quoted;
} Token;

typedef struct {
	char text[MESH_DECISIONS_LINE_MAX + 1];
	Token tokens[TOKENS_MAX];
	int count;
	int next;             // the one the reader is at
} Line;

// A line into its tokens, '#' and what follows left out; the reason when it can't be.
static const char *
tokens_read(Line *line)
{
	line->count = line->next = 0;
	char *s = line->text;
	for (;;) {
		while (*s == ' ' || *s == '\t' || *s == '\r') {
			s++;
		}
		if (*s == '\0' || *s == '#') {
			return NULL;
		}
		if (line->count == TOKENS_MAX) {
			return "has too many words";
		}
		Token *token = &line->tokens[line->count++];
		token->quoted = *s == '"';
		if (!token->quoted) {
			token->s = s;
			while (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\r' && *s != '#' && *s != '"') {
				s++;
			}
			if (*s == '"') {
				return "has a name with no space before it";
			}
			char end = *s;
			*s = '\0';
			if (end == '\0' || end == '#') {
				return NULL;
			}
			s++;
			continue;
		}
		// \" and \\ are the character: the name is written over itself.
		char *to = ++s;
		token->s = to;
		while (*s != '"') {
			if (*s == '\\' && (s[1] == '"' || s[1] == '\\')) {
				s++;
			}
			if (*s == '\0') {
				return "has a name with no closing quote";
			}
			*to++ = *s++;
		}
		*to = '\0';
		s++;
		if (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\r' && *s != '#') {
			return "has a name with no space after it";
		}
	}
}

static int
word_is(Line *line, const char *word)
{
	if (line->next >= line->count || line->tokens[line->next].quoted || strcmp(line->tokens[line->next].s, word) != 0) {
		return 0;
	}
	line->next++;
	return 1;
}

static int
number_read(Line *line, double *out)
{
	if (line->next >= line->count || line->tokens[line->next].quoted) {
		return 0;
	}
	const char *s = line->tokens[line->next].s;
	char *end;
	*out = strtod(s, &end);
	// Coordinates of a model are far inside this, and its square is a number.
	if (end == s || *end != '\0' || !(fabs(*out) <= 1e9)) {
		return 0;
	}
	line->next++;
	return 1;
}

static int
whole_read(Line *line, int most, int *out)
{
	double value;
	int at = line->next;
	if (!number_read(line, &value) || !(value >= 1.0 && value <= most) || floor(value) != value) {
		line->next = at;
		return 0;
	}
	*out = (int)value;
	return 1;
}

static int
vector_read(Line *line, double *out)
{
	return number_read(line, &out[0]) && number_read(line, &out[1]) && number_read(line, &out[2]);
}

// Three or four points; how many, 0 when they aren't.
static int
corners_read(Line *line, int *out)
{
	int count = 0;
	while (count < CORNERS && whole_read(line, MESH_DECISIONS_NUMBER_MAX, &out[count])) {
		count++;
	}
	return count >= TRIANGLE ? count : 0;
}

static int
rgb_read(Line *line, double *out)
{
	for (int k = 0; k < 3; k++) {
		if (!number_read(line, &out[k]) || out[k] < 0.0 || out[k] > 255.0) {
			return 0;
		}
		out[k] /= 255.0;
	}
	return 1;
}

static const char *
name_read(Line *line)
{
	return line->next < line->count && line->tokens[line->next].quoted ? line->tokens[line->next++].s : NULL;
}

// ----------------------------------------------------------------------------------------------------------- the model

// A model while its decisions are applied. A place's number is its set's: set[v] is the one vertex v belongs to, -1 none.
typedef struct {
	MeshDecisions *decisions;
	MeshDoc *doc;
	int *set;
	int set_cap;
	int sets;
	double box;           // the model's size, its box's diagonal in the first frame, as its file has it
	int materials;        // the file's
	int line;
	char *why;
} State;

static void
out_of_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

// Room for one more after count; the new part is zero.
static void *
room(void *items, int *cap, int count, size_t size)
{
	if (count < *cap) {
		return items;
	}
	int more = *cap > 0 ? *cap * 2 : 16;
	char *grown = (char *)realloc(items, (size_t)more * size);
	if (!grown) {
		out_of_memory();
	}
	memset(grown + (size_t)*cap * size, 0, (size_t)(more - *cap) * size);
	*cap = more;
	return grown;
}

// Says why a decision doesn't fit. Always 1.
static int
unfit(State *s, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vsnprintf(s->why, sizeof(s->decisions->items->why), format, args);
	va_end(args);
	return 1;
}

static void
sets_room(State *s)
{
	if (s->doc->v_count <= s->set_cap) {
		return;
	}
	int cap = s->doc->v_count * 2;
	int *set = (int *)realloc(s->set, (size_t)cap * sizeof(int));
	if (!set) {
		out_of_memory();
	}
	for (int i = s->set_cap; i < cap; i++) {
		set[i] = -1;
	}
	s->set = set;
	s->set_cap = cap;
}

static MeshDecisionPoint *
point_find(const MeshDecisions *decisions, int number)
{
	for (int i = 0; i < decisions->point_count; i++) {
		if (decisions->points[i].number == number) {
			return &decisions->points[i];
		}
	}
	return NULL;
}

static void
point_name(State *s, int number, int vertex)
{
	MeshDecisions *d = s->decisions;
	d->points = (MeshDecisionPoint *)room(d->points, &d->point_cap, d->point_count, sizeof(*d->points));
	d->points[d->point_count].number = number;
	d->points[d->point_count++].vertex = vertex;
}

// A point's set, or -1 with the reason.
static int
place_of(State *s, int number)
{
	const MeshDecisionPoint *point = point_find(s->decisions, number);
	if (!point) {
		return -unfit(s, "point %d has no line before this one", number);
	}
	if (point->vertex < 0) {
		return -unfit(s, "point %d isn't in the model", number);
	}
	return s->set[point->vertex];
}

static int
places_of(State *s, const int *numbers, int count, int *places)
{
	for (int k = 0; k < count; k++) {
		places[k] = place_of(s, numbers[k]);
		if (places[k] < 0) {
			return 1;
		}
		for (int i = 0; i < k; i++) {
			if (places[i] == places[k]) {
				return unfit(s, "points %d and %d are one", numbers[i], numbers[k]);
			}
		}
	}
	return 0;
}

static double
distance2(const double *a, const double *b)
{
	double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return x * x + y * y + z * z;
}

// Whether two vertices are within a distance, given squared, in every frame.
static int
together(const MeshDoc *doc, int a, int b, double most2)
{
	for (int f = 0; f < doc->frames; f++) {
		if (!(distance2(mesh_doc_v(doc, a, f), mesh_doc_v(doc, b, f)) <= most2)) {
			return 0;
		}
	}
	return 1;
}

// The square of how far apart vertices of one place are, under NEAR_PARTS: an exporter writes one place's alike.
static double
same2_of(double box)
{
	double near = box * NEAR_PARTS;
	return near * near * 1e-4;
}

// The vertices that are where first is in the first frame, into groups that stay together in every one: the first vertex
// of the group number which, from 1, or of vertex's when that isn't -1, with the number in *groups; else how many there
// are in *groups. -1 when there isn't that one.
static int
group_find(const MeshDoc *doc, int first, int which, int vertex, double same2, int *groups)
{
	const double *there = mesh_doc_v(doc, first, 0);
	int chosen = -1, count = 0;
	for (int v = 0; v < doc->v_count; v++) {
		if (distance2(mesh_doc_v(doc, v, 0), there) > same2) {
			continue;
		}
		int seen = 0;
		for (int u = 0; u < v && !seen; u++) {
			seen = distance2(mesh_doc_v(doc, u, 0), there) <= same2 && together(doc, u, v, same2);
		}
		if (seen) {
			continue;
		}
		count++;
		if (vertex >= 0 && together(doc, v, vertex, same2)) {
			*groups = count;
			return v;
		}
		chosen = count == which ? v : chosen;
	}
	*groups = count;
	return chosen;
}

// A face whose corners are at the places, going round the same way: its number, and in *turn which of its corners is the
// first place. -1 when there is none.
static int
face_find(const State *s, const int *places, int count, int *turn)
{
	for (int f = 0; f < s->doc->face_count; f++) {
		const MeshDocFace *face = &s->doc->faces[f];
		for (int t = 0; face->count == count && t < count; t++) {
			int k = 0;
			while (k < count && s->set[face->corners[(k + t) % count]] == places[k]) {
				k++;
			}
			if (k == count) {
				*turn = t;
				return f;
			}
		}
	}
	return -1;
}

static int
face_named(State *s, const int *numbers, int count, int *turn)
{
	int places[CORNERS];
	if (places_of(s, numbers, count, places)) {
		return -1;
	}
	int f = face_find(s, places, count, turn);
	if (f < 0) {
		int back[CORNERS], other;
		for (int k = 0; k < count; k++) {
			back[k] = places[count - 1 - k];
		}
		(void)unfit(s, face_find(s, back, count, &other) >= 0 ? "the face with these corners goes round the other way"
			: "no face has these corners");
	}
	return f;
}

static void
face_drop(MeshDoc *doc, int f)
{
	memmove(&doc->faces[f], &doc->faces[f + 1], (size_t)(doc->face_count - 1 - f) * sizeof(MeshDocFace));
	doc->face_count--;
}

// A new face just after f, which moves: the caller takes both by their numbers again.
static MeshDocFace *
face_after(MeshDoc *doc, int f)
{
	(void)mesh_doc_face_add(doc);
	MeshDocFace added = doc->faces[doc->face_count - 1];
	memmove(&doc->faces[f + 2], &doc->faces[f + 1], (size_t)(doc->face_count - 2 - f) * sizeof(MeshDocFace));
	doc->faces[f + 1] = added;
	return &doc->faces[f + 1];
}

// from's corner k into to's corner i.
static void
corner_copy(MeshDocFace *to, int i, const MeshDocFace *from, int k)
{
	to->corners[i] = from->corners[k];
	to->normals[i] = from->normals[k];
	to->uv[i][0] = from->uv[k][0];
	to->uv[i][1] = from->uv[k][1];
	to->light[i] = from->light[k];
}

// The corners past a triangle's third repeat it, as the reader leaves them.
static void
triangle_close(MeshDocFace *face)
{
	if (face->count == TRIANGLE) {
		corner_copy(face, 3, face, 2);
	}
}

static int
textured(const MeshDoc *doc, const MeshDocFace *face)
{
	return face->material >= 0 && doc->materials[face->material].picture >= 0;
}

// A normal of a face's own, in each frame, for one a decision made: -1 in a model with none.
static int
normal_flat(MeshDoc *doc, const int *corners, int count)
{
	if (!doc->has_normals) {
		return -1;
	}
	int n = mesh_doc_normal_add(doc);
	for (int f = 0; f < doc->frames; f++) {
		const double *a = mesh_doc_v(doc, corners[0], f), *b = mesh_doc_v(doc, corners[1], f);
		const double *c = mesh_doc_v(doc, corners[2], f), *d = mesh_doc_v(doc, corners[count - 1], f);
		double p[AXES], q[AXES], out[AXES];
		// The diagonals' cross product, which is a triangle's own when D is C.
		for (int k = 0; k < AXES; k++) {
			p[k] = c[k] - a[k];
			q[k] = d[k] - b[k];
		}
		for (int k = 0; k < AXES; k++) {
			out[k] = p[(k + 1) % AXES] * q[(k + 2) % AXES] - p[(k + 2) % AXES] * q[(k + 1) % AXES];
		}
		double length = sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
		double *to = mesh_doc_vn(doc, n, f);
		for (int k = 0; k < AXES; k++) {
			to[k] = length > 0.0 ? out[k] / length : k == 1 ? 1.0 : 0.0;
		}
	}
	return n;
}

// A plain colour under a name: one that is there with no picture, or a new one.
static int
material_plain(MeshDoc *doc, const char *name, const double *rgb)
{
	for (int m = 0; m < doc->material_count; m++) {
		const MeshDocMaterial *material = &doc->materials[m];
		if (material->picture < 0 && strcmp(material->name, name) == 0 && memcmp(material->rgb, rgb, sizeof(material->rgb)) == 0) {
			return m;
		}
	}
	return mesh_doc_material_add(doc, name, rgb, -1);
}

static int
one_place(const State *s, int a, int b)
{
	return a == b || (s->set[a] >= 0 && s->set[a] == s->set[b]);
}

// After points became one: takes out of each face the corners that are at the place of the one before, and out of the
// model the faces with under three left, and the quads folded on their own diagonal.
static void
faces_flat_drop(State *s)
{
	MeshDoc *doc = s->doc;
	for (int f = doc->face_count - 1; f >= 0; f--) {
		MeshDocFace *face = &doc->faces[f];
		MeshDocFace kept = *face;
		kept.count = 0;
		for (int k = 0; k < face->count; k++) {
			if (kept.count == 0 || !one_place(s, face->corners[k], kept.corners[kept.count - 1])) {
				corner_copy(&kept, kept.count++, face, k);
			}
		}
		if (kept.count > 1 && one_place(s, kept.corners[0], kept.corners[kept.count - 1])) {
			kept.count--;
		}
		if (kept.count < TRIANGLE || one_place(s, kept.corners[0], kept.corners[2])
			|| (kept.count == CORNERS && one_place(s, kept.corners[1], kept.corners[3]))) {
			face_drop(doc, f);
		} else if (kept.count < face->count) {
			triangle_close(&kept);
			*face = kept;
		}
	}
}

// Puts vertex v where vertex to is, in every frame.
static void
vertex_put(MeshDoc *doc, int v, int to)
{
	for (int f = 0; f < doc->frames; f++) {
		memcpy(mesh_doc_v(doc, v, f), mesh_doc_v(doc, to, f), AXES * sizeof(double));
	}
}

// ------------------------------------------------------------------------------------------------------- the decisions

// point <n> <x> <y> <z> [<which>]
static int
decide_point(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	int number, which = 0;
	double at[AXES];
	if (!whole_read(line, MESH_DECISIONS_NUMBER_MAX, &number) || !vector_read(line, at)) {
		return -1;
	}
	if (line->next < line->count && !whole_read(line, MESH_DECISIONS_NUMBER_MAX, &which)) {
		return -1;
	}
	if (point_find(s->decisions, number)) {
		return unfit(s, "point %d has a line already", number);
	}
	// The nearest vertex, and the ones that are with it; which counts those that part from it in another frame.
	double best = s->box * NEAR_PARTS * (s->box * NEAR_PARTS);
	int first = -1;
	for (int v = 0; v < doc->v_count; v++) {
		double d = distance2(mesh_doc_v(doc, v, 0), at);
		if (d <= best && (first < 0 || d < best)) {
			best = d;
			first = v;
		}
	}
	if (first < 0) {
		point_name(s, number, -1);
		return unfit(s, "no point of the model is there");
	}
	double same2 = same2_of(s->box);
	int groups, chosen = group_find(doc, first, which > 0 ? which : 1, -1, same2, &groups);
	if (chosen < 0 || (which == 0 && groups > 1)) {
		point_name(s, number, -1);
		return unfit(s, "%d points are there in the first frame and part in others: a last number says which, 1 to %d", groups, groups);
	}
	int set = s->set[chosen] >= 0 ? s->set[chosen] : s->sets++;
	for (int v = 0; v < doc->v_count; v++) {
		if (s->set[v] < 0 && together(doc, chosen, v, same2)) {
			s->set[v] = set;
		}
	}
	point_name(s, number, chosen);
	return 0;
}

static int
number_free(State *s, int number)
{
	return point_find(s->decisions, number) ? !unfit(s, "point %d has a line already", number) : 1;
}

static int
vertex_new(State *s, int number)
{
	int v = mesh_doc_vertex_add(s->doc);
	sets_room(s);
	s->set[v] = s->sets++;
	point_name(s, number, v);
	return v;
}

// add <n> <x> <y> <z>
static int
decide_add(State *s, Line *line)
{
	int number;
	double at[AXES];
	if (!whole_read(line, MESH_DECISIONS_NUMBER_MAX, &number) || !vector_read(line, at)) {
		return -1;
	}
	if (!number_free(s, number)) {
		return 1;
	}
	int v = vertex_new(s, number);
	for (int f = 0; f < s->doc->frames; f++) {
		memcpy(mesh_doc_v(s->doc, v, f), at, sizeof(at));
	}
	return 0;
}

// move <n> to <x> <y> <z>
static int
decide_move(State *s, Line *line)
{
	int number;
	double at[AXES];
	if (!whole_read(line, MESH_DECISIONS_NUMBER_MAX, &number) || !word_is(line, "to") || !vector_read(line, at)) {
		return -1;
	}
	int place = place_of(s, number);
	if (place < 0) {
		return 1;
	}
	double by[AXES];
	const double *from = mesh_doc_v(s->doc, point_find(s->decisions, number)->vertex, 0);
	for (int k = 0; k < AXES; k++) {
		by[k] = at[k] - from[k];
	}
	for (int v = 0; v < s->doc->v_count; v++) {
		for (int f = 0; s->set[v] == place && f < s->doc->frames; f++) {
			double *to = mesh_doc_v(s->doc, v, f);
			for (int k = 0; k < AXES; k++) {
				to[k] = f == 0 ? at[k] : to[k] + by[k];
			}
		}
	}
	return 0;
}

// weld <n> <m>...
static int
decide_weld(State *s, Line *line)
{
	int numbers[TOKENS_MAX], places[TOKENS_MAX], count = 0;
	while (line->next < line->count) {
		if (!whole_read(line, MESH_DECISIONS_NUMBER_MAX, &numbers[count++])) {
			return -1;
		}
	}
	if (count < 2) {
		return -1;
	}
	if (places_of(s, numbers, count, places)) {
		return 1;
	}
	int to = point_find(s->decisions, numbers[0])->vertex;
	for (int v = 0; v < s->doc->v_count; v++) {
		for (int k = 1; k < count; k++) {
			if (s->set[v] == places[k]) {
				vertex_put(s->doc, v, to);
				s->set[v] = places[0];
			}
		}
	}
	// One vertex of the model from here on, so its normals and coordinates are what still make several points of it.
	for (int f = 0; f < s->doc->face_count; f++) {
		for (int k = 0; k < CORNERS; k++) {
			int *corner = &s->doc->faces[f].corners[k];
			*corner = s->set[*corner] == places[0] ? to : *corner;
		}
	}
	faces_flat_drop(s);
	return 0;
}

typedef struct {
	double x;
	int v;
} AlongX;

static int
along_x(const void *a, const void *b)
{
	const AlongX *p = (const AlongX *)a, *q = (const AlongX *)b;
	return p->x < q->x ? -1 : p->x > q->x ? 1 : p->v < q->v ? -1 : p->v > q->v;
}

// weld-near <distance>: each vertex goes to the first one, in the file's order, that is within the distance in every frame
// and went to no other.
static int
decide_weld_near(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	double most;
	if (!number_read(line, &most) || !(most >= 0.0)) {
		return -1;
	}
	size_t count = (size_t)doc->v_count + 1;
	AlongX *along = (AlongX *)malloc(count * sizeof(AlongX));
	int *place = (int *)malloc(count * sizeof(int)), *to = (int *)malloc(count * sizeof(int));
	if (!along || !place || !to) {
		out_of_memory();
	}
	for (int v = 0; v < doc->v_count; v++) {
		along[v].x = mesh_doc_v(doc, v, 0)[0];
		along[v].v = v;
	}
	qsort(along, (size_t)doc->v_count, sizeof(AlongX), along_x);
	for (int i = 0; i < doc->v_count; i++) {
		place[along[i].v] = i;
		to[i] = -1;
	}
	for (int v = 0; v < doc->v_count; v++) {
		if (to[v] >= 0) {
			continue;
		}
		to[v] = v;
		for (int step = -1; step <= 1; step += 2) {
			for (int i = place[v] + step; i >= 0 && i < doc->v_count && fabs(along[i].x - along[place[v]].x) <= most; i += step) {
				int u = along[i].v;
				if (to[u] < 0 && together(doc, v, u, most * most)) {
					to[u] = v;
				}
			}
		}
	}
	int welded = 0;
	for (int v = 0; v < doc->v_count; v++) {
		if (to[v] != v) {
			vertex_put(doc, v, to[v]);
			welded++;
		}
	}
	for (int f = 0; f < doc->face_count; f++) {
		for (int k = 0; k < CORNERS; k++) {
			doc->faces[f].corners[k] = to[doc->faces[f].corners[k]];
		}
	}
	// The places of numbered points go together where their vertices did, and what was welded is one place to the faces.
	for (int v = 0; v < doc->v_count; v++) {
		int a = s->set[to[v]], b = s->set[v];
		if (to[v] == v || (a == b && a >= 0)) {
			continue;
		}
		if (a < 0) {
			a = s->set[to[v]] = b >= 0 ? b : s->sets++;
		}
		for (int u = 0; b >= 0 && b != a && u < doc->v_count; u++) {
			if (s->set[u] == b) {
				vertex_put(doc, u, to[v]);
				s->set[u] = a;
			}
		}
		s->set[v] = a;
	}
	free(along);
	free(place);
	free(to);
	if (welded == 0) {
		return unfit(s, "no two points are that near");
	}
	faces_flat_drop(s);
	return 0;
}

// The two triangles a quad is cut into by either of its diagonals: which one it was, -1 with the reason when they aren't
// there. t[0] has corners 0, 1 and 2, or 0, 1 and 3; turns are theirs from the first of those.
static int
halves_find(State *s, const int *numbers, int *t, int *turns)
{
	int places[CORNERS];
	if (places_of(s, numbers, CORNERS, places)) {
		return -1;
	}
	static const int cut[2][2][TRIANGLE] = { { { 0, 1, 2 }, { 0, 2, 3 } }, { { 0, 1, 3 }, { 1, 2, 3 } } };
	for (int d = 0; d < 2; d++) {
		int found = 0;
		for (int h = 0; h < 2; h++) {
			int own[TRIANGLE] = { places[cut[d][h][0]], places[cut[d][h][1]], places[cut[d][h][2]] };
			t[h] = face_find(s, own, TRIANGLE, &turns[h]);
			found += t[h] >= 0;
		}
		if (found == 2) {
			return d;
		}
	}
	return -unfit(s, "no two triangles make the face with these corners");
}

// The four corners of the halves in quad's order, out of both; 1 with the reason when they don't agree on their edge.
static int
halves_join(State *s, const int *t, const int *turns, int diagonal, MeshDocFace *quad)
{
	const MeshDocFace *a = &s->doc->faces[t[0]], *b = &s->doc->faces[t[1]];
	if (a->material != b->material) {
		return unfit(s, "the two triangles are of two materials");
	}
	// Each corner of the quad in the halves, by their own order from their turn; -1 where a half hasn't it.
	static const int in[2][2][CORNERS] = { { { 0, 1, 2, -1 }, { 0, -1, 1, 2 } }, { { 0, 1, -1, 2 }, { -1, 0, 1, 2 } } };
	*quad = *a;
	quad->count = CORNERS;
	for (int k = 0; k < CORNERS; k++) {
		int i = in[diagonal][0][k], j = in[diagonal][1][k];
		int ka = i >= 0 ? (i + turns[0]) % TRIANGLE : -1, kb = j >= 0 ? (j + turns[1]) % TRIANGLE : -1;
		if (ka >= 0 && kb >= 0) {
			if (textured(s->doc, a) && (fabs(a->uv[ka][0] - b->uv[kb][0]) > SAME_COORD || fabs(a->uv[ka][1] - b->uv[kb][1]) > SAME_COORD)) {
				return unfit(s, "the two triangles have other texture coordinates on the edge they share");
			}
			if (a->light[ka] != b->light[kb]) {
				return unfit(s, "the two triangles have other light on the edge they share");
			}
		}
		corner_copy(quad, k, ka >= 0 ? a : b, ka >= 0 ? ka : kb);
	}
	quad->other = b->origin;
	return 0;
}

static void
face_fix(State *s, MeshDocFace *face)
{
	face->fixed = 1;
	face->line = s->line;
}

static int
four_read(Line *line, int *numbers)
{
	return corners_read(line, numbers) == CORNERS;
}

// join <a> <b> <c> <d>
static int
decide_join(State *s, Line *line)
{
	int numbers[CORNERS], t[2], turns[2];
	if (!four_read(line, numbers)) {
		return -1;
	}
	int diagonal = halves_find(s, numbers, t, turns);
	MeshDocFace quad;
	if (diagonal < 0 || halves_join(s, t, turns, diagonal, &quad)) {
		return 1;
	}
	face_fix(s, &quad);
	s->doc->faces[t[0]] = quad;
	face_drop(s->doc, t[1]);
	return 0;
}

// flip <a> <b> <c> <d>: the two triangles by the other diagonal.
static int
decide_flip(State *s, Line *line)
{
	int numbers[CORNERS], t[2], turns[2];
	if (!four_read(line, numbers)) {
		return -1;
	}
	int diagonal = halves_find(s, numbers, t, turns);
	MeshDocFace quad;
	if (diagonal < 0 || halves_join(s, t, turns, diagonal, &quad)) {
		return 1;
	}
	static const int cut[2][2][TRIANGLE] = { { { 0, 1, 3 }, { 1, 2, 3 } }, { { 0, 1, 2 }, { 0, 2, 3 } } };
	for (int h = 0; h < 2; h++) {
		MeshDocFace *face = &s->doc->faces[t[h]];
		MeshDocFace half = quad;
		half.origin = face->origin;
		half.other = face->other;
		half.count = TRIANGLE;
		half.line = s->line;
		for (int k = 0; k < TRIANGLE; k++) {
			corner_copy(&half, k, &quad, cut[diagonal][h][k]);
		}
		triangle_close(&half);
		*face = half;
	}
	return 0;
}

// keep <face>
static int
decide_keep(State *s, Line *line)
{
	int numbers[CORNERS], turn, count = corners_read(line, numbers);
	if (!count) {
		return -1;
	}
	int f = face_named(s, numbers, count, &turn);
	if (f < 0) {
		return 1;
	}
	face_fix(s, &s->doc->faces[f]);
	return 0;
}

// split <a> <b> <c> <d>: by the edge from a to c.
static int
decide_split(State *s, Line *line)
{
	int numbers[CORNERS], turn;
	if (!four_read(line, numbers)) {
		return -1;
	}
	int f = face_named(s, numbers, CORNERS, &turn);
	if (f < 0) {
		return 1;
	}
	if (textured(s->doc, &s->doc->faces[f])) {
		return unfit(s, "the face has a picture, which the VDP1 squashes onto a triangle");
	}
	MeshDocFace quad = s->doc->faces[f];
	face_fix(s, &quad);
	quad.count = TRIANGLE;
	MeshDocFace first = quad, second = quad;
	const MeshDocFace whole = s->doc->faces[f];
	for (int k = 0; k < TRIANGLE; k++) {
		corner_copy(&first, k, &whole, (k + turn) % CORNERS);
		corner_copy(&second, k, &whole, ((k == 0 ? 0 : k + 1) + turn) % CORNERS);
	}
	triangle_close(&first);
	triangle_close(&second);
	*face_after(s->doc, f) = second;
	s->doc->faces[f] = first;
	return 0;
}

// turn <a> <b> <c> <d>: the face, drawn from its corner a.
static int
decide_turn(State *s, Line *line)
{
	int numbers[CORNERS], turn;
	if (!four_read(line, numbers)) {
		return -1;
	}
	int f = face_named(s, numbers, CORNERS, &turn);
	if (f < 0) {
		return 1;
	}
	MeshDocFace *face = &s->doc->faces[f];
	if (textured(s->doc, face)) {
		return unfit(s, "the face has a picture, whose corner says where it is drawn from");
	}
	const MeshDocFace whole = *face;
	for (int k = 0; k < CORNERS; k++) {
		corner_copy(face, k, &whole, (k + turn) % CORNERS);
	}
	face_fix(s, face);
	return 0;
}

// delete <face>
static int
decide_delete(State *s, Line *line)
{
	int numbers[CORNERS], turn, count = corners_read(line, numbers);
	if (!count) {
		return -1;
	}
	int f = face_named(s, numbers, count, &turn);
	if (f < 0) {
		return 1;
	}
	face_drop(s->doc, f);
	return 0;
}

static int
material_named(State *s, const char *name)
{
	for (int m = 0; m < s->materials; m++) {
		if (strcmp(s->doc->materials[m].name, name) == 0) {
			return m;
		}
	}
	return -unfit(s, "the model has no material '%.80s'", name);
}

// face <face> [material "<name>" | color <r> <g> <b>]
static int
decide_face(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	int numbers[CORNERS], places[CORNERS], count = corners_read(line, numbers);
	const char *name = NULL;
	double rgb[3];
	int colored = 0;
	if (!count) {
		return -1;
	}
	if (word_is(line, "material")) {
		if (!(name = name_read(line))) {
			return -1;
		}
	} else if (word_is(line, "color")) {
		if (!rgb_read(line, rgb)) {
			return -1;
		}
		colored = 1;
	}
	if (line->next < line->count) {
		return -1;
	}
	int turn;
	if (places_of(s, numbers, count, places)) {
		return 1;
	}
	if (face_find(s, places, count, &turn) >= 0) {
		return unfit(s, "there is a face with these corners");
	}
	if (doc->face_count >= FACES_MAX) {
		return unfit(s, "the model has %d faces, the most there can be", FACES_MAX);
	}
	int material = -1;
	if (name) {
		material = material_named(s, name);
		if (material < 0) {
			return 1;
		}
		// A picture's coordinates are its faces': a new one has the material's colour.
		if (doc->materials[material].picture >= 0) {
			memcpy(rgb, doc->materials[material].rgb, sizeof(rgb));
			material = material_plain(doc, name, rgb);
		}
	} else if (colored) {
		material = material_plain(doc, "color", rgb);
	}
	MeshDocFace *face = mesh_doc_face_add(doc);
	face->count = count;
	face->material = material;
	for (int k = 0; k < count; k++) {
		face->corners[k] = point_find(s->decisions, numbers[k])->vertex;
	}
	int normal = normal_flat(doc, face->corners, count);
	for (int k = 0; k < count; k++) {
		face->normals[k] = normal;
	}
	triangle_close(face);
	face_fix(s, face);
	return 0;
}

// color <face> to <r> <g> <b>
static int
decide_color(State *s, Line *line)
{
	int numbers[CORNERS], turn, count = corners_read(line, numbers);
	double rgb[3];
	if (!count || !word_is(line, "to") || !rgb_read(line, rgb)) {
		return -1;
	}
	int f = face_named(s, numbers, count, &turn);
	if (f < 0) {
		return 1;
	}
	int material = s->doc->faces[f].material;
	char name[MESH_DECISIONS_LINE_MAX];
	snprintf(name, sizeof(name), "%s", material >= 0 ? s->doc->materials[material].name : "color");
	material = material_plain(s->doc, name, rgb);
	s->doc->faces[f].material = material;
	s->doc->faces[f].line = s->line;
	return 0;
}

// material "<name>" to <r> <g> <b> | material "<name>" as "<other>"
static int
decide_material(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	const char *name = name_read(line), *other = NULL;
	double rgb[3];
	if (!name) {
		return -1;
	}
	if (word_is(line, "as")) {
		if (!(other = name_read(line))) {
			return -1;
		}
	} else if (!word_is(line, "to") || !rgb_read(line, rgb)) {
		return -1;
	}
	int from = material_named(s, name);
	if (from < 0) {
		return 1;
	}
	if (!other) {
		if (doc->materials[from].picture >= 0) {
			return unfit(s, "its faces are drawn with its picture");
		}
		memcpy(doc->materials[from].rgb, rgb, sizeof(rgb));
		return 0;
	}
	int to = material_named(s, other);
	if (to < 0) {
		return 1;
	}
	if (doc->materials[from].picture < 0 && doc->materials[to].picture >= 0) {
		return unfit(s, "the faces of '%.80s' have no texture coordinates for a picture", name);
	}
	for (int f = 0; f < doc->face_count; f++) {
		if (doc->faces[f].material == from) {
			doc->faces[f].material = to;
			doc->faces[f].line = s->line;
		}
	}
	return 0;
}

// extrude <face> by <x> <y> <z> as <n>...: the face moves, and a new one joins each of its edges to where it was.
static int
decide_extrude(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	int numbers[CORNERS], names[CORNERS], turn, count = corners_read(line, numbers);
	double by[AXES];
	if (!count || !word_is(line, "by") || !vector_read(line, by) || !word_is(line, "as")) {
		return -1;
	}
	for (int k = 0; k < count; k++) {
		if (!whole_read(line, MESH_DECISIONS_NUMBER_MAX, &names[k])) {
			return -1;
		}
	}
	int f = face_named(s, numbers, count, &turn);
	if (f < 0) {
		return 1;
	}
	for (int k = 0; k < count; k++) {
		if (!number_free(s, names[k])) {
			return 1;
		}
		for (int i = 0; i < k; i++) {
			if (names[i] == names[k]) {
				return unfit(s, "point %d is named twice", names[k]);
			}
		}
	}
	if (by[0] == 0.0 && by[1] == 0.0 && by[2] == 0.0) {
		return unfit(s, "it goes nowhere");
	}
	if (doc->face_count + count > FACES_MAX) {
		return unfit(s, "the model has %d faces, and %d are the most there can be", doc->face_count, FACES_MAX);
	}
	int old[CORNERS], moved[CORNERS];
	for (int k = 0; k < count; k++) {
		old[k] = doc->faces[f].corners[(k + turn) % count];
	}
	for (int k = 0; k < count; k++) {
		moved[k] = vertex_new(s, names[k]);
		for (int i = 0; i < doc->frames; i++) {
			for (int a = 0; a < AXES; a++) {
				mesh_doc_v(doc, moved[k], i)[a] = mesh_doc_v(doc, old[k], i)[a] + by[a];
			}
		}
	}
	int material = doc->faces[f].material;
	if (material >= 0 && doc->materials[material].picture >= 0) {
		char name[MESH_DECISIONS_LINE_MAX];
		double rgb[3];
		snprintf(name, sizeof(name), "%s", doc->materials[material].name);
		memcpy(rgb, doc->materials[material].rgb, sizeof(rgb));
		material = material_plain(doc, name, rgb);
	}
	for (int k = 0; k < count; k++) {
		int next = (k + 1) % count;
		int corners[CORNERS] = { old[k], old[next], moved[next], moved[k] };
		int normal = normal_flat(doc, corners, CORNERS);
		MeshDocFace *side = mesh_doc_face_add(doc);
		const MeshDocFace *face = &doc->faces[f];
		side->count = CORNERS;
		side->material = material;
		for (int c = 0; c < CORNERS; c++) {
			side->corners[c] = corners[c];
			side->normals[c] = normal;
			side->light[c] = face->light[((c == 0 || c == 3 ? k : next) + turn) % count];
		}
		face_fix(s, side);
	}
	for (int k = 0; k < count; k++) {
		doc->faces[f].corners[(k + turn) % count] = moved[k];
	}
	triangle_close(&doc->faces[f]);
	doc->faces[f].line = s->line;
	return 0;
}

// A material's picture, for a face that is to have it: the one named, or the face's own, or, for a face in a plain colour
// that has the name of a material with a picture (one made by face, or coloured), that material's. -1 with the reason.
static int
picture_material(State *s, const MeshDocFace *face, const char *name)
{
	const MeshDoc *doc = s->doc;
	if (name) {
		int m = material_named(s, name);
		if (m >= 0 && doc->materials[m].picture < 0) {
			return -unfit(s, "the material '%.80s' has no picture", name);
		}
		return m;
	}
	int own = face->material;
	for (int m = 0; own >= 0 && m < s->materials; m++) {
		if (doc->materials[m].picture >= 0 && (doc->materials[own].picture >= 0 ? m == own
				: strcmp(doc->materials[m].name, doc->materials[own].name) == 0)) {
			return m;
		}
	}
	return -unfit(s, "the face has no picture: material \"<name>\" after the points says whose");
}

// picture <a> <b> <c> <d> [material "<name>"] at <x> <y> <w> <h> [mirrored]: the face drawn with that rectangle of a
// material's picture, a at its upper left and the others round it as the face goes, b lower left, c lower right; mirrored,
// a at its upper right, b lower right. The texture coordinates are what an OBJ gives, so the converter cuts the same
// character from them.
static int
decide_picture(State *s, Line *line)
{
	int numbers[CORNERS], turn, count = corners_read(line, numbers);
	const char *name = NULL;
	double at[4];
	if (!count) {
		return -1;
	}
	if (word_is(line, "material") && !(name = name_read(line))) {
		return -1;
	}
	if (!word_is(line, "at")) {
		return -1;
	}
	for (int k = 0; k < 4; k++) {
		if (!number_read(line, &at[k])) {
			return -1;
		}
	}
	int mirrored = word_is(line, "mirrored");
	if (line->next < line->count) {
		return -1;
	}
	int f = face_named(s, numbers, count, &turn);
	if (f < 0) {
		return 1;
	}
	MeshDocFace *face = &s->doc->faces[f];
	if (face->count != CORNERS) {
		return unfit(s, "the face is a triangle, which the VDP1 squashes a picture onto: join it with its neighbour first");
	}
	int material = picture_material(s, face, name);
	if (material < 0) {
		return 1;
	}
	const MeshDocMaterial *picture = &s->doc->materials[material];
	// Dots are whole, and nothing is rounded: a rectangle other than the one written would be another picture.
	for (int k = 0; k < 4; k++) {
		if (floor(at[k]) != at[k]) {
			return unfit(s, "a rectangle is of whole dots");
		}
	}
	double x = at[0], y = at[1], w = at[2], h = at[3];
	if (!(w >= 1.0 && h >= 1.0 && w <= MESH_CHAR_WIDTH_MAX && h <= MESH_CHAR_HEIGHT_MAX && fmod(w, MESH_CHAR_WIDTH_STEP) == 0.0)) {
		return unfit(s, "a %gx%g rectangle: the VDP1 takes a width that is a multiple of %d up to %d, and a height of 1 to %d", w, h,
			MESH_CHAR_WIDTH_STEP, MESH_CHAR_WIDTH_MAX, MESH_CHAR_HEIGHT_MAX);
	}
	if (x < 0.0 || y < 0.0 || x + w > picture->width || y + h > picture->height) {
		return unfit(s, "the rectangle leaves the %dx%d picture of '%.80s'", picture->width, picture->height, picture->name);
	}
	// The corners in the face's order, from a: the upper left, lower left, lower right and upper right; mirrored, the same
	// with left and right traded.
	static const int right[CORNERS] = { 0, 0, 1, 1 }, down[CORNERS] = { 0, 1, 1, 0 };
	for (int k = 0; k < CORNERS; k++) {
		int i = (k + turn) % CORNERS;
		face->uv[i][0] = (x + (right[k] != mirrored ? w : 0.0)) / picture->width;
		face->uv[i][1] = 1.0 - (y + (down[k] ? h : 0.0)) / picture->height;
	}
	face->material = material;
	face->line = s->line;
	return 0;
}

// mirror x|y|z at <v>: the model's other half, whose points on the plane are the ones there are.
static int
decide_mirror(State *s, Line *line)
{
	MeshDoc *doc = s->doc;
	int axis = word_is(line, "x") ? 0 : word_is(line, "y") ? 1 : word_is(line, "z") ? 2 : -1;
	double at;
	if (axis < 0 || !word_is(line, "at") || !number_read(line, &at)) {
		return -1;
	}
	if (doc->face_count > FACES_MAX / 2) {
		return unfit(s, "the model has %d faces, and twice as many are more than %d", doc->face_count, FACES_MAX);
	}
	int vertices = doc->v_count, normals = doc->vn_count, faces = doc->face_count;
	double on = s->box * NEAR_PARTS;
	int *other = (int *)malloc(((size_t)vertices + 1) * sizeof(int));
	if (!other) {
		out_of_memory();
	}
	for (int v = 0; v < vertices; v++) {
		int plane = 1;
		for (int f = 0; f < doc->frames; f++) {
			plane = plane && fabs(mesh_doc_v(doc, v, f)[axis] - at) <= on;
		}
		other[v] = v;
		if (plane) {
			// On the plane itself, so the two halves meet.
			for (int f = 0; f < doc->frames; f++) {
				mesh_doc_v(doc, v, f)[axis] = at;
			}
			continue;
		}
		other[v] = mesh_doc_vertex_add(doc);
		for (int f = 0; f < doc->frames; f++) {
			double *to = mesh_doc_v(doc, other[v], f);
			memcpy(to, mesh_doc_v(doc, v, f), AXES * sizeof(double));
			to[axis] = 2.0 * at - to[axis];
		}
	}
	sets_room(s);
	for (int n = 0; n < normals; n++) {
		int m = mesh_doc_normal_add(doc);
		for (int f = 0; f < doc->frames; f++) {
			double *to = mesh_doc_vn(doc, m, f);
			memcpy(to, mesh_doc_vn(doc, n, f), AXES * sizeof(double));
			to[axis] = -to[axis];
		}
	}
	for (int f = 0; f < faces; f++) {
		int flat = 1;
		for (int k = 0; k < doc->faces[f].count; k++) {
			flat = flat && other[doc->faces[f].corners[k]] == doc->faces[f].corners[k];
		}
		// A face in the plane is its own other half.
		if (flat) {
			continue;
		}
		MeshDocFace *to = mesh_doc_face_add(doc);
		const MeshDocFace *from = &doc->faces[f];
		*to = *from;
		// Going round the other way, since a mirror turns the front to the back.
		for (int k = 0; k < from->count; k++) {
			corner_copy(to, k, from, from->count - 1 - k);
			to->corners[k] = other[to->corners[k]];
			to->normals[k] = to->normals[k] >= 0 ? to->normals[k] + normals : -1;
		}
		triangle_close(to);
		to->line = s->line;
	}
	free(other);
	return 0;
}

// warp <dots> [for <face>]
static int
decide_warp(State *s, Line *line)
{
	double most;
	int numbers[CORNERS], turn;
	if (!number_read(line, &most) || !(most >= 0.0)) {
		return -1;
	}
	if (!word_is(line, "for")) {
		if (line->next < line->count) {
			return -1;
		}
		s->decisions->warp = most;
		return 0;
	}
	if (corners_read(line, numbers) != TRIANGLE) {
		return -1;
	}
	int f = face_named(s, numbers, TRIANGLE, &turn);
	if (f < 0) {
		return 1;
	}
	s->doc->faces[f].warp = most;
	return 0;
}

// Each decision: 0 applied, 1 it doesn't fit, -1 it isn't written as form says. With a model of no vertices and no faces
// every one is read whole, which is how a file is checked before there is a model.
typedef struct {
	const char *word;
	int (*decide)(State *s, Line *line);
	const char *form;
} Kind;

static const Kind kinds[] = {
	{ "point", decide_point, "point <n> <x> <y> <z> [<which>]" },
	{ "add", decide_add, "add <n> <x> <y> <z>" },
	{ "move", decide_move, "move <n> to <x> <y> <z>" },
	{ "weld", decide_weld, "weld <n> <m>..." },
	{ "weld-near", decide_weld_near, "weld-near <distance>" },
	{ "join", decide_join, "join <a> <b> <c> <d>" },
	{ "flip", decide_flip, "flip <a> <b> <c> <d>" },
	{ "keep", decide_keep, "keep <a> <b> <c> [<d>]" },
	{ "split", decide_split, "split <a> <b> <c> <d>" },
	{ "turn", decide_turn, "turn <a> <b> <c> <d>" },
	{ "delete", decide_delete, "delete <a> <b> <c> [<d>]" },
	{ "face", decide_face, "face <a> <b> <c> [<d>] [material \"<name>\" | color <r> <g> <b>]" },
	{ "color", decide_color, "color <a> <b> <c> [<d>] to <r> <g> <b>" },
	{ "material", decide_material, "material \"<name>\" to <r> <g> <b>, or as \"<other>\"" },
	{ "picture", decide_picture, "picture <a> <b> <c> <d> [material \"<name>\"] at <x> <y> <w> <h> [mirrored]" },
	{ "extrude", decide_extrude, "extrude <a> <b> <c> [<d>] by <x> <y> <z> as <n>..., a number for each corner" },
	{ "mirror", decide_mirror, "mirror x|y|z at <coordinate>" },
	{ "warp", decide_warp, "warp <dots> [for <a> <b> <c>]" }
};
#define KINDS (sizeof(kinds) / sizeof(kinds[0]))

// ------------------------------------------------------------------------------------------------------------- the file

static int
wrong(const char *name, int line, const char *format, ...)
{
	va_list args;
	fprintf(stderr, "satasset: %s:%d: ", name, line);
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fprintf(stderr, "\n");
	return 1;
}

static const Kind *
kind_of_line(Line *line)
{
	for (size_t i = 0; i < KINDS; i++) {
		if (word_is(line, kinds[i].word)) {
			return &kinds[i];
		}
	}
	return NULL;
}

// The size of a model: its box's diagonal, in the first frame.
static double
box_of(const MeshDoc *doc)
{
	double low[AXES] = { 0.0, 0.0, 0.0 }, high[AXES] = { 0.0, 0.0, 0.0 };
	for (int v = 0; v < doc->v_count; v++) {
		const double *p = mesh_doc_v(doc, v, 0);
		for (int k = 0; k < AXES; k++) {
			low[k] = v == 0 || p[k] < low[k] ? p[k] : low[k];
			high[k] = v == 0 || p[k] > high[k] ? p[k] : high[k];
		}
	}
	return sqrt(distance2(low, high));
}

// The state a line is applied in; doc empty to only read it.
static void
state_init(State *s, MeshDecisions *decisions, MeshDoc *doc)
{
	memset(s, 0, sizeof(*s));
	s->decisions = decisions;
	s->doc = doc;
	s->materials = doc->material_count;
	s->box = box_of(doc);
	sets_room(s);
}

// Applies a line: 0, 1 with the reason in why, or -1 when it isn't written right, with the kind it is of, or NULL.
static int
line_apply(State *s, Line *line, const char *text, int number, char *why, const Kind **kind)
{
	snprintf(line->text, sizeof(line->text), "%s", text);
	(void)tokens_read(line);
	*kind = kind_of_line(line);
	s->line = number;
	s->why = why;
	int came = *kind ? (*kind)->decide(s, line) : -1;
	// Each reads all it takes before anything can't fit, so words left over are a mistake whatever the model is.
	return line->next < line->count ? -1 : came;
}

int
mesh_decisions_parse(const char *name, const char *text, size_t size, MeshDecisions *out)
{
	memset(out, 0, sizeof(*out));
	out->warp = -1.0;
	// A byte order mark, which an editor on Windows puts there.
	size_t at = size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;
	int number = 0, first = 0, failed = 0;
	while (!failed && at < size) {
		size_t end = at;
		while (end < size && text[end] != '\n') {
			end++;
		}
		number++;
		size_t length = end - at;
		if (length > MESH_DECISIONS_LINE_MAX || memchr(text + at, '\0', length)) {
			failed = wrong(name, number, "a line is text of at most %d characters", MESH_DECISIONS_LINE_MAX);
			break;
		}
		Line line;
		memcpy(line.text, text + at, length);
		line.text[length] = '\0';
		at = end + 1;
		while (length > 0 && (line.text[length - 1] == '\r' || line.text[length - 1] == ' ' || line.text[length - 1] == '\t')) {
			line.text[--length] = '\0';
		}
		char *copy = (char *)malloc(length + 1);
		if (!copy) {
			out_of_memory();
		}
		memcpy(copy, line.text, length + 1);
		const char *why = tokens_read(&line);
		if (why) {
			failed = wrong(name, number, "the line %s", why);
		} else if (!first && line.count > 0) {
			first = 1;
			if (strcmp(copy, MESH_DECISIONS_FIRST) != 0) {
				failed = wrong(name, number, "a model's decisions start with the line '" MESH_DECISIONS_FIRST "'");
			}
		} else if (line.count > 0) {
			const Kind *kind = kind_of_line(&line);
			if (!kind) {
				failed = wrong(name, number, "'%.40s' is not a decision", line.tokens[0].s);
			} else {
				out->items = (MeshDecision *)room(out->items, &out->cap, out->count, sizeof(*out->items));
				out->items[out->count].line = number;
				out->items[out->count++].text = copy;
				copy = NULL;
			}
		}
		free(copy);
	}
	if (!failed && !first) {
		failed = wrong(name, number > 0 ? number : 1, "a model's decisions start with the line '" MESH_DECISIONS_FIRST "'");
	}
	// Each one read whole, against a model with nothing in it.
	MeshDoc empty;
	mesh_doc_init(&empty, 1, 0);
	for (int i = 0; !failed && i < out->count; i++) {
		State s;
		Line line;
		char why[sizeof(out->items->why)];
		const Kind *kind;
		MeshDecisions none;
		memset(&none, 0, sizeof(none));
		state_init(&s, &none, &empty);
		int came = line_apply(&s, &line, out->items[i].text, out->items[i].line, why, &kind);
		free(s.set);
		free(none.points);
		if (came < 0) {
			failed = wrong(name, out->items[i].line, "it is written '%s'", kind->form);
		}
	}
	mesh_doc_free(&empty);
	if (failed) {
		mesh_decisions_free(out);
	}
	return failed;
}

int
mesh_decisions_read(const char *path, MeshDecisions *out)
{
	memset(out, 0, sizeof(*out));
	out->warp = -1.0;
	FILE *f = fopen(path, "rb");
	if (!f) {
		return -1;
	}
	char *text = NULL;
	size_t size = 0, cap = 0, n;
	do {
		if (size == cap) {
			cap = cap > 0 ? cap * 2 : 65536;
			char *more = (char *)realloc(text, cap);
			if (!more) {
				out_of_memory();
			}
			text = more;
		}
		n = fread(text + size, 1, cap - size, f);
		size += n;
	} while (n > 0 && size <= FILE_MAX_BYTES);
	int failed = ferror(f) || size > FILE_MAX_BYTES;
	fclose(f);
	if (failed) {
		fprintf(stderr, "satasset: %s: can't be read, or is over %d bytes\n", path, FILE_MAX_BYTES);
	} else {
		failed = mesh_decisions_parse(path, text, size, out);
	}
	free(text);
	return failed;
}

void
mesh_decisions_free(MeshDecisions *decisions)
{
	for (int i = 0; i < decisions->count; i++) {
		free(decisions->items[i].text);
	}
	free(decisions->items);
	free(decisions->points);
	free(decisions->places);
	memset(decisions, 0, sizeof(*decisions));
	decisions->warp = -1.0;
}

void
mesh_decisions_apply(MeshDecisions *decisions, MeshDoc *doc)
{
	State s;
	Line line;
	const Kind *kind;
	decisions->point_count = 0;
	decisions->unfit = 0;
	decisions->warp = -1.0;
	state_init(&s, decisions, doc);
	for (int i = 0; i < decisions->count; i++) {
		MeshDecision *item = &decisions->items[i];
		item->why[0] = '\0';
		item->fits = line_apply(&s, &line, item->text, item->line, item->why, &kind) == 0;
		decisions->unfit += !item->fits;
	}
	free(decisions->places);
	decisions->places = s.set;
	decisions->place_count = doc->v_count;
}

int
mesh_decisions_which(const MeshDoc *doc, int vertex)
{
	double same2 = same2_of(box_of(doc));
	int all, which;
	(void)group_find(doc, vertex, 1, -1, same2, &all);
	(void)group_find(doc, vertex, 0, vertex, same2, &which);
	return all > 1 ? which : 0;
}
