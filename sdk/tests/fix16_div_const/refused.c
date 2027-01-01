/**
 *    Name:         refused.c
 *    Description:  Divisors fix16_div_const refuses in C (#1269), one by each REFUSED_CASE, and case 0, which builds:
 *                  fix16_div_const.py compiles each at -O0, -Os and -O2 and takes no disc from it.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 */

#include <gamemath/fix16.h>

extern fix16_t variable;

fix16_t refused(fix16_t dividend, fix16_t divisor);

fix16_t
refused(fix16_t dividend, fix16_t divisor)
{
#if REFUSED_CASE == 0
	(void)divisor;
	return fix16_div_const(dividend, FIX16(3.0));
#elif REFUSED_CASE == 1
	(void)divisor;
	return fix16_div_const(dividend, variable);
#elif REFUSED_CASE == 2
	return fix16_div_const(dividend, divisor);
#elif REFUSED_CASE == 3
	/* A const variable is no constant expression in C */
	(void)divisor;
	const fix16_t held = FIX16(3.0);
	return fix16_div_const(dividend, held);
#elif REFUSED_CASE == 4
	(void)divisor;
	return fix16_div_const(dividend, FIX16(0.0));
#endif
}
