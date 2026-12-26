/**
 *    Name:         fix16_screen_plane.h
 *    Description:  A plane drawn on the screen through a view matrix: the matrix turned toward the plane (its z
 *                  column's sign changed), the plane's depth ramp over the screen's dots and lines, exact
 *                  (#484, #615), and its depth itself, with the scale each depth is drawn at (#947)
 *    Version:      0.3.1
 *    Created:      09-12-2026
 *    Modified:     26-12-2026 (0.3.1: it compiles as C++ again, #1065);
 *                  25-12-2026 (0.3.0: the plane's depth, the scales along it and its place in a table of
 *                  reciprocals, #947);
 *                  21-12-2026 (0.2.0: the quotients by products, the same ones; it compiles as C++ and gamemath.h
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
 *
 *    The depth (#947). For a view matrix M whose translation's z is tz, a screen whose center is the dot (Cx, Cy)
 *    and an eye D dots from it, the plane's depth at the dot X of the line Y is
 *
 *        depth(X, Y) = Cx x + Cy y + D z - X x - Y y,        (x, y, z) = M.row[2],
 *
 *    its sign changed when tz is 0 or below, the plane being on the other side. It is 0 on the horizon, below 0 past
 *    it, and the plane is drawn there at the scale |tz| / depth. Two ways of giving that scale to a screen that
 *    reads it from a table:
 *    - A table made for the view: |tz| / depth from the least depth on the screen to the largest, in equal steps
 *      (fix16_screen_plane_scale_start and _next). The ramp above is the number of each dot's scale in it.
 *    - One table for every view, whose number n holds one / n (128 / n in vdp2/fields.h's
 *      vdp2_fields_coeff_perspective): the dot's number is one depth / |tz|, linear too
 *      (fix16_screen_plane_table_ramp_calc). The matrix and the number may be scaled by the same 2^shift, which
 *      leaves the picture as it is and chooses which part of the table is read (fix16_screen_plane_shift_calc).
 */

/**
 * @file
 * @brief A plane drawn on the screen through a view matrix: the matrix turned toward the plane (its z column's sign
 * changed), the plane's depth ramp over the screen's dots and lines, exact (#484, #615), and its depth itself, with the
 * scale each depth is drawn at (#947).
 */

#ifndef _JANUS_GAMEMATH_FIX16_SCREEN_PLANE_H_
#define _JANUS_GAMEMATH_FIX16_SCREEN_PLANE_H_

#include <stdbool.h>
#include <stdint.h>

#include <cpu/divu.h>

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

/// The scale fix16_screen_plane_scale_next gives where the plane is past its horizon, behind the eye: below 0.
#define FIX16_SCREEN_PLANE_BEHIND	INT32_MIN

/// A plane's depth over the screen (see the file's header), in fix16: the depth at the screen's first dot of its first
/// line and what it grows by from a line to the next and from a dot to the next. 64 bits, so no view passes them.
typedef struct fix16_screen_depth {
	/** The depth at the screen's first dot of its first line. */
	int64_t start;
	/** What the depth grows by from one line to the next. */
	int64_t line;
	/** What the depth grows by from one dot to the next along a line. */
	int64_t dot;
	/** The plane's distance, the size of the matrix's translation z: 32768.0 counts as the largest fix16. */
	fix16_t distance;
} fix16_screen_depth_t;

/// The depth of the plane seen through @p plane, positive in front of the eye.
///
/// @param depth Where the depth is written.
/// @param plane The plane seen through: its rotation row 2 and its translation's z.
/// @param center_x The dot of a line the eye looks along.
/// @param center_y The line the eye looks along.
/// @param view_distance The eye's distance from the screen, in dots, in fix16.
///
/// ### Example
/// @code{.c}
/// extern const fix16_mat43_t floor_view; // the floor's plane as the camera sees it
/// fix16_screen_depth_t depth;
/// fix16_screen_plane_depth_calc(&depth, &floor_view, 160, 112, FIX16(160.0));
/// @endcode
static inline void
fix16_screen_plane_depth_calc(fix16_screen_depth_t *depth, const fix16_mat43_t *plane, uint32_t center_x,
    uint32_t center_y, fix16_t view_distance)
{
	const int64_t x = (int32_t)plane->rotation.row[2].x;
	const int64_t y = (int32_t)plane->rotation.row[2].y;
	const int64_t start = ((int64_t)center_x * x) + ((int64_t)center_y * y) +
	    (((int64_t)(int32_t)view_distance * (int32_t)plane->rotation.row[2].z) >> FIX16_SCREEN_PLANE_ONE_SHIFT);
	const uint32_t distance = fix16_screen_plane_abs(plane->translation.z);

	if (plane->translation.z > 0) {
		depth->start = start;
		depth->line = -y;
		depth->dot = -x;
	} else {
		depth->start = -start;
		depth->line = y;
		depth->dot = x;
	}
	depth->distance = (fix16_t)((distance > INT32_MAX) ? (uint32_t)INT32_MAX : distance);
}

