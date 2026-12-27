/**
 *    Name:         mesh_sheet.c
 *    Description:  A sheet of pictures of a model (mesh_sheet.h).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    THE CONVERTED MODEL'S DOTS are vdp1_quad.c's, the ones the estimate counts, each with where it is in its character. That
 *    place is worked out along the edges and the lines, as the dots are, and not by the VDP1's own whole steps: a dot of a
 *    character can be its neighbour's.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../frame/framecheck.h"
#include "editor.h"
#include "mesh_sheet.h"
#include "vdp1_quad.h"

#define CORNERS 4
#define CHANNEL_BITS 5
#define CHANNEL_MAX 31
#define COLOR_OPAQUE 0x8000
#define ENTRY_NEUTRAL 16
#define RGBA 4
#define SCALE 2
#define GAP 4
// Behind the pictures and between them, neither of which a model is likely to be all of.
static const uint8_t behind[3] = { 58, 66, 84 };
static const uint8_t between[3] = { 16, 18, 24 };

typedef struct {
	MeshSheet *sheet;
	int column, row;
	const MeshSheetFace *face;
	double *across;       // each dot walked's place across the character, from the first of the two walks
	size_t count, cap;
	int second;
} Walk;

static void *
take(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		// A caller of model_run goes on (editor.h)
		if (editor_escape) {
			longjmp(*editor_escape, 1);
		}
		exit(1);
	}
	return p;
}

static int
sheet_width(const MeshSheet *sheet)
{
	return sheet->columns * (sheet->w + GAP) + GAP;
}

static uint8_t *
sheet_dot(const MeshSheet *sheet, int column, int row, int x, int y)
{
	x -= sheet->x;
	y -= sheet->y;
	if (x < 0 || y < 0 || x >= sheet->w || y >= sheet->h) {
		return NULL;
	}
	size_t left = (size_t)(GAP + column * (sheet->w + GAP) + x);
	size_t top = (size_t)(GAP + row * (sheet->h + GAP) + y);
	return sheet->rgba + (top * (size_t)sheet_width(sheet) + left) * RGBA;
}

static void
dot_put(uint8_t *to, const uint8_t *rgb)
{
	memcpy(to, rgb, 3);
	to[3] = 255;
}

static void
color_put(uint8_t *to, uint16_t color)
{
	uint8_t rgb[3];
	for (int k = 0; k < 3; k++) {
		rgb[k] = (uint8_t)(((color >> (k * CHANNEL_BITS)) & CHANNEL_MAX) * 255 / CHANNEL_MAX);
	}
	dot_put(to, rgb);
}

void
mesh_sheet_new(MeshSheet *sheet, int columns, int rows, int x, int y, int w, int h)
{
	MeshSheet s = { columns, rows, x, y, w, h, NULL };
	size_t dots = (size_t)sheet_width(&s) * (size_t)(rows * (h + GAP) + GAP);
	s.rgba = (uint8_t *)take(dots, RGBA);
	for (size_t i = 0; i < dots; i++) {
		dot_put(s.rgba + i * RGBA, between);
	}
	for (int i = 0; i < columns * rows; i++) {
		for (int d = 0; d < w * h; d++) {
			dot_put(sheet_dot(&s, i % columns, i / columns, x + d % w, y + d / w), behind);
		}
	}
	*sheet = s;
}

// A colour between the corners', each with its share.
static uint16_t
color_between(const uint16_t *colors, const double *shares, int count)
{
	uint16_t out = COLOR_OPAQUE;
	for (int k = 0; k < 3; k++) {
		double sum = 0.0;
		for (int i = 0; i < count; i++) {
			sum += shares[i] * (double)((colors[i] >> (k * CHANNEL_BITS)) & CHANNEL_MAX);
		}
		int channel = (int)floor(sum + 0.5);
		channel = channel < 0 ? 0 : channel > CHANNEL_MAX ? CHANNEL_MAX : channel;
		out |= (uint16_t)(channel << (k * CHANNEL_BITS));
	}
	return out;
}

static uint16_t
picture_word(const MeshSheetFace *face, double u, double v)
{
	int x = (int)floor(u), y = (int)floor(v);
	x = x < 0 ? 0 : x >= face->w ? face->w - 1 : x;
	y = y < 0 ? 0 : y >= face->h ? face->h - 1 : y;
	return face->words[(size_t)y * (size_t)face->w + (size_t)x];
}

// One channel over the white, for a picture that carries light.
static uint16_t
color_times(uint16_t color, uint16_t light)
{
	uint16_t out = COLOR_OPAQUE;
	for (int k = 0; k < 3; k++) {
		int channel = ((color >> (k * CHANNEL_BITS)) & CHANNEL_MAX) * ((light >> (k * CHANNEL_BITS)) & CHANNEL_MAX);
		out |= (uint16_t)((channel + MESH_SHEET_WHITE / 2) / MESH_SHEET_WHITE << (k * CHANNEL_BITS));
	}
	return out;
}

static void
triangle_exact(const MeshSheet *sheet, int column, int row, const MeshSheetFace *face, const int *of, double *nearest)
{
	const double *a = face->corners[of[0]], *b = face->corners[of[1]], *c = face->corners[of[2]];
	double area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
	// Behind the eye there is nothing to see: --view refuses a place with a corner of the converted model there
	if (area == 0.0 || a[2] <= 0.0 || b[2] <= 0.0 || c[2] <= 0.0) {
		return;
	}
	for (int y = sheet->y; y < sheet->y + sheet->h; y++) {
		for (int x = sheet->x; x < sheet->x + sheet->w; x++) {
			double px = x + 0.5, py = y + 0.5, on[3];
			on[1] = ((px - a[0]) * (c[1] - a[1]) - (py - a[1]) * (c[0] - a[0])) / area;
			on[2] = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) / area;
			on[0] = 1.0 - on[1] - on[2];
			if (on[0] < 0.0 || on[1] < 0.0 || on[2] < 0.0) {
				continue;
			}
			// One over the distance goes evenly over the screen, and so does what is on the face times it
			double near = on[0] / a[2] + on[1] / b[2] + on[2] / c[2];
			double *before = &nearest[(size_t)(y - sheet->y) * (size_t)sheet->w + (size_t)(x - sheet->x)];
			if (near <= *before) {
				continue;
			}
			double shares[3] = { on[0] / a[2] / near, on[1] / b[2] / near, on[2] / c[2] / near };
			uint16_t colors[3] = { face->colors[of[0]], face->colors[of[1]], face->colors[of[2]] };
			uint16_t color = color_between(colors, shares, 3);
			if (face->words) {
				double u = 0.0, v = 0.0;
				for (int i = 0; i < 3; i++) {
					u += shares[i] * face->coords[of[i]][0];
					v += shares[i] * face->coords[of[i]][1];
				}
				uint16_t word = picture_word(face, u, v);
				if ((word & COLOR_OPAQUE) == 0) {
					continue;
				}
				color = face->lit ? color_times(word, color) : word;
			}
			*before = near;
			color_put(sheet_dot(sheet, column, row, x, y), color);
		}
	}
}

void
mesh_sheet_exact(MeshSheet *sheet, int column, int row, const MeshSheetFace *faces, int count)
{
	static const int halves[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
	double *nearest = (double *)take((size_t)sheet->w * (size_t)sheet->h, sizeof(double));
	for (int f = 0; f < count; f++) {
		for (int t = 0; t < faces[f].count - 2; t++) {
			triangle_exact(sheet, column, row, &faces[f], halves[t], nearest);
		}
	}
	free(nearest);
}

// The walk gives a dot one number between the corners', so a face is walked twice: across its character, and down it.
static void
dot_walked(void *context, int x, int y, double at)
{
	Walk *walk = (Walk *)context;
	if (!walk->second) {
		if (walk->count == walk->cap) {
			walk->cap = walk->cap ? walk->cap * 2 : 4096;
			double *more = (double *)take(walk->cap, sizeof(double));
			memcpy(more, walk->across, walk->count * sizeof(double));
			free(walk->across);
			walk->across = more;
		}
		walk->across[walk->count++] = at;
		return;
	}
	const MeshSheetFace *face = walk->face;
	double u = walk->across[walk->count++], v = at;
	uint8_t *to = sheet_dot(walk->sheet, walk->column, walk->row, x, y);
	if (!to) {
		return;
	}
	double shares[CORNERS] = { (1.0 - u) * (1.0 - v), u * (1.0 - v), u * v, (1.0 - u) * v };
	uint16_t color = face->colors[0];
	if (face->words) {
		double place[2] = { 0.0, 0.0 };
		for (int k = 0; k < CORNERS; k++) {
			place[0] += shares[k] * face->coords[k][0];
			place[1] += shares[k] * face->coords[k][1];
		}
		color = picture_word(face, place[0], place[1]);
		if ((color & COLOR_OPAQUE) == 0) {
			return;
		}
	}
	if (face->gouraud) {
		uint16_t entry = color_between(face->entries, shares, CORNERS), out = COLOR_OPAQUE;
		for (int k = 0; k < 3; k++) {
			int channel = ((color >> (k * CHANNEL_BITS)) & CHANNEL_MAX) + ((entry >> (k * CHANNEL_BITS)) & CHANNEL_MAX) - ENTRY_NEUTRAL;
			channel = channel < 0 ? 0 : channel > CHANNEL_MAX ? CHANNEL_MAX : channel;
			out |= (uint16_t)(channel << (k * CHANNEL_BITS));
		}
		color = out;
	}
	color_put(to, color);
}

void
mesh_sheet_drawn(MeshSheet *sheet, int column, int row, const MeshSheetFace *faces, const int *order, int count)
{
	static const double across[CORNERS] = { 0.0, 1.0, 1.0, 0.0 }, down[CORNERS] = { 0.0, 0.0, 1.0, 1.0 };
	Walk walk = { sheet, column, row, NULL, NULL, 0, 0, 0 };
	for (int i = 0; i < count; i++) {
		const MeshSheetFace *face = &faces[order[i]];
		int corners[CORNERS][2];
		for (int k = 0; k < CORNERS; k++) {
			corners[k][0] = (int)floor(face->corners[k][0]);
			corners[k][1] = (int)floor(face->corners[k][1]);
		}
		Vdp1QuadWalk none = { 0, 0, 0 };
		walk.face = face;
		for (walk.second = 0; walk.second < 2; walk.second++) {
			walk.count = 0;
			vdp1_quad_walk((const int (*)[2])corners, walk.second ? down : across, 0, 0, 0, dot_walked, &walk, &none);
		}
	}
	free(walk.across);
}

long
mesh_sheet_apart(const MeshSheet *sheet, int row, int column, int other)
{
	long apart = 0;
	for (int d = 0; d < sheet->w * sheet->h; d++) {
		int x = sheet->x + d % sheet->w, y = sheet->y + d / sheet->w;
		apart += memcmp(sheet_dot(sheet, column, row, x, y), sheet_dot(sheet, other, row, x, y), RGBA) != 0;
	}
	return apart;
}

int
mesh_sheet_write(const MeshSheet *sheet, const char *path)
{
	int w = sheet_width(sheet), h = sheet->rows * (sheet->h + GAP) + GAP;
	uint8_t *big = (uint8_t *)take((size_t)w * SCALE * (size_t)h * SCALE, RGBA);
	for (int y = 0; y < h * SCALE; y++) {
		for (int x = 0; x < w * SCALE; x++) {
			memcpy(big + ((size_t)y * (size_t)w * SCALE + (size_t)x) * RGBA,
				sheet->rgba + ((size_t)(y / SCALE) * (size_t)w + (size_t)(x / SCALE)) * RGBA, RGBA);
		}
	}
	int failed = fc_write_png(path, w * SCALE, h * SCALE, big) != 0;
	free(big);
	if (failed) {
		fprintf(stderr, "satasset: cannot write %s\n", path);
	}
	return failed;
}

void
mesh_sheet_free(MeshSheet *sheet)
{
	free(sheet->rgba);
	sheet->rgba = NULL;
}
