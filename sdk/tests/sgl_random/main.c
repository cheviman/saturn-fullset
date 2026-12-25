/**
 *    Name:         main.c
 *    Description:  slRandom's test program (#774): what it returns before slInitSystem, right after it, and in
 *                  400000 calls in a row, as the measurement of spec/sgl/sprite.md ("slRandom") made them
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    TEST_EARLY calls, slInitSystem, one call, TEST_SYNCHS slSynch, and then the row, as its first TEST_FIRST values, an
 *    FNV-1a hash of each TEST_BLOCK of them, and the place of each 1.0. sdk/tests/sgl_random.py works the same lines
 *    out of sprite.md's rule.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "sl_def.h"

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits). */
#define TEST_TV_320X224	0
#define TEST_EARLY	3
#define TEST_SYNCHS	8
#define TEST_CALLS	400000
#define TEST_FIRST	6
#define TEST_BLOCK	4000
/* 1.0 in 16.16 */
#define TEST_ONE	0x00010000U

#define FNV_OFFSET	UINT32_C(2166136261)
#define FNV_PRIME	UINT32_C(16777619)

static TEXTURE _textures[1];

int
main(void)
{
	FIXED early[TEST_EARLY];

	for (uint32_t k = 0; k < TEST_EARLY; k++) {
		early[k] = slRandom();
	}

	slInitSystem(TEST_TV_320X224, _textures, 1);

	const FIXED after = slRandom();

	for (uint32_t k = 0; k < TEST_EARLY; k++) {
		printf("early %lu %08lx\n", (unsigned long)k, (unsigned long)early[k]);
	}
	printf("after %08lx\n", (unsigned long)after);

	for (uint32_t k = 0; k < TEST_SYNCHS; k++) {
		slSynch();
	}

	uint32_t hash = FNV_OFFSET;

	for (uint32_t k = 0; k < TEST_CALLS; k++) {
		const uint32_t value = (uint32_t)slRandom();

		if (k < TEST_FIRST) {
			printf("first %lu %08lx\n", (unsigned long)k, (unsigned long)value);
		}
		if (value == TEST_ONE) {
			printf("one %lu\n", (unsigned long)k);
		}
		hash = (hash ^ value) * FNV_PRIME;
		if (((k + 1) % TEST_BLOCK) == 0) {
			printf("block %lu %08lx\n", (unsigned long)(k / TEST_BLOCK), (unsigned long)hash);
			hash = FNV_OFFSET;
		}
	}
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