/// The least of the depths over a screen of @p width dots and @p height lines, which is at one of its corners.
///
/// @param depth The plane's depth, from fix16_screen_plane_depth_calc.
/// @param width The screen's width in dots.
/// @param height The screen's height in lines.
/// @return The least depth, in fix16.
///
/// ### Example
/// @code{.c}
/// extern const fix16_screen_depth_t depth;
/// const bool whole = (fix16_screen_plane_depth_least(&depth, 320, 224) > 0); // no horizon on the screen
/// @endcode
static inline int64_t
fix16_screen_plane_depth_least(const fix16_screen_depth_t *depth, uint32_t width, uint32_t height)
{
	const int64_t w = (int64_t)(width - 1) * depth->dot;
	const int64_t h = (int64_t)(height - 1) * depth->line;

	return depth->start + ((w < 0) ? w : 0) + ((h < 0) ? h : 0);
}

/// How far the depth goes over the screen: the largest in size among the depths at its four corners and the changes from
/// one side to the other, across, down and both together. What holds it holds every value of the depth on the screen
/// and every product of its steps by a dot's or a line's number.
///
/// @param depth The plane's depth, from fix16_screen_plane_depth_calc.
/// @param width The screen's width in dots.
/// @param height The screen's height in lines.
/// @return The largest size, in fix16.
///
/// ### Example
/// @code{.c}
/// extern const fix16_screen_depth_t depth;
/// const uint64_t reach = fix16_screen_plane_depth_reach(&depth, 320, 224);
/// @endcode
static inline uint64_t
fix16_screen_plane_depth_reach(const fix16_screen_depth_t *depth, uint32_t width, uint32_t height)
{
	const int64_t w = (int64_t)(width - 1) * depth->dot;
	const int64_t h = (int64_t)(height - 1) * depth->line;
	const int64_t values[] = { depth->start, depth->start + w, depth->start + h, depth->start + w + h, w, h, w + h };
	uint64_t reach = 0;

	for (uint32_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
		const uint64_t size = (uint64_t)((values[i] < 0) ? -values[i] : values[i]);

		if (size > reach) {
			reach = size;
		}
	}

	return reach;
}

/// The scales of a table made for the view, one after another: distance / depth for depths in equal steps.
typedef struct fix16_screen_scale {
	/** The depth of the next scale. */
	int64_t depth;
	/** The whole part of the depth's step. */
	uint32_t step;
	/** What the step leaves over, in parts of steps. */
	uint32_t rest;
	/** The parts gathered so far. */
	uint32_t gathered;
	/** The steps the span is divided in. */
	uint32_t steps;
	/** The plane's distance. */
	fix16_t distance;
} fix16_screen_scale_t;

