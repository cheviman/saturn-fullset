/**
 *    Name:         main.c
 *    Description:  gamemath's uint64_sqrt on the PC (#927): the library's own file, built for the PC, against the integer
 *                  root at the ends of every stretch of 64-bit values: uint64_sqrt_all.py runs the ranges
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    uint64_sqrt_all <first> <count>, both decimal: the values whose high word is first to first + count - 1. It cuts
 *    them in stretches where neither the high word nor the right root changes, and compares the first and the last value
 *    of each. uint64_sqrt_all.py says why the two ends are enough.
 *
 *    uint64_sqrt_all widths <count>: for each width of the value, 0 to 64 bits, count values of it from a fixed
 *    sequence, and for each the square of its root and the value before that square.
 *
 *    Prints "<values> <wrong>" and, when one is wrong, the first with its root and the right one. The right one is the
 *    largest r with r * r <= value: found bit by bit, and from there kept by adding 1 at the next square.
 */

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gamemath/uint64.h>

static uint64_t _count;
static uint64_t _wrong;
static uint64_t _wrong_value;
static uint32_t _wrong_root;
static uint64_t _wrong_right;

static uint64_t
_integer_root(uint64_t n)
{
	uint64_t root = 0;

	for (uint64_t bit = UINT64_C(1) << 31; bit != 0; bit >>= 1) {
		if (((root | bit) * (root | bit)) <= n) {
			root |= bit;
		}
	}

	return root;
}

static inline void
_check(uint64_t value, uint64_t right)
{
	const uint32_t got = uint64_sqrt(value);

	_count++;

	if (got != right) {
		if (_wrong == 0) {
			_wrong_value = value;
			_wrong_root = got;
			_wrong_right = right;
		}

		_wrong++;
	}
}

static void
_check_stretches(uint64_t first, uint64_t count)
{
	uint64_t root = _integer_root(first << 32);

	for (uint64_t high = first; high < (first + count); high++) {
		const uint64_t block_last = (high << 32) | UINT32_MAX;

		uint64_t value = high << 32;

		for (;;) {
			/* The last value with this root: r r + 2 r, which is 2^64 - 1 for the highest root. */
			const uint64_t root_last = (root * root) + (2 * root);
			const uint64_t last = (root_last < block_last) ? root_last : block_last;

			_check(value, root);
			_check(last, root);

			if (last == root_last) {
				root++;
			}

			if (last == block_last) {
				break;
			}

			value = last + 1;
		}
	}
}

static void
_check_widths(uint64_t count)
{
	/* Knuth's 64-bit linear congruential sequence; its high bits are the ones used. */
	uint64_t state = 927;

	_check(0, 0);

	for (uint32_t width = 1; width <= 64; width++) {
		for (uint64_t i = 0; i < count; i++) {
			state = (state * UINT64_C(6364136223846793005)) + UINT64_C(1442695040888963407);

			const uint64_t value = ((state | (UINT64_C(1) << 63)) >> (64 - width));
			const uint64_t root = _integer_root(value);

			_check(value, root);
			_check(root * root, root);
			_check((root * root) - 1, root - 1);
		}
	}
}

int
main(int argc, char **argv)
{
	if (argc != 3) {
		return 2;
	}

	const uint64_t count = strtoull(argv[2], NULL, 10);

	if (strcmp(argv[1], "widths") == 0) {
		_check_widths(count);
	} else {
		_check_stretches(strtoull(argv[1], NULL, 10), count);
	}

	printf("%" PRIu64 " %" PRIu64 "\n", _count, _wrong);

	if (_wrong != 0) {
		printf("%016" PRIX64 ": %08" PRIX32 ", not %08" PRIX64 "\n", _wrong_value, _wrong_root, _wrong_right);
	}

	return 0;
}
