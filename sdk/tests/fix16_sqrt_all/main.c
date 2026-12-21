/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_sqrt on the PC (#927): the library's own file, built for the PC, against the integer
 *                  root for a range of 32-bit values: fix16_sqrt_all.py runs the ranges that cover all of them
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    fix16_sqrt_all <first> <count>, both decimal: prints "<values> <wrong>" and, when one is wrong, the first with its
 *    root and the right one. The right one is the largest r with r * r <= value << 16, in 64-bit integers: found bit by
 *    bit for the first value, and from there kept by adding 1 while the next square fits.
 */

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <gamemath/fix16.h>

/* fix16.h's, which the stand-in of the PC (sdk/tests/vdp2/host) doesn't have. */
extern fix16_t fix16_sqrt(fix16_t value);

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

int
main(int argc, char **argv)
{
	if (argc != 3) {
		return 2;
	}

	const uint64_t first = strtoull(argv[1], NULL, 10);
	const uint64_t count = strtoull(argv[2], NULL, 10);

	uint64_t root = _integer_root(first << 16);
	uint64_t wrong = 0;
	uint32_t wrong_value = 0;
	uint32_t wrong_root = 0;
	uint64_t wrong_right = 0;

	for (uint64_t value = first; value < (first + count); value++) {
		const uint64_t n = value << 16;

		while (((root + 1) * (root + 1)) <= n) {
			root++;
		}

		const uint32_t got = (uint32_t)fix16_sqrt((fix16_t)(uint32_t)value);

		if (got != root) {
			if (wrong == 0) {
				wrong_value = (uint32_t)value;
				wrong_root = got;
				wrong_right = root;
			}

			wrong++;
		}
	}

	printf("%" PRIu64 " %" PRIu64 "\n", count, wrong);

	if (wrong != 0) {
		printf("%08" PRIX32 ": %08" PRIX32 ", not %08" PRIX64 "\n", wrong_value, wrong_root, wrong_right);
	}

	return 0;
}
