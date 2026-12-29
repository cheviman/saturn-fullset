/**
 *    Name:         mix_a.c
 *    Description:  The overlay test's overlay MIXA (#1167): C and assembly.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "mix_test.h"

extern uint32_t mix_a_asm(uint32_t x);

static uint32_t _count = MIX_TEST_A_COUNT;

uint32_t
mixa_run(uint32_t x)
{
	_count++;

	return overlay_test_mix(mix_a_asm(x), _count);
}