/// Starts the scales of depths from @p least on, @p span apart in @p steps equal steps: the scale j is that of the depth
/// least + span j / steps rounded down, the last one's exact.
///
/// @param scale What fix16_screen_plane_scale_next goes on from.
/// @param distance The plane's distance, fix16_screen_depth_t's: 0 or more.
/// @param least The first scale's depth.
/// @param span What the depth of the last one is past it: 0 or more, and least + span at most the largest fix16.
/// @param steps The steps between the first scale and the last: 1 or more.
///
/// ### Example
/// @code{.c}
/// extern const fix16_screen_depth_t depth;
/// const uint32_t span = (319 * fix16_screen_plane_abs((fix16_t)depth.dot)) +
///     (223 * fix16_screen_plane_abs((fix16_t)depth.line));
/// fix16_screen_scale_t scale;
/// fix16_screen_plane_scale_start(&scale, depth.distance, fix16_screen_plane_depth_least(&depth, 320, 224), span, 511);
/// @endcode
static inline void
fix16_screen_plane_scale_start(fix16_screen_scale_t *scale, fix16_t distance, int64_t least, uint32_t span,
    uint32_t steps)
{
	scale->depth = least;
	scale->step = span / steps;
	scale->rest = span % steps;
	scale->gathered = 0;
	scale->steps = steps;
	scale->distance = distance;
}

/// The next scale: distance / depth cut as fix16_div cuts it, the largest fix16 when it doesn't fit one or the depth is
/// 0, and FIX16_SCREEN_PLANE_BEHIND when the depth is below 0.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param scale What fix16_screen_plane_scale_start started.
/// @return The scale, in fix16.
///
/// ### Example
/// @code{.c}
/// extern fix16_screen_scale_t scale; // started
/// uint32_t table[512];
/// for (uint32_t i = 0; i < 512; i++) {
///     table[i] = vdp2_fields_coeff_scale(fix16_screen_plane_scale_next(&scale), 0);
/// }
/// @endcode
static inline fix16_t
fix16_screen_plane_scale_next(fix16_screen_scale_t *scale)
{
	const int64_t depth = scale->depth;

	scale->depth += scale->step;
	scale->gathered += scale->rest;
	if (scale->gathered >= scale->steps) {
		scale->gathered -= scale->steps;
		scale->depth++;
	}
	if (depth < 0) {
		return (fix16_t)FIX16_SCREEN_PLANE_BEHIND;
	}

	cpu_divu_fix16_set(scale->distance, (fix16_t)((depth > INT32_MAX) ? INT32_MAX : (int32_t)depth));

	return (fix16_t)cpu_divu_quotient_get();
}

/// The number of the highest bit at 1, 0 to 31; 0 for 0.
///
/// @param value The value.
/// @return Its highest bit's number.
///
/// ### Example
/// @code{.c}
/// uint32_t bit = fix16_screen_plane_top_bit(0x00010000); // 16
/// @endcode
static inline uint32_t
fix16_screen_plane_top_bit(uint32_t value)
{
	uint32_t bit = 0;

	for (uint32_t half = 16; half != 0; half >>= 1) {
		if ((value >> half) != 0) {
			value >>= half;
			bit += half;
		}
	}

	return bit;
}

/// The power of two to scale the matrix and the table's numbers by (see the file's header): the largest shift that keeps
/// the matrix's elements below 2^@p matrix_bits and the numbers' products, reach times one / distance, below
/// 2^@p number_bits, sizes counted by their highest bit. A size of 0 doesn't count, and with both at 0 the shift is 0.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param distance The plane's distance, fix16_screen_depth_t's.
/// @param one_shift The table's number n holds 2^one_shift / n: 7 for 128 / n.
/// @param reach How far the depth goes, fix16_screen_plane_depth_reach's: within fix16, or the numbers don't fit.
/// @param largest The largest size among the elements the matrix gives the screen, in fix16.
/// @param number_bits The products' bits, their fraction's 32 and the number's own: 44 keeps the numbers below 4096.
/// @param matrix_bits The elements' bits, their fraction's 16 among them: 18 keeps them below 4.0.
/// @return The shift, below 0 to scale down; at most 31.
///
/// ### Example
/// @code{.c}
/// extern const fix16_screen_depth_t depth;
/// extern uint32_t largest; // of the matrix's first two columns
/// const uint64_t reach = fix16_screen_plane_depth_reach(&depth, 320, 224);
/// const int32_t shift = fix16_screen_plane_shift_calc(depth.distance, 7, reach, largest, 44, 18);
/// @endcode
static inline int32_t
fix16_screen_plane_shift_calc(fix16_t distance, uint32_t one_shift, uint64_t reach, uint32_t largest,
    int32_t number_bits, int32_t matrix_bits)
{
	const uint32_t held = (reach > UINT32_MAX) ? UINT32_MAX : (uint32_t)reach;
	int32_t shift = 31;

	if ((held == 0) && (largest == 0)) {
		return 0;
	}
	if (held != 0) {
		/* one / distance, both in fix16: 2^(one_shift + 32) / distance. A product of numbers of b1 + 1 and b2 + 1
		 * bits has b1 + b2 + 2 at most. */
		cpu_divu_64_32_set((uint32_t)1 << one_shift, 0, (uint32_t)distance);
		shift = number_bits - 2 - (int32_t)fix16_screen_plane_top_bit(cpu_divu_quotient_get()) -
		    (int32_t)fix16_screen_plane_top_bit(held);
	}
	if (largest != 0) {
		const int32_t matrix = matrix_bits - 1 - (int32_t)fix16_screen_plane_top_bit(largest);

		if (matrix < shift) {
			shift = matrix;
		}
	}

	return (shift > 31) ? 31 : shift;
}

