/**
 *    Name:         vdp1_quad.c
 *    Description:  The dots the VDP1 walks to draw a quad, and the time it takes (vdp1_quad.h).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The walk is the one the reference emulator's VDP1 draws with (saturn-chevoz, vdp1.cpp): the edges A to D and B to C
 *    dot by dot, as many lines as the longer has dots, and from one to the other a line that puts a dot more at each step to
 *    the side, so that two lines leave no hole between them.
 *
 *    The times are a console's: 113 command lists timed on it from the draw's start to its end (sdk/tests/vdp1_timing.py's
 *    CONSOLE and PARTS_CONSOLE, 06 and 18-12-2026), and the figures that fit them, docs/decisions.md's (#157, #207, #296). They
 *    are for a frame buffer of 16 bits, a part wholly on the screen and one that reads no dot back.
 *    //? Under 8 dots a line and between the lengths measured, 8, 16 and 32, the figure is a straight line's.
 */

#include <stdlib.h>

#include "vdp1_quad.h"

// The most dots of a line: a coordinate goes from -1024 to 1023 (VDP1 User's Manual ST-013-R3 6.7, p. 105).
#define LINE_DOTS_MAX 2048

// In VDP1_QUAD_CYCLEths of a cycle: a table read, a lookup table too; a part besides; a line and a dot of it; and what a line
// under 32 dots takes over that, at 8 dots and at 16.
#define TABLE_TIME 164715
#define POLYGON_TIME 560000
#define SPRITE_TIME 645000
#define LINE_TIME 112500
#define DOT_TIME 12072
#define SHORT_DOTS_8 8
#define SHORT_DOTS_16 16
#define SHORT_DOTS 32
#define POLYGON_SHORT_8_TIME 80600
#define POLYGON_SHORT_16_TIME 49100
#define SPRITE_SHORT_8_TIME 124000
#define SPRITE_SHORT_16_TIME 97000
// A character drawn narrower than it is: each of its dots passed over, each drawn after one of those, and what a line under
// 16 dots takes less, a dot.
#define SHRINK_SKIP_TIME 10152
#define SHRINK_STEP_TIME 20345
#define SHRINK_SHORT_TIME 5209
#define SHRINK_SHORT_DOTS 16
#define GOURAUD_TIME 189000
#define GOURAUD_LINE_TIME 45350

// The dots of a line from one point to another, both in it: their number, and each to out, or to dot with the depth between
// the two ends'. full puts the dot more at each step to the side.
static int
line_walk(const int *from, const int *to, int full, int (*out)[2], Vdp1QuadDot dot, void *context, const double *depths)
{
	int span[2] = { abs(to[0] - from[0]), abs(to[1] - from[1]) };
	int step[2] = { to[0] >= from[0] ? 1 : -1, to[1] >= from[1] ? 1 : -1 };
	int major = span[0] > span[1] ? 0 : 1;
	int minor = 1 - major;
	int at[2] = { from[0], from[1] };
	int count = 0, error = 0;
	for (int i = 0; i <= span[major]; i++) {
		double depth = depths ? depths[0] + (depths[1] - depths[0]) * (span[major] ? (double)i / span[major] : 0.0) : 0.0;
		if (out) {
			out[count][0] = at[0];
			out[count][1] = at[1];
		}
		if (dot) {
			dot(context, at[0], at[1], depth);
		}
		count++;
		error += span[minor];
		int side = i < span[major] && error >= span[major] && span[minor] > 0;
		if (side) {
			error -= span[major];
			if (full) {
				// Of the two dots between this one and the next: beside it across when the line goes the same way on both
				// axes, right and down or left and up, and below or above it when it doesn't.
				int more[2] = { at[0], at[1] };
				more[step[0] == step[1] ? 0 : 1] += step[step[0] == step[1] ? 0 : 1];
				if (dot) {
					dot(context, more[0], more[1], depth);
				}
				count++;
			}
			at[minor] += step[minor];
		}
		at[major] += step[major];
	}
	return count;
}

