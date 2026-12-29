/**
 *    Name:         mix_b.cpp
 *    Description:  The overlay test's overlay MIXB (#1167): C++ and assembly, whose object ld -r makes with its COMDAT groups
 *                  open.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include "mix_test.h"

extern "C" uint32_t mix_b_asm(uint32_t x);

static uint32_t _count = MIX_TEST_B_COUNT;

uint32_t
mixb_run(uint32_t x)
{
	_count++;

	return overlay_test_mix(mix_b_asm(x), _count);
}
