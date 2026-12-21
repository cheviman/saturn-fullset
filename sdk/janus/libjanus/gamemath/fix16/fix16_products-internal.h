/**
 *    Name:         fix16_products-internal.h
 *    Description:  The exact sum of two fix16 products, floored once (#927): what a matrix product's element is when its
 *                  third product is by 0. Private to gamemath: not installed.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Plain C, and fix16_t the includer's, from gamemath's own header or from the PC's stand-in (sdk/tests/gamemath_host),
 *    since files that build on the PC as they are use it, where Janus's sys/cdefs.h isn't either. GCC makes it two dmuls.l, clrt, two addc and one xtrct: 16
 *    cycles from registers, where three mac.l from memory take 16 besides the words' way there.
 */

#ifndef _JANUS_GAMEMATH_FIX16_PRODUCTS_INTERNAL_H_
#define _JANUS_GAMEMATH_FIX16_PRODUCTS_INTERNAL_H_

#include <stdint.h>

#define FIX16_PRODUCTS_SHIFT            16

/* a0 * b0 + a1 * b1, the 64-bit sum kept modulo 2^64 and its bits 16 to 47 taken, as fix16_vec3_inline_dot's mac.l. */
static inline fix16_t
__fix16_products_sum(fix16_t a0, fix16_t b0, fix16_t a1, fix16_t b1)
{
	const uint64_t sum = (uint64_t)((int64_t)a0 * (int64_t)b0) + (uint64_t)((int64_t)a1 * (int64_t)b1);

	return (fix16_t)(uint32_t)(sum >> FIX16_PRODUCTS_SHIFT);
}

#endif /* !_JANUS_GAMEMATH_FIX16_PRODUCTS_INTERNAL_H_ */
