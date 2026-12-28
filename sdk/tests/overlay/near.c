/**
 *    Name:         near.c
 *    Description:  sdk/tests/overlay's NEAR (#1119): an overlay that calls one of another region, ALPHA, which the link
 *                  lets it do and the program answers for being in.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include "overlay_test.h"

extern uint32_t near_run(uint32_t x);

uint32_t
near_run(uint32_t x)
{
	return alpha_run(x) + 1;
}
