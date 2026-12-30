/**
 *    Name:         lamps.c
 *    Description:  A model's light from a list of lamps, with the shadows of its own faces (#957): satasset mesh --lamps
 *    Version:      0.3.0
 *    Created:      24-12-2026
 *    Modified:     30-12-2026 (0.3.0: --occlusion, the ambient darkened where the model stands round a corner, #1247)
 *    Author:       Sebastian Toyos
 *
 *    The file, one statement a line, "#" to the end of the line a comment, the places in the model's own units:
 *      ambient r g b           the light everywhere, once; none when not given.
 *      lamp x y z r g b reach [group]
 *                              a lamp, its colour, 1 the material's colour as it is where its light falls straight and
 *                              near, and how far it reaches. A colour may pass 1: a lamp that is brighter near.
 *                              Lamps that name one group, a C name, change together while the program runs (model.c says
 *                              how, #1010).
 *
 *    The light on a corner is the ambient plus each lamp's colour by cos a (1 - d^2 / reach^2)^2, d how far the lamp is and
 *    a the angle between the corner's normal and the way to it: 0 from a right angle on, and at the reach, where it comes
 *    down without a step. A lamp a face of the model stands before gives nothing. The sum is kept to 1: a VDP1 character is
 *    drawn as it is at most.
 *    The falloff is this tool's choice: a lamp's own, 1 / d^2, never ends, so no reach would be right for it.
 *
 *    The way to the lamp starts LAMP_INSIDE of the way from the corner to its face's centre: on the corner itself, where a
 *    wall stands on a floor, the wall would be neither before the lamp nor beside it. A face the start is on, nearer than
 *    LAMP_TOUCH, casts nothing there, and neither does the corner's own. Both sides of a face cast: a wall seen from one
 *    side only still stops a lamp.
 *
 *    With --occlusion (#1247) the ambient on a corner is also times the part of the half sphere over it, by its normal, that
 *    no face of the model takes up within that distance. The half sphere is looked at along the directions of a
 *    LAMP_GRID by LAMP_GRID grid of the disc under it, each point of the disc lifted straight up to the sphere: so a
 *    direction weighs as much as the light that comes along it falls on the face, the cosine of its angle with the normal.
 *    A direction behind the face's own plane, which a smooth normal that leans off its face has, goes into the model and
 *    is not counted. The rays start where the lamps' do. The answer is a count over a count, and the arithmetic is + - * /
 *    and sqrt, which IEEE 754 rounds the same everywhere: no library's sine, and no sum whose order could matter.
 */

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lamps.h"

// The same doubles on every platform, as model.c.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

#define LAMP_INSIDE (1.0 / 64.0)
// Less than a step of the points' fix16, 1/65536.
#define LAMP_TOUCH (1.0 / 1048576.0)
// Sanity bounds of this tool: a line's characters, a number, and the lamps of a list.
#define LAMP_LINE_MAX 1024
#define LAMP_NUMBER_MAX 1e9
#define LAMPS_MAX 4096
#define LAMP_NUMBERS 7
#define LAMP_AMBIENT_NUMBERS 3
// The grid's side, a choice: 812 directions of its 1024 points are on the disc, a step of the open part under 1/800,
// finer than a colour's 1/255.
#define LAMP_GRID 32
#define LAMP_BLANKS " \t\r\n"

static int
lamps_fail(const char *path, int line, const char *why)
{
	fprintf(stderr, "satasset: %s:%d: %s\n", path, line, why);
	return 1;
}

// The number of a group by its name, a new one's when no lamp named it before. LAMP_NO_GROUP and the reason in why when
// it can't be one.
static int
lamps_group(Lamps *lamps, const char *name, const char **why)
{
	size_t length = strlen(name);
	int good = length < LAMP_GROUP_NAME && !isdigit((unsigned char)name[0]);
	for (size_t i = 0; i < length; i++) {
		good = good && (isalnum((unsigned char)name[i]) || name[i] == '_') && (unsigned char)name[i] < 0x80;
	}
	if (!good) {
		*why = "a group is a C name of 24 characters or fewer";
		return LAMP_NO_GROUP;
	}
	for (int g = 0; g < lamps->group_count; g++) {
		if (strcmp(lamps->groups[g], name) == 0) {
			return g;
		}
		// The header's macros are the names in capitals.
		size_t same = 0;
		while (same < length && toupper((unsigned char)name[same]) == toupper((unsigned char)lamps->groups[g][same])) {
			same++;
		}
		if (same == length && lamps->groups[g][length] == '\0') {
			*why = "two groups' names differ in capitals alone";
			return LAMP_NO_GROUP;
		}
	}
	if (lamps->group_count == LAMP_GROUPS_MAX) {
		*why = "more groups than a list takes";
		return LAMP_NO_GROUP;
	}
	memcpy(lamps->groups[lamps->group_count], name, length + 1);
	return lamps->group_count++;
}

