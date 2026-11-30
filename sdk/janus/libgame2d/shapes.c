/**
 *    Name:         shapes.c
 *    Description:  libgame2d's shapes (#46): the rectangle, the line and the circle as VDP1 commands.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP1 User's Manual (ST-013-R3).
 */

#include <string.h>

#include "game2d-internal.h"

// The command table's vertices hold -1024 to 1023 (6.7, p. 105).
#define VERTEX_MIN		(-1024)
#define VERTEX_MAX		1023

static int
_min(int a, int b)
{
	return (a < b) ? a : b;
}

static int
_max(int a, int b)
{
	return (a > b) ? a : b;
}

// The polygon of the dots from (left, top) to (right, bottom), both included, cut to the screen; none when nothing
// of it is there. A polygon's edges are drawn with its inside (7.7, p. 126), so its vertices are the box's corner
// dots, and its edges are upright and level: no dot depends on how the VDP1 steps a slanted one.
static void
_box_add(int left, int top, int right, int bottom, Color color)
{
	left = _max(left, 0);
	top = _max(top, 0);
	right = _min(right, SCREEN_LAST_X);
	bottom = _min(bottom, SCREEN_LAST_Y);
	if ((left > right) || (top > bottom)) {
		return;
	}

	draw_list_shape_t shape;

	memset(&shape, 0, sizeof(shape));
	shape.kind = DRAW_LIST_SHAPE_POLYGON;
	shape.points[0].x = (int16_t)left;
	shape.points[0].y = (int16_t)top;
	shape.points[1].x = (int16_t)right;
	shape.points[1].y = (int16_t)top;
	shape.points[2].x = (int16_t)right;
	shape.points[2].y = (int16_t)bottom;
	shape.points[3].x = (int16_t)left;
	shape.points[3].y = (int16_t)bottom;
	shape.color = color;
	draw_list_shape_add(&shape, GAME_DEPTH);
}

void
drawRectangle(int x, int y, int width, int height, Color color)
{
	GAME2D_READY("drawRectangle");
	__game2d_color_check(color);
	assert((width >= 0) && (height >= 0) && "drawRectangle: a negative width or height");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	_box_add(x, y, x + width - 1, y + height - 1, color);
}

void
drawLine(int x0, int y0, int x1, int y1, Color color)
{
	GAME2D_READY("drawLine");
	__game2d_color_check(color);

	x0 -= __game2d.camera.x;
	y0 -= __game2d.camera.y;
	x1 -= __game2d.camera.x;
	y1 -= __game2d.camera.y;

	const int left = _min(x0, x1);
	const int top = _min(y0, y1);
	const int right = _max(x0, x1);
	const int bottom = _max(y0, y1);

	if (!__game2d_visible(left, top, right - left + 1, bottom - top + 1)) {
		return;
	}

	// Cutting a slanted line where the range ends would move its other dots, so it stops the program instead.
	assert((left >= VERTEX_MIN) && (right <= VERTEX_MAX) && (top >= VERTEX_MIN) && (bottom <= VERTEX_MAX) &&
	    "drawLine: an end outside -1024..1023 of the screen");

	draw_list_shape_t shape;

	memset(&shape, 0, sizeof(shape));
	shape.kind = DRAW_LIST_SHAPE_LINE;
	shape.points[0].x = (int16_t)x0;
	shape.points[0].y = (int16_t)y0;
	shape.points[1].x = (int16_t)x1;
	shape.points[1].y = (int16_t)y1;
	shape.color = color;
	draw_list_shape_add(&shape, GAME_DEPTH);
}

void
drawCircle(int x, int y, int radius, Color color)
{
	GAME2D_READY("drawCircle");
	__game2d_color_check(color);
	assert((radius >= 0) && (radius <= GAME_RADIUS_MAX) && "drawCircle: a radius outside 0..GAME_RADIUS_MAX");

	x -= __game2d.camera.x;
	y -= __game2d.camera.y;
	if (!__game2d_visible(x - radius, y - radius, (2 * radius) + 1, (2 * radius) + 1)) {
		return;
	}

	// Row dy from the centre's holds the dots dx with dx^2 + dy^2 <= radius^2 + radius, what a distance under
	// radius + 1/2 is in integers. From the centre's row out, the row's furthest dx, half, only falls: the rows
	// from `from` to the one before dy share it and are one box across the centre, or two, one a side.
	const int limit = (radius * radius) + radius;
	int half = radius;
	int from = 0;

	for (int dy = 1; dy <= radius + 1; dy++) {
		int next = -1;

		if (dy <= radius) {
			for (next = half; (next * next) + (dy * dy) > limit; next--) {
			}
		}
		if (next == half) {
			continue;
		}

		const int to = dy - 1;

		if (from == 0) {
			_box_add(x - half, y - to, x + half, y + to, color);
		} else {
			_box_add(x - half, y - to, x + half, y - from, color);
			_box_add(x - half, y + from, x + half, y + to, color);
		}
		half = next;
		from = dy;
	}
}
