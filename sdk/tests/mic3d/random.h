/**
 *    Name:         random.h
 *    Description:  The random numbers of cull.c and hide.c (#870, #702): xorshift32 from a seed, so a step is the same
 *                  on every run.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MIC3D_TEST_RANDOM_H
#define MIC3D_TEST_RANDOM_H

#include <stdint.h>

#include <gamemath/fix16.h>

static uint32_t _random_state;

static inline void
random_seed(uint32_t seed)
{
	_random_state = seed;
}

static inline uint32_t
random_next(void)
{
	uint32_t x = _random_state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_random_state = x;

	return x;
}

// A fix16 from least to most, in fix16: 256 steps of a unit are enough, and the product fits 32 bits.
static inline fix16_t
random_fix16(int32_t least, int32_t most)
{
	const uint32_t span = (uint32_t)(most - least) >> 8;

	return least + (fix16_t)((uint32_t)(((uint64_t)random_next() * span) >> 32) << 8);
}

#endif /* !MIC3D_TEST_RANDOM_H */
