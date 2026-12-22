/**
 *    Name:         uint64.c
 *    Description:  The integer square root of a 64-bit value (#585): uint64.h
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     21-12-2026 (0.2.0: by products from a guess instead of a bit a step, the same root, #927)
 *    Author:       Sebastian Toyos
 *
 *    Plain C, with no SH-2 instruction of its own: the PC's checks of libsgl (sgl_list.py, sgl_registers.py,
 *    sgl_math_records.py with --cc) build it as it is.
 *
 *    How. The value is shifted left by an even count until it is N, 2^62 or more: the root of N shifted right by half
 *    the count is the root of the value, exactly. With x = N / 2^64, from 1/4 up to 1:
 *    - a parabola in x's first 32 bits gives 1 / sqrt(x) within 2.41 %, the least a parabola can reach over that range;
 *    - two steps of Newton, y (3 - x y y) / 2, leave 1.2 parts in a million, always under;
 *    - x y is then the root within 5000 units of 2^32, under it, and what is left of N times y / 2 is the distance to
 *      it, which the square of 5000 over 2^33 and the cut of the product leave less than two short;
 *    - so the root is that one or the next, and what is left of N says which.
 *    No division, so it doesn't touch the division unit and an interrupt handler may call it.
 *
 *    sdk/tests/uint64_sqrt_all.py proves it for every 64-bit value. 159 cycles a call for the 904 of the one before, on
 *    values of 64 bits (native emulator, 21-12-2026).
 */

#include <gamemath/uint64.h>

/* The parabola C0 - (C1 - C2 x) x, in units of 2^-30: 2.6708354, 3.2853566 and 1.6385679. */
#define ROOT_GUESS_C0			2867787668U
#define ROOT_GUESS_C1			3527624620U
#define ROOT_GUESS_C2			1759398788U

/* Newton's 3 in units of 2^-28, two units under: with 3 itself the cuts of the products can leave y over 1 / sqrt(x),
 * and at x = 1/4 y would be the 2 that its word doesn't hold. */
#define ROOT_NEWTON_THREE		(0x30000000U - 2U)

/* The high word of N holds bit 30 or 31. */
#define ROOT_SCALED_MIN			0x40000000U

static inline uint32_t
_high_product(uint32_t a, uint32_t b)
{
	return (uint32_t)(((uint64_t)a * b) >> 32);
}

/* y (3 - x y y), twice the step's result, in units of 2^-28, from y in units of 2^-30 and x in units of 2^-32. */
static inline uint32_t
_newton_doubled(uint32_t y, uint32_t x)
{
	const uint32_t square = _high_product(y, y);

	return _high_product(y, (ROOT_NEWTON_THREE - _high_product(square, x)) << 2);
}

uint32_t
uint64_sqrt(uint64_t value)
{
	uint32_t high = (uint32_t)(value >> 32);
	uint32_t low = (uint32_t)value;
	uint32_t half_shift = 0;

	/* N, the value shifted: a word at a time, as the SH-2 has no shift of 64 bits. */
	if (high == 0) {
		if (low == 0) {
			return 0;
		}

		high = low;
		low = 0;
		half_shift = 16;
	}

	if (high < ROOT_SCALED_MIN) {
		if (high < (1U << 16)) {
			high = (high << 16) | (low >> 16);
			low <<= 16;
			half_shift += 8;
		}

		if (high < (1U << 24)) {
			high = (high << 8) | (low >> 24);
			low <<= 8;
			half_shift += 4;
		}

		if (high < (1U << 28)) {
			high = (high << 4) | (low >> 28);
			low <<= 4;
			half_shift += 2;
		}

		if (high < (1U << 30)) {
			high = (high << 2) | (low >> 30);
			low <<= 2;
			half_shift += 1;
		}
	}

	const uint64_t scaled = ((uint64_t)high << 32) | low;

	uint32_t y = ROOT_GUESS_C0 - _high_product(high, ROOT_GUESS_C1 - _high_product(high, ROOT_GUESS_C2));

	y = _newton_doubled(y, high) << 1;	/* in units of 2^-30 */
	y = _newton_doubled(y, high) << 2;	/* in units of 2^-31 */

	uint32_t root = _high_product(high, y) << 1;
	uint64_t rest = scaled - ((uint64_t)root * root);

	/* rest is under 2 x 2^32 x 5000, which is under 2^48. */
	root += _high_product((uint32_t)(rest >> 16), y) >> 16;
	rest = scaled - ((uint64_t)root * root);

	if (rest > ((uint64_t)root << 1)) {
		root++;
	}

	return (root >> half_shift);
}
