/**
 *    Name:         delta.c
 *    Description:  The overlay test's big overlay, DELTA (#908): 64 KB of table, so its load takes many frames, which its
 *                  function reads whole.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include "overlay_test.h"

// OVERLAY_TEST_DELTA_WORDS words from OVERLAY_TEST_DELTA_WORD(0) on.
#define WORDS_4(i)	OVERLAY_TEST_DELTA_WORD(i), OVERLAY_TEST_DELTA_WORD((i) + 1), \
			OVERLAY_TEST_DELTA_WORD((i) + 2), OVERLAY_TEST_DELTA_WORD((i) + 3)
#define WORDS_16(i)	WORDS_4(i), WORDS_4((i) + 4), WORDS_4((i) + 8), WORDS_4((i) + 12)
#define WORDS_64(i)	WORDS_16(i), WORDS_16((i) + 16), WORDS_16((i) + 32), WORDS_16((i) + 48)
#define WORDS_256(i)	WORDS_64(i), WORDS_64((i) + 64), WORDS_64((i) + 128), WORDS_64((i) + 192)
#define WORDS_1024(i)	WORDS_256(i), WORDS_256((i) + 256), WORDS_256((i) + 512), WORDS_256((i) + 768)
#define WORDS_4096(i)	WORDS_1024(i), WORDS_1024((i) + 1024), WORDS_1024((i) + 2048), WORDS_1024((i) + 3072)

static const uint32_t _table[OVERLAY_TEST_DELTA_WORDS] = {
	WORDS_4096(0), WORDS_4096(4096), WORDS_4096(8192), WORDS_4096(12288)
};
static uint32_t _count = OVERLAY_TEST_DELTA_COUNT;
static uint32_t _sum;

uint32_t
delta_run(uint32_t x)
{
	uint32_t total = 0;

	for (uint32_t i = 0; i < OVERLAY_TEST_DELTA_WORDS; i++) {
		total += _table[i];
	}
	_count++;
	_sum += x;

	return overlay_test_mix(total, (_count << 16) | _sum);
}
