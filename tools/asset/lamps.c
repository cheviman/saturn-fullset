/**
 *    Name:         lamps.c
 *    Description:  A model's light from a list of lamps, with the shadows of its own faces (#957): satasset mesh --lamps
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: groups, #1010)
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

void
lamps_light(const Lamps *lamps, const LampWall *walls, int wall_count, int face, const double *at,
	const double *centre, const double *normal, int without, double *out)
{
	double from[3];
	for (int k = 0; k < 3; k++) {
		from[k] = at[k] + (centre[k] - at[k]) * LAMP_INSIDE;
		out[k] = lamps->ambient[k];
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
}
