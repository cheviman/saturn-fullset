/**
 *    Name:         sprite_turn_fine.h
 *    Description:  A turned sprite's corners to 1/65536 of a dot (#577, #484): the arithmetic under sprite_turn.h,
 *                  with its two rules for the corners, before the last rounding to a dot. Only
 *                  <stdint.h> and <stdbool.h> are included, so a program, or a test on any machine, can compile it
 *                  alone.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     21-12-2026 (0.2.0: sprite_turn_fine_dots, the corners' dots in 32 bits, #929);
 *                  18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Units. A fine value is 1/65536 of a dot, fix16_t's unit, held in 64 bits: the position is a fix16_t (whole
 *    dots and a fraction), the scales and the sine and cosine are fix16_t, and the corners come back as int64_t,
 *    so no scaled side, product or sum is cut on its way.
 *
 *    One axis. A character's side has size dots (its width across, its height down), at least 1. The zoom
 *    point's code names a place on each axis (ST-013-R3 6.1, Figure 6.1, p. 73: bits 1-0 the column, 3-2 the row;
 *    1 near, 2 middle, 3 far). A w x h character drawn at its own size from a zoom point covers Figure 6.2's drawing
 *    area (p. 75) with the display width size - 1, edges included, so the side S, from the first corner dot to the
 *    far one, and the zoom offset Z, from the first corner dot to the zoom dot, are scale times a number of dots,
 *    exact:
 *
 *        S = scale * (size - 1)
 *        Z = 0 near, S far, scale * ((size - 1) / 2) in the middle: the dot the VDP1 draws at a middle zoom point,
 *            with the fractional part discarded (p. 75, the manual says the fractional portion is truncated)
 *
 *    The corners A, B, C, D are the character's upper left, upper right, lower right and lower left, the order of a
 *    distorted sprite's vertices (ST-013-R3 7.6, p. 124). With (Zx, Zy) and (Sx, Sy) the two axes', P the
 *    position, c the cosine and s the sine, a turn by an angle is (x, y) -> (x c - y s, x s + y c), clockwise on a
 *    screen whose y grows down. The two rules:
 *
 *    SPRITE_TURN_CORNERS_EXACT (the default): each corner from the zoom point, on its own. Its offset from it,
 *    (ox, oy), is (-Zx or Sx - Zx, -Zy or Sy - Zy); its two products are taken whole (2^-32 dots: a fine value
 *    times a fix16_t) and added, and the fine corner is P plus that sum rounded down to a fine unit:
 *
 *        X = P.x + floor((ox c - oy s) / 2^16)       Y = P.y + floor((ox s + oy c) / 2^16)
 *
 *    and its dot is the fine value rounded to the nearest dot, a half up: floor(X / 2^16 + 1/2). Since the half is
 *    a whole number of fine units, that is the exact sum rounded once to the nearest dot.
 *
 *    SPRITE_TURN_CORNERS_SIDES_16_16: A worked out, then the sides walked. Every product of a fine value and a
 *    fix16_t is taken to 16.16 on its own, rounded down to a fine unit, [a] = floor(a / 2^16): A is the zoom
 *    point less the turned zoom offset, B and D are A plus the turned sides, C is B plus D's side:
 *
 *        A = (P.x - [Zx c] + [Zy s], P.y - [Zx s] - [Zy c])
 *        B = A + ([Sx c], [Sx s])      D = A + (-[Sy s], [Sy c])      C = B + (-[Sy s], [Sy c])
 *
 *    and a corner's dot is its fine value rounded down: every step rounds down, as a 16.16 multiply and a shift
 *    right do. It takes six products where the other takes eight, and AB equals DC and AD equals BC to the fine
 *    unit: the four corners are a parallelogram exactly.
 *
 *    Limits: a scaled side of 2^45 fine units (2^29 dots) or more, or a sine or cosine past +-2.0
 *    (2^17), stops the program with an assert: under them each product is under 2^62 and each sum fits int64_t.
 *    When the offsets fit 32 bits, the products are 32 x 32 multiplies (a dmuls.l on the SH-2).
 */

/**
 * @file
 * @brief A turned sprite's corners to 1/65536 of a dot (#577, #484): the arithmetic under sprite_turn.h, with its two
 * rules for the corners, before the last rounding to a dot. Only <stdint.h> and <stdbool.h> are included, so a program,
 * or a test on any machine, can compile it alone.
 */

#ifndef _LAYER2D_SPRITE_TURN_FINE_H_
#define _LAYER2D_SPRITE_TURN_FINE_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// A fine value's fraction: fix16_t's 16 bits.
#define SPRITE_TURN_FINE_SHIFT	16
/// Half a dot in fine units: what SPRITE_TURN_CORNERS_EXACT adds before it drops the fraction.
#define SPRITE_TURN_FINE_HALF	(INT64_C(1) << (SPRITE_TURN_FINE_SHIFT - 1))

/// The corners' rule (above).
typedef enum sprite_turn_corners_rule {
	/**
	 * Computes each corner from the zoom point on its own, then rounds the fine value to the nearest dot, a half
	 * up.
	 */
	SPRITE_TURN_CORNERS_EXACT = 0,
	/**
	 * Works out A from the zoom point, then walks the sides, rounding down at every step; the four corners form a
	 * parallelogram exactly.
	 */
	SPRITE_TURN_CORNERS_SIDES_16_16 = 1
} sprite_turn_corners_rule_t;

