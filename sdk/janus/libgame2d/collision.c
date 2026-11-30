/**
 *    Name:         collision.c
 *    Description:  libgame2d's collisions (#46): between what drawRectangle and drawCircle draw.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include "game2d-internal.h"

static int64_t
_square(int64_t value)
{
	return value * value;
}

bool
checkCollisionRectangles(Rectangle a, Rectangle b)
{
	return (a.width > 0) && (a.height > 0) && (b.width > 0) && (b.height > 0) &&
	    (a.x < b.x + b.width) && (b.x < a.x + a.width) &&
	    (a.y < b.y + b.height) && (b.y < a.y + a.height);
}

bool
checkCollisionCircles(int x0, int y0, int radius0, int x1, int y1, int radius1)
{
	assert((radius0 >= 0) && (radius1 >= 0) && "checkCollisionCircles: a negative radius");

	// Each circle reaches radius + 1/2 (drawCircle).
	return (_square((int64_t)x1 - x0) + _square((int64_t)y1 - y0)) < _square((int64_t)radius0 + radius1 + 1);
}

bool
checkCollisionCircleRectangle(int x, int y, int radius, Rectangle rectangle)
{
	assert((radius >= 0) && "checkCollisionCircleRectangle: a negative radius");

	if ((rectangle.width <= 0) || (rectangle.height <= 0)) {
		return false;
	}

	// The rectangle's dot nearest the centre, in or out of the circle as drawCircle has it.
	const int right = rectangle.x + rectangle.width - 1;
	const int bottom = rectangle.y + rectangle.height - 1;
	const int near_x = (x < rectangle.x) ? rectangle.x : ((x > right) ? right : x);
	const int near_y = (y < rectangle.y) ? rectangle.y : ((y > bottom) ? bottom : y);

	return (_square((int64_t)near_x - x) + _square((int64_t)near_y - y)) <= (_square(radius) + radius);
}

bool
checkCollisionPoint(int x, int y, Rectangle rectangle)
{
	return (x >= rectangle.x) && (y >= rectangle.y) && (x < rectangle.x + rectangle.width) &&
	    (y < rectangle.y + rectangle.height);
}
