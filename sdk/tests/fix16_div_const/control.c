/**
 *    Name:         control.c
 *    Description:  The control of fix16_div_const.py's reading of the object code (#1269): a division that calls
 *                  libgcc and one by the division unit, which the reading must find.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 */

#include <cpu/divu.h>

#include <gamemath/fix16.h>

int libgcc_division(int dividend, int divisor);
fix16_t unit_division(fix16_t dividend, fix16_t divisor);

int
libgcc_division(int dividend, int divisor)
{
	return dividend / divisor;
}

fix16_t
unit_division(fix16_t dividend, fix16_t divisor)
{
	cpu_divu_fix16_set(dividend, divisor);

	return (fix16_t)cpu_divu_quotient_get();
}