/// @p value times 2^@p shift, rounded down when the shift is below 0.
///
/// @param value The value.
/// @param shift The power of two, -31 to 31.
/// @return The value scaled, its low 32 bits.
///
/// ### Example
/// @code{.c}
/// fix16_t half = fix16_screen_plane_scaled(FIX16(3.0), -1); // 1.5
/// @endcode
static inline fix16_t
fix16_screen_plane_scaled(fix16_t value, int32_t shift)
{
	return (shift < 0) ? (value >> -shift) : (fix16_t)((uint32_t)value << shift);
}

/// depth 2^bits / distance to the nearest, a half away from zero, for fix16_screen_plane_table_ramp_calc: the largest
/// fix16, or its negative, when it doesn't fit one or the distance is 0.
///
/// @param depth The depth or one of its steps, in fix16, its size times 2^bits below 2^63.
/// @param bits The power of two, 0 or more.
/// @param distance The plane's distance, 0 or more.
/// @return The quotient, in fix16.
///
/// ### Example
/// @code{.c}
/// fix16_t number = fix16_screen_plane_number(FIX16(3.0), 7, FIX16(2.0)); // 192 raw: 3 * 128 / 2
/// @endcode
static inline fix16_t
fix16_screen_plane_number(int64_t depth, uint32_t bits, fix16_t distance)
{
	const uint64_t size = ((uint64_t)((depth < 0) ? -depth : depth) << bits) + ((uint32_t)distance / 2);

	cpu_divu_64_32_set((uint32_t)(size >> 32), (uint32_t)size, (uint32_t)distance);

	const int32_t quotient = (int32_t)cpu_divu_quotient_get();

	return (fix16_t)((depth < 0) ? -quotient : quotient);
}

/// Where a table for every view is read over the screen (see the file's header): the number of the first dot's scale
/// and its steps, each one 2^@p one_shift 2^@p shift depth / distance to the nearest fix16. A dot past the horizon gets a
/// number below 0.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param ramp Where the first number and its steps are written.
/// @param depth The plane's depth, from fix16_screen_plane_depth_calc.
/// @param one_shift The table's number n holds 2^one_shift / n: 7 for 128 / n.
/// @param shift The power of two the matrix is scaled by too, fix16_screen_plane_shift_calc's: one_shift + 16 + shift
/// is 0 or more.
///
/// ### Example
/// @code{.c}
/// extern const fix16_screen_depth_t depth;
/// extern int32_t shift; // fix16_screen_plane_shift_calc's
/// fix16_screen_ramp_t ramp;
/// fix16_screen_plane_table_ramp_calc(&ramp, &depth, 7, shift);
/// @endcode
static inline void
fix16_screen_plane_table_ramp_calc(fix16_screen_ramp_t *ramp, const fix16_screen_depth_t *depth, uint32_t one_shift,
    int32_t shift)
{
	const uint32_t bits = (uint32_t)((int32_t)(one_shift + FIX16_SCREEN_PLANE_ONE_SHIFT) + shift);

	ramp->start = fix16_screen_plane_number(depth->start, bits, depth->distance);
	ramp->line = fix16_screen_plane_number(depth->line, bits, depth->distance);
	ramp->dot = fix16_screen_plane_number(depth->dot, bits, depth->distance);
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
