/**
 *    Name:         shapes.c
 *    Description:  fix16_div_const in C by each of the test's divisors, a function each (#1269): the disc calls them,
 *                  and fix16_div_const.py compiles this file at -O0, -Os and -O2 and reads what came out.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 */

#include <gamemath/fix16.h>

#include "divisors.h"

#define SHAPE(name, value)								\
	fix16_t __attribute__((noinline)) c_##name(fix16_t dividend);			\
											\
	fix16_t										\
	c_##name(fix16_t dividend)							\
	{										\
		return fix16_div_const(dividend, FIX16(value));				\
	}

DIVISORS(SHAPE)

/* A dividend that is itself a division by a constant, and an enum and a #define for divisors */
#define NEST_DIVISOR FIX16(3.0)

enum {
	NEST_SECOND = 0x28000 /* 2.5 */
};

fix16_t __attribute__((noinline)) c_nest(fix16_t dividend);

fix16_t
c_nest(fix16_t dividend)
{
	return fix16_div_const(fix16_div_const(dividend, NEST_DIVISOR), NEST_SECOND);
}
