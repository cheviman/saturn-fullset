/**
 *    Name:         sprite_turn.c
 *    Description:  A sprite scaled, flipped and turned about its zoom point (#573, #484): the implementation of
 *                  sprite_turn.h, whose header has the corners and their rounding.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_trig.h>
#include <vdp1/corners.h>

#include "sprite_turn.h"

// A zoom point's code: bits 1-0 its column, 1 left, 2 center, 3 right; bits 3-2 its row, 1 top, 2 center,
// 3 bottom (ST-013-R3 6.1, Figure 6.1, p. 73: 5H upper left, AH center, FH lower right).
#define SPRITE_TURN_ZOOM_PLACE_MASK	0x3
#define SPRITE_TURN_ZOOM_ROW_SHIFT	2
#define SPRITE_TURN_ZOOM_CODE_MASK	0xF
#define SPRITE_TURN_ZOOM_NEAR		1
#define SPRITE_TURN_ZOOM_MIDDLE		2
#define SPRITE_TURN_ZOOM_FAR		3

// A product of two fix16_t is 32.32: the sum goes back to dots by 32 bits, a half (2^31) added first so the
// floor is the nearest dot, a half up (sprite_turn.h).
#define SPRITE_TURN_PRODUCT_SHIFT	32
#define SPRITE_TURN_PRODUCT_HALF	(INT64_C(1) << (SPRITE_TURN_PRODUCT_SHIFT - 1))

// The zoom dot along one side of size dots: Figure 6.2, p. 75, with the display width size - 1; the center's
// half drops its fraction (the manual rounds off the digits past the decimal point).
static int32_t
_zoom_dot(uint32_t place, uint16_t size)
{
	switch (place) {
	case SPRITE_TURN_ZOOM_NEAR:
		return 0;
	case SPRITE_TURN_ZOOM_MIDDLE:
		return ((int32_t)size - 1) / 2;
	case SPRITE_TURN_ZOOM_FAR:
		return (int32_t)size - 1;
	default:
		assert(0 && "sprite_turn: zoom point is not one of the nine codes");
		return 0;
	}
}

// An offset in dots times a scale: exact in 64 bits, then held as a fix16_t.
static fix16_t
_scaled(fix16_t scale, int32_t offset)
{
	const int64_t scaled = (int64_t)scale * offset;

	assert((scaled >= INT32_MIN) && (scaled <= INT32_MAX) &&
	    "sprite_turn: a scaled corner is 32768 dots or more from the zoom dot");

	return (fix16_t)scaled;
}

// A coordinate: the zoom point's, and the 32.32 sum rounded once to the nearest dot, a half up. >> on a negative
// int64_t is arithmetic in GCC, the floor.
static int16_t
_dot(int16_t at, int64_t sum)
{
	const int64_t dot = (int64_t)at + ((sum + SPRITE_TURN_PRODUCT_HALF) >> SPRITE_TURN_PRODUCT_SHIFT);

	assert((dot >= INT16_MIN) && (dot <= INT16_MAX) && "sprite_turn: a corner is outside int16_t");

	return (int16_t)dot;
}

void
sprite_turn_corners_sincos(const sprite_turn_t *turn, uint16_t width, uint16_t height, fix16_t sine,
    fix16_t cosine, int16_vec2_t *corners)
{
	assert((turn != NULL) && (corners != NULL));
	assert((width > 0) && (height > 0) && "sprite_turn: a character has no dots");

	const uint32_t code = (uint32_t)turn->zoom_point;

	assert(((code & ~(uint32_t)SPRITE_TURN_ZOOM_CODE_MASK) == 0) &&
	    "sprite_turn: zoom point is not one of the nine codes");

	const int32_t zx = _zoom_dot(code & SPRITE_TURN_ZOOM_PLACE_MASK, width);
	const int32_t zy = _zoom_dot((code >> SPRITE_TURN_ZOOM_ROW_SHIFT) & SPRITE_TURN_ZOOM_PLACE_MASK, height);

	// The corner dots' offsets from the zoom dot, scaled: left and right across, top and bottom down.
	const fix16_t left = _scaled(turn->scale_x, -zx);
	const fix16_t right = _scaled(turn->scale_x, (int32_t)width - 1 - zx);
	const fix16_t top = _scaled(turn->scale_y, -zy);
	const fix16_t bottom = _scaled(turn->scale_y, (int32_t)height - 1 - zy);

	// The eight products, each whole (a 32 x 32 multiply to 64 bits); each corner adds two of them.
	const int64_t left_cos = (int64_t)left * cosine;
	const int64_t left_sin = (int64_t)left * sine;
	const int64_t right_cos = (int64_t)right * cosine;
	const int64_t right_sin = (int64_t)right * sine;
	const int64_t top_cos = (int64_t)top * cosine;
	const int64_t top_sin = (int64_t)top * sine;
	const int64_t bottom_cos = (int64_t)bottom * cosine;
	const int64_t bottom_sin = (int64_t)bottom * sine;

	const int16_t px = turn->position.x;
	const int16_t py = turn->position.y;

	corners[VDP1_CORNERS_A].x = _dot(px, left_cos - top_sin);
	corners[VDP1_CORNERS_A].y = _dot(py, left_sin + top_cos);
	corners[VDP1_CORNERS_B].x = _dot(px, right_cos - top_sin);
	corners[VDP1_CORNERS_B].y = _dot(py, right_sin + top_cos);
	corners[VDP1_CORNERS_C].x = _dot(px, right_cos - bottom_sin);
	corners[VDP1_CORNERS_C].y = _dot(py, right_sin + bottom_cos);
	corners[VDP1_CORNERS_D].x = _dot(px, left_cos - bottom_sin);
	corners[VDP1_CORNERS_D].y = _dot(py, left_sin + bottom_cos);
}

void
sprite_turn_corners(const sprite_turn_t *turn, uint16_t width, uint16_t height, int16_vec2_t *corners)
{
	assert(turn != NULL);

	fix16_t sine;
	fix16_t cosine;

	fix16_sincos(turn->angle, &sine, &cosine);
	sprite_turn_corners_sincos(turn, width, height, sine, cosine, corners);
}

void
sprite_turn_add(const draw_list_sprite_t *sprite, const sprite_turn_t *turn, uint16_t depth)
{
	assert(sprite != NULL);

	draw_list_sprite_t turned = *sprite;

	turned.form = DRAW_LIST_FORM_DISTORTED;
	turned.zoom_point = VDP1_CMDT_ZOOM_POINT_NONE;
	sprite_turn_corners(turn, sprite->width, sprite->height, turned.points);
	draw_list_sprite_add(&turned, depth);
}
