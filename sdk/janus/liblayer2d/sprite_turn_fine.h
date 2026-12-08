/**
 *    Name:         sprite_turn_fine.h
 *    Description:  A turned sprite's corners to 1/65536 of a dot (#577, #484): the arithmetic under sprite_turn.h,
 *                  with its three choices (how the products are rounded, where the far corner goes, what the
 *                  middle zoom point is), before the last rounding to a dot. Only <stdint.h> is included, so a
 *                  program, or a test on any machine, can compile it alone.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Units. A fine value is 1/65536 of a dot, fix16_t's unit, held in 64 bits: the position is a fix16_t (whole
 *    dots and a fraction), the scales and the sine and cosine are fix16_t, and the corners come back as int64_t,
 *    so no scaled side, product or sum is cut on its way.
 *
 *    One axis. A character's side has size dots (its width across, its height down). The zoom point's code names a
 *    place on each axis (ST-013-R3 6.1, Figure 6.1, p. 73: bits 1-0 the column, 3-2 the row; 1 near, 2 middle,
 *    3 far). The side S, from the first corner to the far one, and the zoom offset Z, from the first corner to the
 *    zoom point, are scale times a number of dots, exact:
 *
 *        S = scale * (size - 1)          SPRITE_TURN_EXTENT_INCLUSIVE (the default): the far corner is the last
 *                                        dot, Figure 6.2's drawing area with the display width size - 1 (p. 75)
 *        S = scale * size                SPRITE_TURN_EXTENT_EXCLUSIVE: the far corner is the far edge of the last
 *                                        dot, the whole size: a scale s spans s * size
 *
 *        Z = 0 near, S far, and in the middle:
 *        Z = scale * ((size - 1) / 2)    SPRITE_TURN_CENTER_DOT (the default): the dot the VDP1 draws at a middle
 *                                        zoom point, with any fractional part truncated (rounded off past the decimal
 *                                        point, p. 75)
 *        Z = S / 2                       SPRITE_TURN_CENTER_HALF: half the scaled side, rounded towards 0 to a
 *                                        fine unit (C's division)
 *
 *    A side of 0 dots has no last dot: it is taken only with SPRITE_TURN_EXTENT_EXCLUSIVE and, in the middle,
 *    SPRITE_TURN_CENTER_HALF (both corners then on the zoom point's line); else it stops the program with an assert.
 *
 *    The corners A, B, C, D are the character's upper left, upper right, lower right and lower left, the order of a
 *    distorted sprite's vertices (ST-013-R3 7.6, p. 124). With (Zx, Zy) and (Sx, Sy) the two axes', P the
 *    position, c the cosine and s the sine, a turn by an angle is (x, y) -> (x c - y s, x s + y c), clockwise on a
 *    screen whose y grows down. The two roundings:
 *
 *    SPRITE_TURN_ROUND_ONCE (the default): each corner from the zoom point. Its offset from it, (ox, oy), is
 *    (-Zx or Sx - Zx, -Zy or Sy - Zy); its two products are taken whole (2^-32 dots: a fine value times a
 *    fix16_t) and added, and the fine corner is P plus that sum rounded down to a fine unit:
 *
 *        X = P.x + floor((ox c - oy s) / 2^16)       Y = P.y + floor((ox s + oy c) / 2^16)
 *
 *    and its dot is the fine value rounded to the nearest dot, a half up: floor(X / 2^16 + 1/2). Since the half is
 *    a whole number of fine units, that is the exact sum rounded once to the nearest dot.
 *
 *    SPRITE_TURN_ROUND_FLOOR_EACH: every product of a fine value and a fix16_t is rounded down to a fine unit on
 *    its own, [a] = floor(a / 2^16), and the corners walk the sides: A is the zoom point less the turned zoom
 *    offset, B and D are A plus the turned sides, C is B plus D's side:
 *
 *        A = (P.x - [Zx c] + [Zy s], P.y - [Zx s] - [Zy c])
 *        B = A + ([Sx c], [Sx s])      D = A + (-[Sy s], [Sy c])      C = B + (-[Sy s], [Sy c])
 *
 *    and a corner's dot is its fine value rounded down: every step rounds down, as a 16.16 multiply and a shift
 *    right do. It takes six products where the other takes eight, and AB equals DC and AD equals BC to the fine
 *    unit: the four corners are a parallelogram exactly.
 *
 *    Limits: a scaled side or zoom offset of 2^45 fine units (2^29 dots) or more, or a sine or cosine past +-2.0
 *    (2^17), stops the program with an assert: under them each product is under 2^62 and each sum fits int64_t.
 *    When the offsets fit 32 bits, the products are 32 x 32 multiplies (a dmuls.l on the SH-2).
 */

