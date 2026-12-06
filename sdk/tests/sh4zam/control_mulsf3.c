/**
 *    Name:         control_mulsf3.c
 *    Description:  sh4zam's control on the Saturn (#96): every float product one unit in the last place off, so
 *                  the scalar suite, which checks products against exact values, must fail
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The SH-2 has no FPU: a float product is libgcc's __mulsf3, linked from libgcc.a only when the program
 *    doesn't define it. This one does: the product is worked out in double (__muldf3, rounded once to float as
 *    __mulsf3 rounds it) and then its last mantissa bit is flipped, so every product sh4zam and cglm take is one
 *    unit in the last place off. sdk/tests/sh4zam.py checks with nm that the program's __mulsf3 is this one.
 */

#include <stdint.h>
#include <string.h>

// __used: only code generated after LTO (the soft-float calls) names it, so LTO would drop it otherwise, as
// tests/libgimbal/clock_gap.c's functions.
__attribute__((used)) float
__mulsf3(float a, float b)
{
	// Through a volatile: GCC knows a double product of two floats rounds to the float product, and narrowed
	// (float)((double)a * (double)b) back into a float product, that is a call to this function (the first run
	// overflowed the stack, 05-12-2026).
	volatile double wide_a = (double)a;
	float product = (float)(wide_a * (double)b);
	uint32_t bits;

	memcpy(&bits, &product, sizeof(bits));

	// Zero, the infinities and the NaNs stay as they are: flipping their last bit would make another kind of
	// value, not a product that is off by one unit.
	if ((bits & 0x7FFFFFFFUL) != 0 && (bits & 0x7F800000UL) != 0x7F800000UL) {
		bits ^= 1UL;
	}

	memcpy(&product, &bits, sizeof(product));

	return product;
}
