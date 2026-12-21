/**
 *    Name:         cross_a.c
 *    Description:  The overlay test's overlay CROSSA (#905): calls CROSSB's function, which a link of overlays refuses:
 *                  the two take turns in one region, so when this one runs that one isn't there.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern uint32_t cross_a_run(uint32_t x);
extern uint32_t cross_b_run(uint32_t x);

uint32_t
cross_a_run(uint32_t x)
{
	return cross_b_run(x) + 1;
}