#ifndef _LAYER2D_SPRITE_TURN_FINE_H_
#define _LAYER2D_SPRITE_TURN_FINE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A fine value's fraction: fix16_t's 16 bits.
#define SPRITE_TURN_FINE_SHIFT	16
// Half a dot in fine units: what SPRITE_TURN_ROUND_ONCE adds before it drops the fraction.
#define SPRITE_TURN_FINE_HALF	(INT64_C(1) << (SPRITE_TURN_FINE_SHIFT - 1))

// How the products are rounded (above).
typedef enum sprite_turn_rounding {
	SPRITE_TURN_ROUND_ONCE = 0,
	SPRITE_TURN_ROUND_FLOOR_EACH = 1
} sprite_turn_rounding_t;

// Where the far corner goes (above).
typedef enum sprite_turn_extent {
	SPRITE_TURN_EXTENT_INCLUSIVE = 0,
	SPRITE_TURN_EXTENT_EXCLUSIVE = 1
} sprite_turn_extent_t;

// What a middle zoom point is (above).
typedef enum sprite_turn_center {
	SPRITE_TURN_CENTER_DOT = 0,
	SPRITE_TURN_CENTER_HALF = 1
} sprite_turn_center_t;

// A turn, to the fine unit.
typedef struct sprite_turn_fine {
	// The zoom point's position, fix16_t: whole dots and a fraction.
	int32_t x;
	int32_t y;
	// One of the nine codes of Figure 6.1, p. 73 (vdp1/cmdt.h's vdp1_cmdt_zoom_point_t): any other stops the
	// program with an assert.
	uint32_t zoom_point;
	// The scales across and down, fix16_t; a negative one mirrors.
	int32_t scale_x;
	int32_t scale_y;
	sprite_turn_rounding_t rounding;
	sprite_turn_extent_t extent;
	sprite_turn_center_t center;
} sprite_turn_fine_t;

// A corner in fine units.
typedef struct sprite_turn_fine_corner {
	int64_t x;
	int64_t y;
} sprite_turn_fine_corner_t;

// The four corners, A, B, C and D (vdp1/corners.h's VDP1_CORNERS_A..D), of a width x height character turned as
// turn says by the sine and cosine given (fix16_t), in fine units. Writes nothing but corners.
void sprite_turn_fine_corners(const sprite_turn_fine_t *turn, uint16_t width, uint16_t height, int32_t sine,
    int32_t cosine, sprite_turn_fine_corner_t *corners);

// A fine coordinate's dot by rounding's rule: to the nearest, a half up, for SPRITE_TURN_ROUND_ONCE; down for
// SPRITE_TURN_ROUND_FLOOR_EACH. >> on a negative int64_t is arithmetic in GCC and Clang, the floor.
static inline int64_t
sprite_turn_fine_dot(sprite_turn_rounding_t rounding, int64_t fine)
{
	const int64_t half = (rounding == SPRITE_TURN_ROUND_ONCE) ? SPRITE_TURN_FINE_HALF : 0;

	return (fine + half) >> SPRITE_TURN_FINE_SHIFT;
}

#ifdef __cplusplus
}
#endif

#endif /* !_LAYER2D_SPRITE_TURN_FINE_H_ */
