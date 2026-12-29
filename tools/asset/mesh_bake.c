/**
 *    Name:         mesh_bake.c
 *    Description:  A character of a face's own, drawn from the picture its triangles map (#699).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The VDP1 puts a whole character on a face's four corners, its upper left at A, upper right at B, lower right at C and
 *    lower left at D (ST-013-R3 7.6, p. 124), so the dot at (s, t), each 0 to 1, comes out at the bilinear point of the
 *    corners. A model's triangles map the picture any way they like. So the character is made backwards: for each of its
 *    dots, the place of the face it comes out at, and the dot of the picture the model has there.
 *      - The place is the bilinear point. On two triangles that are not in one plane it is on neither: the nearest point of
 *        the nearest one is taken, the first of the two when they are as near.
 *      - The picture's dot there is by the triangle's own mapping, linear between its corners.
 *      - Each dot is the mean of MESH_BAKE_SAMPLES by MESH_BAKE_SAMPLES places in it, a channel, since a character is often of
 *        fewer dots than the picture has there. It is transparent when more than half of them are, and the mean is of the rest.
 *    A triangle has D at C. The character's rows get shorter toward it, and the dots are taken where they come out, so nothing
 *    is squashed: only the rows near C have more dots than are seen.
 *    An animated model's character is drawn from its first frame.
 *
 *    The size. Across, the longer of AB and DC, and down, the longer of BC and AD, each in the picture's dots by the triangle
 *    the edge is of, so no detail is lost; with a density, at most its length in the model's units by that many dots. A
 *    character's width is a multiple of 8 (CMDSIZE), so which edge goes across matters: of a quad's two ways and a
 *    triangle's three, the one that takes the fewest dots with its width rounded up, which is where the rounding wastes least.
 *    A side over what CMDSIZE holds is cut to it, and a way that cuts less goes first.
 */

#include <math.h>
#include <string.h>

#include "mesh_bake.h"
#include "mesh_doc.h"
#include "pixel.h"

// The same doubles on every platform, as model.c.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

#define MESH_BAKE_SAMPLES 2
// How much of a dot a length may pass a whole number by before it takes one more: the coordinates come as floats.
#define MESH_BAKE_SLACK (1.0 / 64.0)
#define MESH_BAKE_CHANNELS 3
#define MESH_BAKE_CHANNEL_BITS 5
#define MESH_BAKE_CHANNEL_MASK 31

