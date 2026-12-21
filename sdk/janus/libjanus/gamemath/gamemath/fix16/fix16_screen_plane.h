/**
 *    Name:         fix16_screen_plane.h
 *    Description:  A plane drawn on the screen through a view matrix: the matrix turned toward the plane (its z
 *                  column's sign changed) and the plane's depth ramp over the screen's dots and lines, exact
 *                  (#484, #615)
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     21-12-2026 (0.2.0: the quotients by products, the same ones; it compiles as C++ and gamemath.h
 *                  includes it, #927);
 *                  18-12-2026 (0.1.2: an example for every function, #44);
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
 *    plane faces the screen, so its depth is one) the three are 0. S is under 2^43 for a screen of up to 2048
 *    dots a side, and span is up to 1023, so a product may pass 64 bits: fix16_screen_plane_muldiv says how it is
 *    divided.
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
/** The parabola C0 - (C1 - C2 d) d, in units of 2^-29, within 1.02 % of 1 / d for d from 1/2 to 1, the least a
 * parabola can reach there: 420 / 99, 576 / 99 and 256 / 99. */
#define FIX16_SCREEN_PLANE_GUESS_C0	2277627616U
#define FIX16_SCREEN_PLANE_GUESS_C1	3123603587U	/**< 576 / 99, in units of 2^-29 */
#define FIX16_SCREEN_PLANE_GUESS_C2	1388268261U	/**< 256 / 99, in units of 2^-29 */
/** The 2 of Newton's step for a reciprocal, in units of 2^-29. */
#define FIX16_SCREEN_PLANE_TWO_29	0x40000000U
/** The 2 of Newton's step for a reciprocal, in units of 2^-30. */
#define FIX16_SCREEN_PLANE_TWO_30	0x80000000U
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

/// The high word of a product of two words, one dmulu.l.
///
/// @param a A factor.
/// @param b The other one.
/// @return a * b / 2^32, rounded down.
///
/// ### Example
/// @code{.c}
/// uint32_t half = fix16_screen_plane_high_mul(1000, 0x80000000U); // 500
/// @endcode
static inline uint32_t
fix16_screen_plane_high_mul(uint32_t a, uint32_t b)
{
	return (uint32_t)(((uint64_t)a * b) >> 32);
}

/// n a / s rounded to the nearest whole number, a half up, for n <= s < 2^43 and a < 2^26.
///
/// By products, with no division (#927): the four of 64 bits a call took were software, 2380 cycles a ramp where this
/// takes 552 (native emulator, 21-12-2026). s and n are shifted until s holds bit 63, which keeps n / s. From d, s's
/// high word as a fraction, a parabola and two steps of Newton give 1 / d within 1.3 parts in 10^8 under and 2^-30
/// over (worked out for each of the 2^31 values of d). So n / s times a comes out at most 1/16 over, which the half
/// added covers, and at most 1.92 under, so what is left of n a + s / 2 holds s twice at most.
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
	uint64_t scaled_s = s;
	uint64_t scaled_n = n;

	/* 21 zeros at the top or more, s being under 2^43. Each step is a shift by a constant, which the SH-2 has. */
	if ((uint32_t)(scaled_s >> 32) == 0) {
		scaled_s <<= 32;
		scaled_n <<= 32;
	}

	if ((uint32_t)(scaled_s >> 32) < (1UL << 16)) {
		scaled_s <<= 16;
		scaled_n <<= 16;
	}

	if ((uint32_t)(scaled_s >> 32) < (1UL << 24)) {
		scaled_s <<= 8;
		scaled_n <<= 8;
	}

	if ((uint32_t)(scaled_s >> 32) < (1UL << 28)) {
		scaled_s <<= 4;
		scaled_n <<= 4;
	}

	if ((uint32_t)(scaled_s >> 32) < (1UL << 30)) {
		scaled_s <<= 2;
		scaled_n <<= 2;
	}

	if ((uint32_t)(scaled_s >> 32) < (1UL << 31)) {
		scaled_s <<= 1;
		scaled_n <<= 1;
	}

	const uint32_t d = (uint32_t)(scaled_s >> 32);
	const uint32_t top = (uint32_t)(scaled_n >> 32);

	uint32_t y = FIX16_SCREEN_PLANE_GUESS_C0 - fix16_screen_plane_high_mul(d,
	    FIX16_SCREEN_PLANE_GUESS_C1 - fix16_screen_plane_high_mul(d, FIX16_SCREEN_PLANE_GUESS_C2));

	/* y (2 - d y), from units of 2^-29 to 2^-30, and again in those. */
	y = fix16_screen_plane_high_mul(y, (FIX16_SCREEN_PLANE_TWO_29 - fix16_screen_plane_high_mul(d, y)) << 2) << 2;
	y = fix16_screen_plane_high_mul(y, (FIX16_SCREEN_PLANE_TWO_30 - fix16_screen_plane_high_mul(d, y)) << 1) << 1;

	uint32_t q = fix16_screen_plane_high_mul(fix16_screen_plane_high_mul(top, y), a << 2);

	/* Modulo 2^64, and the difference is under 3 s. */
	uint64_t rest = (n * a) + (s / 2) - (q * s);

	if (rest >= s) {
		rest -= s;
		q++;
	}

	if (rest >= s) {
		q++;
	}

	return q;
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
		ramp->start = (fix16_t)(uint32_t)0;
		ramp->line = (fix16_t)(uint32_t)0;
		ramp->dot = (fix16_t)(uint32_t)0;
		return;
	}

	const uint32_t dot = (uint32_t)fix16_screen_plane_muldiv(fix16_screen_plane_abs(x), a, s);
	const uint32_t line = (uint32_t)fix16_screen_plane_muldiv(fix16_screen_plane_abs(y), a, s);

	ramp->dot = (x < 0) ? (fix16_t)((uint32_t)0 - dot) : (fix16_t)dot;
	ramp->line = (y < 0) ? (fix16_t)((uint32_t)0 - line) : (fix16_t)line;
	ramp->start = (fix16_t)(uint32_t)fix16_screen_plane_muldiv(((x < 0) ? w : 0) + ((y < 0) ? h : 0), a, s);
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
