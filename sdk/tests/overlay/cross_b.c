/**
 *    Name:         cross_b.c
 *    Description:  The overlay test's overlay CROSSB (#905), whose function CROSSA calls.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern uint32_t cross_b_run(uint32_t x);

uint32_t
cross_b_run(uint32_t x)
{
	return x * 3;
}