// Which of a character's m dots dot k of a line of n is (ST-013-R3 Figure 6.5, p. 82), where n is under m.
static int
shrunk_dot(int k, int n, int m)
{
	return ((2 * k + 1) * m) / (2 * n);
}

static int64_t
short_time(int dots, int64_t at8, int64_t at16)
{
	if (dots >= SHORT_DOTS) {
		return 0;
	}
	if (dots >= SHORT_DOTS_16) {
		return at16 * (SHORT_DOTS - dots) / (SHORT_DOTS - SHORT_DOTS_16);
	}
	if (dots <= SHORT_DOTS_8) {
		return at8;
	}
	return at8 + (at16 - at8) * (dots - SHORT_DOTS_8) / (SHORT_DOTS_16 - SHORT_DOTS_8);
}

static int64_t
line_time(int dots, int width, int gouraud)
{
	int64_t time = LINE_TIME + (int64_t)dots * DOT_TIME + (gouraud ? GOURAUD_LINE_TIME : 0);
	if (width == 0) {
		return time + short_time(dots, POLYGON_SHORT_8_TIME, POLYGON_SHORT_16_TIME);
	}
	int64_t more = short_time(dots, SPRITE_SHORT_8_TIME, SPRITE_SHORT_16_TIME);
	int skipped = dots < width ? shrunk_dot(dots - 1, dots, width) + 1 - dots : 0;
	if (skipped > 0) {
		int64_t steps = (int64_t)SHRINK_STEP_TIME * (dots < skipped ? dots : skipped);
		if (dots < SHRINK_SHORT_DOTS) {
			steps -= SHRINK_SHORT_TIME * (SHRINK_SHORT_DOTS - dots);
		}
		int64_t shrink = (int64_t)SHRINK_SKIP_TIME * skipped + (steps > 0 ? steps : 0);
		more = shrink > more ? shrink : more;
	}
	return time + more;
}

void
vdp1_quad_walk(const int (*corners)[2], const double *depths, int width, int lookup, int gouraud, Vdp1QuadDot dot,
	void *context, Vdp1QuadWalk *walk)
{
	// A and D's edge, and B and C's
	static int left[LINE_DOTS_MAX][2], right[LINE_DOTS_MAX][2];
	for (int k = 0; k < 4; k++) {
		for (int j = 0; j < 2; j++) {
			if (corners[k][j] < -LINE_DOTS_MAX / 2 || corners[k][j] >= LINE_DOTS_MAX / 2) {
				return;
			}
		}
	}
	walk->time += TABLE_TIME + (width > 0 ? SPRITE_TIME : POLYGON_TIME) + (lookup ? TABLE_TIME : 0) + (gouraud ? GOURAUD_TIME : 0);
	int lefts = line_walk(corners[0], corners[3], 0, left, NULL, NULL, NULL);
	int rights = line_walk(corners[1], corners[2], 0, right, NULL, NULL, NULL);
	int lines = lefts > rights ? lefts : rights;
	for (int i = 0; i < lines; i++) {
		// The shorter edge goes less than a dot a line.
		int l = lines == lefts ? i : (int)((double)i * ((double)lefts / lines));
		int r = lines == rights ? i : (int)((double)i * ((double)rights / lines));
		double ends[2] = { 0.0, 0.0 };
		if (depths) {
			ends[0] = depths[0] + (depths[3] - depths[0]) * (lefts > 1 ? (double)l / (lefts - 1) : 0.0);
			ends[1] = depths[1] + (depths[2] - depths[1]) * (rights > 1 ? (double)r / (rights - 1) : 0.0);
		}
		int dots = line_walk(left[l], right[r], 1, NULL, dot, context, depths ? ends : NULL);
		walk->time += line_time(dots, width, gouraud);
		walk->dots += dots;
	}
	walk->lines += lines;
}

int64_t
vdp1_table_time(void)
{
	return TABLE_TIME;
}
