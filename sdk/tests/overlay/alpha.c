/**
 *    Name:         alpha.c
 *    Description:  The overlay test's overlay ALPHA (#905): a table in .rodata, a count in .data and a sum in .bss of
 *                  its own, and a call into the resident code.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include "overlay_test.h"

static const uint32_t _table[4] = OVERLAY_TEST_ALPHA_TABLE;
static uint32_t _count = OVERLAY_TEST_ALPHA_COUNT;
static uint32_t _sum;

uint32_t
alpha_run(uint32_t x)
{
	_count++;
	_sum += x;

	return overlay_test_mix(_table[x & 3], (_count << 16) | _sum);
}