static double
dot3(const double *a, const double *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// The length of the edge from corner k to the next in the picture's dots, by the triangle that has it; 0 when it is none's.
static double
edge_dots(const MeshBakeFace *face, int k)
{
	int next = (k + 1) % MESH_OPT_CORNERS;
	// A triangle's D is its C.
	if (face->half_count == 1) {
		if (k == 2) {
			return 0.0;
		}
		k = k == 3 ? 2 : k;
	}
	for (int h = 0; h < face->half_count; h++) {
		int from = -1, to = -1;
		for (int i = 0; i < MESH_BAKE_HALF; i++) {
			from = face->halves[h][i] == k ? i : from;
			to = face->halves[h][i] == next ? i : to;
		}
		if (from >= 0 && to >= 0) {
			double x = face->dots[h][to][0] - face->dots[h][from][0];
			double y = face->dots[h][to][1] - face->dots[h][from][1];
			return sqrt(x * x + y * y);
		}
	}
	return 0.0;
}

// A side of the character: the longer of two edges.
static double
side_dots(const MeshBakeFace *face, double density, int k)
{
	int other = (k + 2) % MESH_OPT_CORNERS;
	double a = edge_dots(face, k), b = edge_dots(face, other);
	double dots = a > b ? a : b;
	if (density > 0.0) {
		double units = face->lengths[k] > face->lengths[other] ? face->lengths[k] : face->lengths[other];
		dots = units * density < dots ? units * density : dots;
	}
	dots = ceil(dots - MESH_BAKE_SLACK);
	return dots > 1.0 ? dots : 1.0;
}

void
mesh_bake_turn(MeshBakeFace *face, int turn)
{
	// A triangle's corners go round among three, and D stays at C.
	int corners = face->half_count == 1 ? MESH_BAKE_HALF : MESH_OPT_CORNERS;
	MeshBakeFace old = *face;
	for (int k = 0; k < corners; k++) {
		memcpy(face->corners[k], old.corners[(k + turn) % corners], sizeof(face->corners[k]));
	}
	for (int h = 0; h < face->half_count; h++) {
		for (int i = 0; i < MESH_BAKE_HALF; i++) {
			face->halves[h][i] = (old.halves[h][i] + corners - turn) % corners;
		}
	}
	if (corners == MESH_BAKE_HALF) {
		// Its edges: A B, B C and C A, which is from D.
		static const int edges[MESH_BAKE_HALF] = { 0, 1, 3 };
		memcpy(face->corners[3], face->corners[2], sizeof(face->corners[3]));
		for (int k = 0; k < corners; k++) {
			face->lengths[edges[k]] = old.lengths[edges[(k + turn) % corners]];
		}
	} else {
		for (int k = 0; k < corners; k++) {
			face->lengths[k] = old.lengths[(k + turn) % corners];
		}
	}
}

void
mesh_bake_size(const MeshBakeFace *face, double density, int *turn, int *w, int *h)
{
	int turns = face->half_count == 1 ? MESH_BAKE_HALF : 2;
	double best = 0.0, best_cut = 0.0;
	for (int i = 0; i < turns; i++) {
		MeshBakeFace turned = *face;
		mesh_bake_turn(&turned, i);
		double across = side_dots(&turned, density, 0), down = side_dots(&turned, density, 1);
		double width = ceil(across / MESH_CHAR_WIDTH_STEP) * MESH_CHAR_WIDTH_STEP, height = down;
		double cut = 1.0;
		if (width > MESH_CHAR_WIDTH_MAX) {
			cut *= width / MESH_CHAR_WIDTH_MAX;
			width = MESH_CHAR_WIDTH_MAX;
		}
		if (height > MESH_CHAR_HEIGHT_MAX) {
			cut *= height / MESH_CHAR_HEIGHT_MAX;
			height = MESH_CHAR_HEIGHT_MAX;
		}
		if (i == 0 || cut < best_cut || (cut == best_cut && width * height < best)) {
			best = width * height;
			best_cut = cut;
			*turn = i;
			*w = (int)width;
			*h = (int)height;
		}
	}
}

// The point of triangle p nearest to a place, as its corners' weights, and the squared distance to it.
static double
nearest(const double p[MESH_BAKE_HALF][3], const double *place, double *weights)
{
	double u[3], v[3], e[3];
	for (int i = 0; i < 3; i++) {
		u[i] = p[1][i] - p[0][i];
		v[i] = p[2][i] - p[0][i];
		e[i] = place[i] - p[0][i];
	}
	double uu = dot3(u, u), uv = dot3(u, v), vv = dot3(v, v), eu = dot3(e, u), ev = dot3(e, v);
	double det = uu * vv - uv * uv;
	int inside = 0;
	if (det > 0.0) {
		double s = (eu * vv - ev * uv) / det, t = (ev * uu - eu * uv) / det;
		if (s >= 0.0 && t >= 0.0 && s + t <= 1.0) {
			weights[0] = 1.0 - s - t;
			weights[1] = s;
			weights[2] = t;
			inside = 1;
		}
	}
	// Outside it: the nearest of its edges.
	double least = 0.0;
	for (int k = 0; !inside && k < MESH_BAKE_HALF; k++) {
		const double *a = p[k], *b = p[(k + 1) % MESH_BAKE_HALF];
		double along = 0.0, whole = 0.0;
		for (int i = 0; i < 3; i++) {
			along += (place[i] - a[i]) * (b[i] - a[i]);
			whole += (b[i] - a[i]) * (b[i] - a[i]);
		}
		double at = whole > 0.0 ? along / whole : 0.0;
		at = at < 0.0 ? 0.0 : at > 1.0 ? 1.0 : at;
		double far = 0.0;
		for (int i = 0; i < 3; i++) {
			double off = a[i] + at * (b[i] - a[i]) - place[i];
			far += off * off;
		}
		if (k == 0 || far < least) {
			least = far;
			weights[k] = 1.0 - at;
			weights[(k + 1) % MESH_BAKE_HALF] = at;
			weights[(k + 2) % MESH_BAKE_HALF] = 0.0;
		}
	}
	double far = 0.0;
	for (int i = 0; i < 3; i++) {
		double off = weights[0] * p[0][i] + weights[1] * p[1][i] + weights[2] * p[2][i] - place[i];
		far += off * off;
	}
	return far;
}

// The picture's word at place (s, t) of the character.
static uint16_t
word_at(const MeshBakeFace *face, const double p[2][MESH_BAKE_HALF][3], const uint16_t *words, int picture_w, int picture_h,
	double s, double t)
{
	double place[3];
	for (int i = 0; i < 3; i++) {
		double top = face->corners[0][i] + s * (face->corners[1][i] - face->corners[0][i]);
		double bottom = face->corners[3][i] + s * (face->corners[2][i] - face->corners[3][i]);
		place[i] = top + t * (bottom - top);
	}
	double weights[MESH_BAKE_HALF];
	double far = nearest(p[0], place, weights);
	int half = 0;
	if (face->half_count > 1) {
		double other[MESH_BAKE_HALF];
		if (nearest(p[1], place, other) < far) {
			memcpy(weights, other, sizeof(weights));
			half = 1;
		}
	}
	int at[2];
	const int most[2] = { picture_w - 1, picture_h - 1 };
	for (int c = 0; c < 2; c++) {
		double dot = 0.0;
		for (int i = 0; i < MESH_BAKE_HALF; i++) {
			dot += weights[i] * face->dots[half][i][c];
		}
		at[c] = (int)floor(dot);
		at[c] = at[c] < 0 ? 0 : at[c] > most[c] ? most[c] : at[c];
	}
	return words[(size_t)at[1] * (size_t)picture_w + (size_t)at[0]];
}

void
mesh_bake_dots(const MeshBakeFace *face, const uint16_t *words, int picture_w, int picture_h, int w, int h, uint16_t *out)
{
	double p[2][MESH_BAKE_HALF][3];
	for (int i = 0; i < face->half_count; i++) {
		for (int k = 0; k < MESH_BAKE_HALF; k++) {
			memcpy(p[i][k], face->corners[face->halves[i][k]], sizeof(p[i][k]));
		}
	}
	for (int d = 0; d < w * h; d++) {
		int sum[MESH_BAKE_CHANNELS] = { 0, 0, 0 };
		int drawn = 0;
		for (int i = 0; i < MESH_BAKE_SAMPLES * MESH_BAKE_SAMPLES; i++) {
			double s = (d % w + (i % MESH_BAKE_SAMPLES + 0.5) / MESH_BAKE_SAMPLES) / w;
			double t = (d / w + (i / MESH_BAKE_SAMPLES + 0.5) / MESH_BAKE_SAMPLES) / h;
			uint16_t word = word_at(face, (const double (*)[MESH_BAKE_HALF][3])p, words, picture_w, picture_h, s, t);
			if ((word & RGB1555_ALPHA) == 0) {
				continue;
			}
			drawn++;
			for (int c = 0; c < MESH_BAKE_CHANNELS; c++) {
				sum[c] += word >> (c * MESH_BAKE_CHANNEL_BITS) & MESH_BAKE_CHANNEL_MASK;
			}
		}
		out[d] = RGB1555_TRANS;
		if (drawn * 2 >= MESH_BAKE_SAMPLES * MESH_BAKE_SAMPLES) {
			out[d] = RGB1555_ALPHA;
			for (int c = 0; c < MESH_BAKE_CHANNELS; c++) {
				out[d] |= (uint16_t)((sum[c] * 2 + drawn) / (drawn * 2) << (c * MESH_BAKE_CHANNEL_BITS));
			}
		}
	}
}
