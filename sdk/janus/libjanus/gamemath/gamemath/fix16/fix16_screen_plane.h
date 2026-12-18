/**
 *    Name:         fix16_screen_plane.h
 *    Description:  A plane drawn on the screen through a view matrix: the matrix turned toward the plane (its z
 *                  column's sign changed) and the plane's depth ramp over the screen's dots and lines, exact
 *                  (#484, #615)
 *    Version:      0.1.2
 *    Created:      09-12-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The arithmetic a rotation scroll screen's plane needs from a matrix, as gamemath's: the VDP2's registers and
 *    tables are Janus's (vdp2/scrn_fields.h), and SGL's slScrMatSet and slScrMatConv call these (libsgl/scroll.c),
 *    with SGL's own rounding on top as its exception.
 *
 *    The ramp. A plane seen through the matrix M has a depth whose reciprocal changes linearly over the screen,
 *    along the direction of M's third row, (x, y) = (M.row[2].x, M.row[2].y). The ramp is the linear function
 *
 *        ramp(X, Y) = start + Y line + X dot,        X = 0 .. width - 1, Y = 0 .. height - 1,
 *
 *    in the proportion x : y, that is 0 at the screen's corner where x X + y Y is least and span at the corner where
 *    it is most: with W = width - 1, H = height - 1 and S = W |x| + H |y|,
 *
 *        dot   = span x / S,    line = span y / S,    start = span (W |x| [x < 0] + H |y| [y < 0]) / S,
 *
 *    each one exact and then rounded to the nearest fix16, a half away from zero. When the translation's z is above
 *    0 the plane is on the other side and the ramp runs the other way: x and y change sign first. With S = 0 (the
 *    plane faces the screen, so its depth is one) the three are 0. The products are split so that nothing passes
 *    64 bits: S is under 2^43 for a screen of up to 2048 dots a side, and span is up to 1023.
 *
 *    The turn. fix16_screen_plane_mirror_z changes the sign of M's z column (row[0].z, row[1].z and row[2].z): M
 *    times the mirror in z, diag(1, 1, -1), which is exact, and the translation stays. -2^31 stays -2^31, as the
 *    32-bit negation gives it.
 */

/**
 * @file
 * @brief A plane drawn on the screen through a view matrix: the matrix turned toward the plane (its z column's sign
 * changed) and the plane's depth ramp over the screen's dots and lines, exact (#484, #615).
 */

#ifndef _JANUS_GAMEMATH_FIX16_SCREEN_PLANE_H_
#define _JANUS_GAMEMATH_FIX16_SCREEN_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43.h>

/// @addtogroup MATH_FIX16_MATRIX
/// @{

/// The largest span the ramp takes, and the bits of the split product (see the file's header).
#define FIX16_SCREEN_PLANE_SPAN_MAX	1023
/** The number of bits in the low half when a is split for muldiv, so every product and sum stays under 2^57. */
#define FIX16_SCREEN_PLANE_SPLIT	13
#define FIX16_SCREEN_PLANE_ONE_SHIFT	16	/**< fix16's 1.0 */

/// The ramp's value at the screen's first dot of its first line and its steps, all fix16.
typedef struct fix16_screen_ramp {
	/** The ramp's value at the screen's first dot of its first line, in fix16. */
	fix16_t start;
	/** The ramp's step from one line to the next, in fix16. */
	fix16_t line;
	/** The ramp's step from one dot to the next along a line, in fix16. */
	fix16_t dot;
} fix16_screen_ramp_t;

/// n a / s rounded to the nearest whole number, a half up, for n <= s < 2^43 and a < 2^26: a is split in two
/// halves of 13 bits, so every product and sum stays under 2^57.
///
/// @param n The numerator, at most s.
/// @param a The multiplier, less than 2^26.
/// @param s The denominator, at least 1 and less than 2^43.
/// @return n * a / s rounded to the nearest whole number, a half up.
///
/// ### Example
/// @code{.c}
/// uint64_t scaled = fix16_screen_plane_muldiv(4096, 500, 8192); // 250
/// @endcode
static inline uint64_t
fix16_screen_plane_muldiv(uint64_t n, uint32_t a, uint64_t s)
{
	const uint64_t high = a >> FIX16_SCREEN_PLANE_SPLIT;
	const uint64_t low = a & ((1UL << FIX16_SCREEN_PLANE_SPLIT) - 1);
	const uint64_t q = (n * high) / s;
	const uint64_t r = (n * high) % s;

	return (q << FIX16_SCREEN_PLANE_SPLIT) + (((r << FIX16_SCREEN_PLANE_SPLIT) + n * low + s / 2) / s);
}

