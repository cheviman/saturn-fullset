/**
 *    Name:         uint64.c
 *    Description:  The integer square root of a 64-bit value (#585): uint64.h
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Plain C, with no SH-2 instruction of its own: the PC's checks of libsgl (sgl_list.py, sgl_registers.py,
 *    sgl_math_records.py with --cc) build it as it is.
 */

#include <gamemath/uint64.h>

/* The highest power of 4 a 64-bit value holds: the first bit the root's search tries. */
#define UINT64_SQRT_TOP_BIT	((uint64_t)1 << 62)

uint32_t
uint64_sqrt(uint64_t value)
{
	uint64_t remainder = value;
	uint64_t root = 0;
	uint64_t bit = UINT64_SQRT_TOP_BIT;

	while (bit > remainder) {
		bit >>= 2;
	}

	/* root holds the root found so far shifted left by the bits still to find; each step tries the next bit. */
	while (bit != 0) {
		const uint64_t candidate = root + bit;

		root >>= 1;
		if (remainder >= candidate) {
			remainder -= candidate;
			root += bit;
		}

		bit >>= 2;
	}

	return (uint32_t)root;
}
