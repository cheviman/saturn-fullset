/**
 *    Name:         sprite_turn_fine.c
 *    Description:  A turned sprite's corners to 1/65536 of a dot (#577, #484): the implementation of
 *                  sprite_turn_fine.h, whose header has the rules. Only <stdint.h>, <stdbool.h>, <assert.h> and
 *                  vdp1/corners.h (itself <stdint.h> and <stdbool.h> only) are included.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <vdp1/corners.h>

#include "sprite_turn_fine.h"

// A zoom point's code: bits 1-0 its column, 1 left, 2 center, 3 right; bits 3-2 its row, 1 top, 2 center,
// 3 bottom (ST-013-R3 6.1, Figure 6.1, p. 73: 5H upper left, AH center, FH lower right).
#define SPRITE_TURN_ZOOM_PLACE_MASK	0x3
#define SPRITE_TURN_ZOOM_ROW_SHIFT	2
#define SPRITE_TURN_ZOOM_CODE_MASK	0xF
#define SPRITE_TURN_ZOOM_NEAR		1
#define SPRITE_TURN_ZOOM_MIDDLE		2
#define SPRITE_TURN_ZOOM_FAR		3

// The limits of sprite_turn_fine.h: an offset under 2^45 fine units and a sine under 2^17 keep every product
// under 2^62, so a sum of two, or a corner walked from the zoom point, fits int64_t.
#define SPRITE_TURN_OFFSET_LIMIT	(INT64_C(1) << 45)
#define SPRITE_TURN_SINE_LIMIT		(INT32_C(1) << 17)

// One product: a 32 x 32 multiply when the offset fits 32 bits (narrow, decided once a call), else 64 x 32,
// which the SH-2 does in a library call. Either gives the exact product.
#define SPRITE_TURN_MUL(offset, factor, narrow)						\
	((narrow) ? ((int64_t)(int32_t)(offset) * (int64_t)(factor)) : ((int64_t)(offset) * (int64_t)(factor)))

// [a]: a product taken back to fine units, rounded down (the arithmetic >> of GCC and Clang).
#define SPRITE_TURN_FLOOR(product)	((product) >> SPRITE_TURN_FINE_SHIFT)

// One axis of size dots at place (near, middle or far) scaled by scale: its side S and zoom offset Z, in fine
// units (sprite_turn_fine.h).
static void
_axis(const sprite_turn_fine_t *turn, uint32_t place, uint16_t size, int32_t scale, int64_t *side, int64_t *zoom)
{
	const bool exclusive = (turn->extent == SPRITE_TURN_EXTENT_EXCLUSIVE);
	const bool half = (turn->center == SPRITE_TURN_CENTER_HALF);

	assert(((size > 0) || (exclusive && ((place != SPRITE_TURN_ZOOM_MIDDLE) || half))) &&
	    "sprite_turn_fine: a side of 0 dots has no last dot");

	*side = (int64_t)scale * (exclusive ? (int32_t)size : ((int32_t)size - 1));

	switch (place) {
	case SPRITE_TURN_ZOOM_NEAR:
		*zoom = 0;
		break;
	case SPRITE_TURN_ZOOM_MIDDLE:
		*zoom = half ? (*side / 2) : ((int64_t)scale * (((int32_t)size - 1) / 2));
		break;
	case SPRITE_TURN_ZOOM_FAR:
		*zoom = *side;
		break;
	default:
		assert(0 && "sprite_turn_fine: zoom point is not one of the nine codes");
		*zoom = 0;
		break;
	}
}

static bool
_within(int64_t offset)
{
	return (offset > -SPRITE_TURN_OFFSET_LIMIT) && (offset < SPRITE_TURN_OFFSET_LIMIT);
}

static bool
_narrow(int64_t offset)
{
	return (offset >= INT32_MIN) && (offset <= INT32_MAX);
}

// SPRITE_TURN_ROUND_ONCE: each corner from the zoom point, its two whole products added and the sum rounded
// down to a fine unit. Inlined twice, narrow a constant in each.
static inline void
_once(int64_t px, int64_t py, int64_t left, int64_t right, int64_t top, int64_t bottom, int32_t sine,
    int32_t cosine, bool narrow, sprite_turn_fine_corner_t *corners)
{
	const int64_t left_cos = SPRITE_TURN_MUL(left, cosine, narrow);
	const int64_t left_sin = SPRITE_TURN_MUL(left, sine, narrow);
	const int64_t right_cos = SPRITE_TURN_MUL(right, cosine, narrow);
	const int64_t right_sin = SPRITE_TURN_MUL(right, sine, narrow);
	const int64_t top_cos = SPRITE_TURN_MUL(top, cosine, narrow);
	const int64_t top_sin = SPRITE_TURN_MUL(top, sine, narrow);
	const int64_t bottom_cos = SPRITE_TURN_MUL(bottom, cosine, narrow);
	const int64_t bottom_sin = SPRITE_TURN_MUL(bottom, sine, narrow);

	corners[VDP1_CORNERS_A].x = px + SPRITE_TURN_FLOOR(left_cos - top_sin);
	corners[VDP1_CORNERS_A].y = py + SPRITE_TURN_FLOOR(left_sin + top_cos);
	corners[VDP1_CORNERS_B].x = px + SPRITE_TURN_FLOOR(right_cos - top_sin);
	corners[VDP1_CORNERS_B].y = py + SPRITE_TURN_FLOOR(right_sin + top_cos);
	corners[VDP1_CORNERS_C].x = px + SPRITE_TURN_FLOOR(right_cos - bottom_sin);
	corners[VDP1_CORNERS_C].y = py + SPRITE_TURN_FLOOR(right_sin + bottom_cos);
	corners[VDP1_CORNERS_D].x = px + SPRITE_TURN_FLOOR(left_cos - bottom_sin);
	corners[VDP1_CORNERS_D].y = py + SPRITE_TURN_FLOOR(left_sin + bottom_cos);
}

// SPRITE_TURN_ROUND_FLOOR_EACH: A from the zoom point, B and D from A, C from B, every product rounded down on
// its own. Inlined twice, narrow a constant in each.
static inline void
_walk(int64_t px, int64_t py, int64_t zoom_x, int64_t zoom_y, int64_t side_x, int64_t side_y, int32_t sine,
    int32_t cosine, bool narrow, sprite_turn_fine_corner_t *corners)
{
	const int64_t a_x = px - SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(zoom_x, cosine, narrow)) +
	    SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(zoom_y, sine, narrow));
	const int64_t a_y = py - SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(zoom_x, sine, narrow)) -
	    SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(zoom_y, cosine, narrow));
	// The sides turned: across from A to B, down from A to D.
	const int64_t across_x = SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(side_x, cosine, narrow));
	const int64_t across_y = SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(side_x, sine, narrow));
	const int64_t down_x = -SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(side_y, sine, narrow));
	const int64_t down_y = SPRITE_TURN_FLOOR(SPRITE_TURN_MUL(side_y, cosine, narrow));

	corners[VDP1_CORNERS_A].x = a_x;
	corners[VDP1_CORNERS_A].y = a_y;
	corners[VDP1_CORNERS_B].x = a_x + across_x;
	corners[VDP1_CORNERS_B].y = a_y + across_y;
	corners[VDP1_CORNERS_C].x = a_x + across_x + down_x;
	corners[VDP1_CORNERS_C].y = a_y + across_y + down_y;
	corners[VDP1_CORNERS_D].x = a_x + down_x;
	corners[VDP1_CORNERS_D].y = a_y + down_y;
}

void
sprite_turn_fine_corners(const sprite_turn_fine_t *turn, uint16_t width, uint16_t height, int32_t sine,
    int32_t cosine, sprite_turn_fine_corner_t *corners)
{
	assert((turn != NULL) && (corners != NULL));
	assert((sine > -SPRITE_TURN_SINE_LIMIT) && (sine < SPRITE_TURN_SINE_LIMIT) &&
	    (cosine > -SPRITE_TURN_SINE_LIMIT) && (cosine < SPRITE_TURN_SINE_LIMIT) &&
	    "sprite_turn_fine: a sine or cosine past 2.0");

	const uint32_t code = turn->zoom_point;

	assert(((code & ~(uint32_t)SPRITE_TURN_ZOOM_CODE_MASK) == 0) &&
	    "sprite_turn_fine: zoom point is not one of the nine codes");

	int64_t side_x;
	int64_t side_y;
	int64_t zoom_x;
	int64_t zoom_y;

	_axis(turn, code & SPRITE_TURN_ZOOM_PLACE_MASK, width, turn->scale_x, &side_x, &zoom_x);
	_axis(turn, (code >> SPRITE_TURN_ZOOM_ROW_SHIFT) & SPRITE_TURN_ZOOM_PLACE_MASK, height, turn->scale_y,
	    &side_y, &zoom_y);

	assert(_within(side_x) && _within(side_y) && "sprite_turn_fine: a scaled side of 2^29 dots or more");

	const int64_t px = turn->x;
	const int64_t py = turn->y;

	if (turn->rounding == SPRITE_TURN_ROUND_FLOOR_EACH) {
		if (_narrow(zoom_x) && _narrow(zoom_y) && _narrow(side_x) && _narrow(side_y)) {
			_walk(px, py, zoom_x, zoom_y, side_x, side_y, sine, cosine, true, corners);
		} else {
			_walk(px, py, zoom_x, zoom_y, side_x, side_y, sine, cosine, false, corners);
		}
		return;
	}

	// The corners' offsets from the zoom point: left and right across, top and bottom down. The zoom offset is
	// between 0 and the side, so these are within the limit too.
	const int64_t left = -zoom_x;
	const int64_t right = side_x - zoom_x;
	const int64_t top = -zoom_y;
	const int64_t bottom = side_y - zoom_y;

	if (_narrow(left) && _narrow(right) && _narrow(top) && _narrow(bottom)) {
		_once(px, py, left, right, top, bottom, sine, cosine, true, corners);
	} else {
		_once(px, py, left, right, top, bottom, sine, cosine, false, corners);
	}
}
