/**
 *    Name:         fix16_sqrt.c
 *    Description:  The square root of a fix16 (#927): the value scaled by a power of 4 into [2^30, 2^32), the root of
 *                  fix16_sqrt-internal.h, and the scale taken off. The table of first guesses, from gen_sqrt.py
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    It replaces libyaul's bit by bit loop (Christophe Meessen's, 23 steps, exact since #301) and gives the same bits:
 *    the floor of the exact root for every 32-bit value read as unsigned, so every fix16 from 0 to 0x7FFFFFFF, and a
 *    negative fix16 as its value plus 65536.0 (fix16.h).
 *
 *    Plain C, so sdk/tests/fix16_sqrt_all.py builds it on the PC as it is and compares it with the integer root for all
 *    the 2^32 values.
 */

#include <gamemath/fix16.h>

#include "fix16_sqrt-internal.h"

#include "fix16_sqrt.inc"

/* The root of a fix16 is the integer root of its raw value << 16. The value times 2^2k has a root 2^k times as large,
 * and the floor of that over 2^k is the value's own floor. The SH-2 has no count of leading zeros and shifts by 1, 2, 8
 * and 16 bits only (SH7604 Hardware Manual, table 2.15, p.38), so k is found by halves, four tests, and kept as
 * 2^(31 - k): the last shift, right by k, is then one product's high word, (2 * root) * 2^(31 - k) / 2^32, and not
 * libgcc's shift by a count (#627). */
#define SQRT_SCALE_ONE                  0x80000000UL
#define SQRT_UNDER_16                   0x00010000UL
#define SQRT_UNDER_24                   0x01000000UL
#define SQRT_UNDER_28                   0x10000000UL
#define SQRT_UNDER_30                   0x40000000UL

//ok, 21-12-2026
fix16_t
fix16_sqrt(fix16_t value)
{
	uint32_t v = (uint32_t)value;
	uint32_t scale = SQRT_SCALE_ONE;

	if (v < SQRT_UNDER_16) {
		if (v == 0) {
			return 0;
		}

		v <<= 16;
		scale >>= 8;
	}

	if (v < SQRT_UNDER_24) {
		v <<= 8;
		scale >>= 4;
	}

	if (v < SQRT_UNDER_28) {
		v <<= 4;
		scale >>= 2;
	}

	if (v < SQRT_UNDER_30) {
		v <<= 2;
		scale >>= 1;
	}

	return (fix16_t)__fix16_sqrt_high_mul(__fix16_sqrt_scaled(v) << 1, scale);
}