/// The magnitude as an unsigned number: -2^31's is 2^31.
///
/// @param value The fix16 value whose magnitude is wanted.
/// @return The magnitude as an unsigned fix16, -2^31 giving 2^31.
///
/// ### Example
/// @code{.c}
/// uint32_t magnitude = fix16_screen_plane_abs(FIX16(-2.0)); // FIX16(2.0)'s bits
/// @endcode
static inline uint32_t
fix16_screen_plane_abs(fix16_t value)
{
	return (value < 0) ? (uint32_t)0 - (uint32_t)value : (uint32_t)value;
}

/// The ramp of the plane seen through @p plane over a screen of @p width dots and @p height lines, from 0 to
/// @p span (see the file's header). @p width and @p height are 2 to 2048, @p span up to FIX16_SCREEN_PLANE_SPAN_MAX.
///
/// @param ramp Where the start, line step and dot step are written.
/// @param plane The plane seen through, whose rotation row 2 gives the direction and whose translation z the facing.
/// @param width The screen's width in dots, 2 to 2048.
/// @param height The screen's height in lines, 2 to 2048.
/// @param span The ramp's total range, up to FIX16_SCREEN_PLANE_SPAN_MAX.
///
/// ### Example
/// @code{.c}
/// extern const fix16_mat43_t floor_view; // the floor's plane as the camera sees it
/// fix16_screen_ramp_t ramp;
/// fix16_screen_plane_ramp_calc(&ramp, &floor_view, 320, 224, FIX16_SCREEN_PLANE_SPAN_MAX);
/// @endcode
static inline void
fix16_screen_plane_ramp_calc(fix16_screen_ramp_t *ramp, const fix16_mat43_t *plane, uint32_t width,
    uint32_t height, uint32_t span)
{
	fix16_t x = plane->rotation.row[2].x;
	fix16_t y = plane->rotation.row[2].y;

	if (plane->translation.z > 0) {
		x = (fix16_t)((uint32_t)0 - (uint32_t)x);
		y = (fix16_t)((uint32_t)0 - (uint32_t)y);
	}

	const uint64_t w = (uint64_t)(width - 1) * fix16_screen_plane_abs(x);
	const uint64_t h = (uint64_t)(height - 1) * fix16_screen_plane_abs(y);
	const uint64_t s = w + h;
	const uint32_t a = span << FIX16_SCREEN_PLANE_ONE_SHIFT;

	if (s == 0) {
		ramp->start = 0;
		ramp->line = 0;
		ramp->dot = 0;
		return;
	}

	const uint32_t dot = (uint32_t)fix16_screen_plane_muldiv(fix16_screen_plane_abs(x), a, s);
	const uint32_t line = (uint32_t)fix16_screen_plane_muldiv(fix16_screen_plane_abs(y), a, s);

	ramp->dot = (x < 0) ? (fix16_t)((uint32_t)0 - dot) : (fix16_t)dot;
	ramp->line = (y < 0) ? (fix16_t)((uint32_t)0 - line) : (fix16_t)line;
	ramp->start = (fix16_t)fix16_screen_plane_muldiv(((x < 0) ? w : 0) + ((y < 0) ? h : 0), a, s);
}

/// @p m's z column with its sign changed: @p m times diag(1, 1, -1), the translation kept.
///
/// @param m The matrix whose z column is negated, the translation kept.
///
/// ### Example
/// @code{.c}
/// fix16_mat43_t view;
/// fix16_mat43_identity(&view);
/// fix16_screen_plane_mirror_z(&view); // view's z column negated, its translation kept
/// @endcode
static inline void
fix16_screen_plane_mirror_z(fix16_mat43_t *m)
{
	for (uint32_t i = 0; i < 3; i++) {
		m->rotation.row[i].z = (fix16_t)((uint32_t)0 - (uint32_t)m->rotation.row[i].z);
	}
}

/// @}

#endif /* !_JANUS_GAMEMATH_FIX16_SCREEN_PLANE_H_ */
