/**
 *    Name:         divisors.h
 *    Description:  The divisors of the fix16_div_const test (#1269), one DIVISOR(name, value) each: the C and C++
 *                  functions, the disc's table and the PC's build all take this list.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    The first eight are #1269's. The rest reach what those don't: 1.0 and -1.0 (a dividend's own magnitude, and
 *    -32768.0 / -1.0, which wraps), 0.75 (a divisor under 1.0 whose odd part is 3), -2.5, the largest whole fix16
 *    and the smallest, one step (the largest quotients there are) and the largest fix16 there is (the largest odd
 *    part).
 */

#define DIVISORS(DIVISOR)								\
	DIVISOR(two,		2.0)							\
	DIVISOR(three,		3.0)							\
	DIVISOR(minus_three,	-3.0)							\
	DIVISOR(ten,		10.0)							\
	DIVISOR(d224,		224.0)							\
	DIVISOR(d320,		320.0)							\
	DIVISOR(two_half,	2.5)							\
	DIVISOR(tenth,		0.1)							\
	DIVISOR(one,		1.0)							\
	DIVISOR(minus_one,	-1.0)							\
	DIVISOR(three_quarters,	0.75)							\
	DIVISOR(minus_two_half,	-2.5)							\
	DIVISOR(whole_max,	32767.0)						\
	DIVISOR(whole_min,	-32768.0)						\
	DIVISOR(step,		0.0000152587890625)					\
	DIVISOR(largest,	32767.9999847412109375)