/// A turn, to the fine unit.
typedef struct sprite_turn_fine {
	/// The zoom point's position, fix16_t: whole dots and a fraction.
	int32_t x;
	/** The zoom point's y position, in fix16_t: whole dots and a fraction. */
	int32_t y;
	/// One of the nine codes of Figure 6.1, p. 73 (vdp1/cmdt.h's vdp1_cmdt_zoom_point_t): any other stops the
	/// program with an assert.
	uint32_t zoom_point;
	/// The scales across and down, fix16_t; a negative one mirrors.
	int32_t scale_x;
	/** The scale down, in fix16_t; a negative one mirrors. */
	int32_t scale_y;
	/// The corners' rule, 0 the default.
	sprite_turn_corners_rule_t rule;
} sprite_turn_fine_t;

/// A corner in fine units.
typedef struct sprite_turn_fine_corner {
	/** The corner's x in fine units (1/65536 of a dot). */
	int64_t x;
	/** The corner's y in fine units (1/65536 of a dot). */
	int64_t y;
} sprite_turn_fine_corner_t;

/// The four corners, A, B, C and D (vdp1/corners.h's VDP1_CORNERS_A..D), of a width x height character turned as
/// turn says by the sine and cosine given (fix16_t), in fine units. Writes nothing but corners.
///
/// @param turn The turn configuration (zoom point, scale, position and corners rule).
/// @param width The character's width in dots.
/// @param height The character's height in dots.
/// @param sine The sine of the turn angle (fix16_t).
/// @param cosine The cosine of the turn angle (fix16_t).
/// @param corners Receives the four turned corners A, B, C and D in fine units.
///
/// ### Example
/// @code{.c}
/// extern const sprite_turn_fine_t turn; // the program's turn: position, zoom point, scales
/// sprite_turn_fine_corner_t corners[4]; // A, B, C and D
/// fix16_t sine, cosine;
/// fix16_sincos(DEG2ANGLE(45), &sine, &cosine);
/// sprite_turn_fine_corners(&turn, 32, 32, sine, cosine, corners);
/// int64_t ax = corners[0].x; // in 1/65536 of a dot
/// @endcode
void sprite_turn_fine_corners(const sprite_turn_fine_t *turn, uint16_t width, uint16_t height, int32_t sine,
    int32_t cosine, sprite_turn_fine_corner_t *corners);

/// The four corners in whole dots, as sprite_turn_fine_dot gives them from sprite_turn_fine_corners, in 32 bits
/// (#929): for the turns whose every value fits them, which are a game's.
///
/// @param turn What is turned: SPRITE_TURN_CORNERS_EXACT, a position in whole dots and scales from -16 to 16
/// times, both included.
/// @param width The character's width in dots, up to 512.
/// @param height The character's height in dots, up to 512.
/// @param sine The angle's sine, 16.16, from -1 to 1.
/// @param cosine Its cosine.
/// @param dots Where to write A, B, C and D's x and y in turn.
/// @return true when they were written; false, with nothing written, for a turn that is none of those, which
/// sprite_turn_fine_corners takes.
///
/// ### Example
/// @code{.c}
/// const sprite_turn_fine_t turn = { .x = 160 << SPRITE_TURN_FINE_SHIFT, .y = 112 << SPRITE_TURN_FINE_SHIFT,
/// 	.zoom_point = 0xA, .scale_x = 0x18000, .scale_y = 0x18000, .rule = SPRITE_TURN_CORNERS_EXACT };
/// int32_t dots[8];
/// bool written = sprite_turn_fine_dots(&turn, 32, 32, 0, 0x10000, dots);
/// @endcode
extern bool sprite_turn_fine_dots(const sprite_turn_fine_t *turn, uint16_t width, uint16_t height, int32_t sine,
    int32_t cosine, int32_t *dots);

/// A fine coordinate's dot by the corners' rule: to the nearest, a half up, for SPRITE_TURN_CORNERS_EXACT; down for
/// SPRITE_TURN_CORNERS_SIDES_16_16. >> on a negative int64_t is arithmetic in GCC and Clang, the floor.
///
/// @param rule Which rounding rule to apply (EXACT rounds half up, SIDES_16_16 floors).
/// @param fine The coordinate in fine units (1/65536 of a dot).
/// @return The coordinate in dots, rounded by the rule.
///
/// ### Example
/// @code{.c}
/// // fine is 1/65536 of a dot; 3 dots = 3 << SPRITE_TURN_FINE_SHIFT fine units
/// int64_t fine = (int64_t)3 << SPRITE_TURN_FINE_SHIFT;
/// int64_t dot = sprite_turn_fine_dot(SPRITE_TURN_CORNERS_EXACT, fine);
/// @endcode
static inline int64_t
sprite_turn_fine_dot(sprite_turn_corners_rule_t rule, int64_t fine)
{
	const int64_t half = (rule == SPRITE_TURN_CORNERS_EXACT) ? SPRITE_TURN_FINE_HALF : 0;

	return (fine + half) >> SPRITE_TURN_FINE_SHIFT;
}

#ifdef __cplusplus
}
#endif

#endif /* !_LAYER2D_SPRITE_TURN_FINE_H_ */