// One line of the list, without its comment.
static int
lamps_line(Lamps *lamps, const char *path, int line, char *text, int *ambient)
{
	char *word = strtok(text, LAMP_BLANKS);
	if (!word) {
		return 0;
	}
	int lamp = strcmp(word, "lamp") == 0;
	if (!lamp && strcmp(word, "ambient") != 0) {
		return lamps_fail(path, line, "neither ambient nor lamp");
	}
	double numbers[LAMP_NUMBERS] = { 0.0 };
	int count = 0;
	int group = LAMP_NO_GROUP;
	for (char *s = strtok(NULL, LAMP_BLANKS); s; s = strtok(NULL, LAMP_BLANKS)) {
		if (lamp && count == LAMP_NUMBERS) {
			const char *why = group == LAMP_NO_GROUP ? NULL : "a lamp is in one group at most";
			group = why ? group : lamps_group(lamps, s, &why);
			if (why) {
				return lamps_fail(path, line, why);
			}
			continue;
		}
		char *end;
		double v = strtod(s, &end);
		if (*end != '\0' || !(fabs(v) <= LAMP_NUMBER_MAX)) {
			return lamps_fail(path, line, "not a number");
		}
		if (count < LAMP_NUMBERS) {
			numbers[count] = v;
		}
		count++;
	}
	if (count != (lamp ? LAMP_NUMBERS : LAMP_AMBIENT_NUMBERS)) {
		return lamps_fail(path, line, lamp ? "a lamp is x y z r g b reach, and a group if it has one" : "ambient is r g b");
	}
	const double *color = lamp ? &numbers[3] : numbers;
	if (color[0] < 0.0 || color[1] < 0.0 || color[2] < 0.0) {
		return lamps_fail(path, line, "a colour's channel is 0 or more");
	}
	if (!lamp) {
		memcpy(lamps->ambient, numbers, sizeof(lamps->ambient));
		return (*ambient)++ ? lamps_fail(path, line, "ambient is given once") : 0;
	}
	if (!(numbers[6] > 0.0)) {
		return lamps_fail(path, line, "a lamp's reach is more than 0");
	}
	if (lamps->count == LAMPS_MAX) {
		return lamps_fail(path, line, "more lamps than a list takes");
	}
	Lamp *item = &lamps->items[lamps->count++];
	memcpy(item->at, numbers, sizeof(item->at));
	memcpy(item->color, color, sizeof(item->color));
	item->reach = numbers[6];
	item->group = group;
	return 0;
}

int
lamps_read(const char *path, Lamps *lamps)
{
	memset(lamps, 0, sizeof(*lamps));
	lamps->items = (Lamp *)calloc(LAMPS_MAX, sizeof(Lamp));
	FILE *f = lamps->items ? fopen(path, "rb") : NULL;
	if (!f) {
		fprintf(stderr, "satasset: %s: %s\n", path, strerror(errno));
		return 1;
	}
	char text[LAMP_LINE_MAX];
	int ambient = 0;
	int failed = 0;
	for (int line = 1; !failed && fgets(text, sizeof(text), f); line++) {
		if (strlen(text) == sizeof(text) - 1 && text[sizeof(text) - 2] != '\n') {
			failed = lamps_fail(path, line, "a line too long");
			break;
		}
		text[strcspn(text, "#")] = '\0';
		failed = lamps_line(lamps, path, line, text, &ambient);
	}
	fclose(f);
	if (!failed && !ambient && lamps->count == 0) {
		fprintf(stderr, "satasset: %s: neither a lamp nor ambient: the model would be black\n", path);
		failed = 1;
	}
	return failed;
}

void
lamps_free(Lamps *lamps)
{
	free(lamps->items);
	memset(lamps, 0, sizeof(*lamps));
}

static void
minus(const double *a, const double *b, double *out)
{
	for (int k = 0; k < 3; k++) {
		out[k] = a[k] - b[k];
	}
}

static void
cross(const double *a, const double *b, double *out)
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

