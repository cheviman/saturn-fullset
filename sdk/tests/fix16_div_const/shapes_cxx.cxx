/**
 *    Name:         shapes_cxx.cxx
 *    Description:  fix16_div_const in C++ by each of the test's divisors, a function each (#1269): the disc calls them,
 *                  and fix16_div_const.py compiles this file at -O0, -Os and -O2 and reads what came out.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 */

#include <gamemath/fix16.h>

#include "divisors.h"

#define SHAPE(name, value)								\
	extern "C" fix16_t __attribute__((noinline)) cxx_##name(fix16_t dividend);	\
											\
	fix16_t										\
	cxx_##name(fix16_t dividend)							\
	{										\
		return fix16_div_const(dividend, FIX16(value));				\
	}

DIVISORS(SHAPE)

/* A constexpr variable for a divisor, and a division by a constant for a dividend */
constexpr fix16_t nest_divisor = 3.0_fp;

extern "C" fix16_t __attribute__((noinline)) cxx_nest(fix16_t dividend);

fix16_t
cxx_nest(fix16_t dividend)
{
	return fix16_div_const(fix16_div_const(dividend, nest_divisor), 2.5_fp);
}