static double
dot(const double *a, const double *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Whether the wall is across the way from from to to. Its edges are of it, so none passes between two faces that share one.
static int
wall_stops(const LampWall *wall, const double *from, const double *to)
{
	double u[3], v[3], n[3], a[3], b[3];
	minus(wall->corners[1], wall->corners[0], u);
	minus(wall->corners[2], wall->corners[0], v);
	cross(u, v, n);
	double area = sqrt(dot(n, n));
	if (!(area > 0.0)) {
		return 0;
	}
	minus(from, wall->corners[0], a);
	minus(to, wall->corners[0], b);
	double start = dot(a, n) / area;
	double end = dot(b, n) / area;
	if (fabs(start) <= LAMP_TOUCH || fabs(end) <= LAMP_TOUCH || (start > 0.0) == (end > 0.0)) {
		return 0;
	}
	double at[3];
	for (int k = 0; k < 3; k++) {
		at[k] = from[k] + (to[k] - from[k]) * (start / (start - end));
	}
	for (int e = 0; e < 3; e++) {
		double edge[3], out[3], side[3];
		minus(wall->corners[(e + 1) % 3], wall->corners[e], edge);
		minus(at, wall->corners[e], out);
		cross(edge, out, side);
		// How far inside the edge it is, by the edge's length.
		if (dot(side, n) / area < -LAMP_TOUCH * sqrt(dot(edge, edge))) {
			return 0;
		}
	}
	return 1;
}

// How far, squared, the box round a wall is from a place.
static double
wall_far2(const LampWall *wall, const double *from)
{
	double far2 = 0.0;
	for (int k = 0; k < 3; k++) {
		double least = wall->corners[0][k];
		double most = least;
		for (int c = 1; c < 3; c++) {
			least = wall->corners[c][k] < least ? wall->corners[c][k] : least;
			most = wall->corners[c][k] > most ? wall->corners[c][k] : most;
		}
		double out = from[k] < least ? least - from[k] : from[k] > most ? from[k] - most : 0.0;
		far2 += out * out;
	}
	return far2;
}

// The part of the half sphere over normal that no wall takes up within distance of from, 0 to 1, into open. 0, or 1 when
// there is no memory.
static int
open_part(const LampWall *walls, int wall_count, int face, double distance, const double *from, const double *normal,
	const double *flat, double *open)
{
	*open = 1.0;
	// Two ways across the normal, from the axis it leans on least.
	int least = fabs(normal[1]) < fabs(normal[0]) ? 1 : 0;
	least = fabs(normal[2]) < fabs(normal[least]) ? 2 : least;
	double axis[3] = { 0.0, 0.0, 0.0 };
	axis[least] = 1.0;
	double side[3], other[3];
	cross(normal, axis, side);
	double length = sqrt(dot(side, side));
	if (!(length > 0.0)) {
		return 0;
	}
	for (int k = 0; k < 3; k++) {
		side[k] /= length;
	}
	cross(normal, side, other);
	// The face's plane, turned to the side the normal looks.
	double turn = dot(flat, normal) < 0.0 ? -1.0 : 1.0;
	// The walls a ray could reach, once for all of them.
	int *near = (int *)malloc(((size_t)wall_count + 1) * sizeof(int));
	if (!near) {
		return 1;
	}
	int near_count = 0;
	for (int w = 0; w < wall_count; w++) {
		if (walls[w].face != face && wall_far2(&walls[w], from) <= distance * distance) {
			near[near_count++] = w;
		}
	}
	int looked = 0;
	int stopped = 0;
	for (int i = 0; near_count > 0 && i < LAMP_GRID; i++) {
		for (int j = 0; j < LAMP_GRID; j++) {
			double x = (double)(2 * i + 1 - LAMP_GRID) / LAMP_GRID;
			double y = (double)(2 * j + 1 - LAMP_GRID) / LAMP_GRID;
			double r2 = x * x + y * y;
			if (!(r2 < 1.0)) {
				continue;
			}
			double z = sqrt(1.0 - r2);
			double way[3], to[3];
			for (int k = 0; k < 3; k++) {
				way[k] = side[k] * x + other[k] * y + normal[k] * z;
				to[k] = from[k] + way[k] * distance;
			}
			if (!(dot(way, flat) * turn > 0.0)) {
				continue;
			}
			looked++;
			int hit = 0;
			for (int w = 0; !hit && w < near_count; w++) {
				hit = wall_stops(&walls[near[w]], from, to);
			}
			stopped += hit;
		}
	}
	free(near);
	if (looked > 0) {
		*open = (double)(looked - stopped) / looked;
	}
	return 0;
}

int
lamps_light(const Lamps *lamps, const LampWall *walls, int wall_count, int face, const double *at,
	const double *centre, const double *normal, const double *flat, int without, double *out)
{
	double from[3];
	for (int k = 0; k < 3; k++) {
		from[k] = at[k] + (centre[k] - at[k]) * LAMP_INSIDE;
		out[k] = lamps->ambient[k];
	}
	if (lamps->occlude > 0.0) {
		double open;
		if (open_part(walls, wall_count, face, lamps->occlude, from, normal, flat, &open)) {
			return 1;
		}
		for (int k = 0; k < 3; k++) {
			out[k] *= open;
		}
	}
	for (int i = 0; i < lamps->count; i++) {
		const Lamp *lamp = &lamps->items[i];
		if (without != LAMP_NO_GROUP && lamp->group == without) {
			continue;
		}
		double way[3];
		minus(lamp->at, at, way);
		double far2 = dot(way, way);
		double cosine = dot(way, normal);
		if (far2 >= lamp->reach * lamp->reach || !(cosine > 0.0)) {
			continue;
		}
		int stopped = 0;
		for (int w = 0; !stopped && w < wall_count; w++) {
			stopped = walls[w].face != face && wall_stops(&walls[w], from, lamp->at);
		}
		if (stopped) {
			continue;
		}
		double left = 1.0 - far2 / (lamp->reach * lamp->reach);
		double light = cosine / sqrt(far2) * left * left;
		for (int k = 0; k < 3; k++) {
			out[k] += lamp->color[k] * light;
		}
	}
	for (int k = 0; k < 3; k++) {
		out[k] = out[k] < 1.0 ? out[k] : 1.0;
	}
	return 0;
}
