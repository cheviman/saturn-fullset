/**
 *    Name:         pc.c
 *    Description:  gamemath's vector lengths and the root of a 64-bit squared length on the PC (#1270): the library's
 *                  own files, built for the PC, against the integer root; fix16_vec_length.py runs it.
 *    Version:      0.1.0
 *    Created:      01-01-2027
 *    Modified:     01-01-2027
 *    Author:       Sebastian Toyos
 *
 *    Three modes, every number decimal:
 *    - root <first> <count>: __fix16_sqrt_wide for the V of first + count (V in [2^30, 2^32), M = V * 2^32 + low and
 *      n = M / 4, so that its shift of 2 gives V back), with low at both ends of its word and at one value of the
 *      generator. Prints "<values> <wrong>" and the first wrong one.
 *    - edges <seed> <count>: the same root for count n of every width from 32 to 62 bits, and around count squares.
 *      Prints as root does.
 *    - length <dim> <seed> <count> <before|library>: count vectors of 2, 3 or 4 components in each range of length,
 *      the library's length (or, "before", the one before #1270 in its place) against the exact root of the 64-bit sum
 *      of the squares and against the one before. Prints, for each range, "range <i> <count> <before> <library>
 *      <wrong> <changed> <worse>": the largest error of each against the exact length, in steps (the exact length past
 *      fix16's largest is that value), the results that are not the exact root's floor with a component of 32.0 or more,
 *      the ones with every component under 32.0 that differ from before, and how many of the latter gave a different
 *      error. Then "wrong x y z w got want" for the first wrong one.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "before.h"

#include "fix16_sqrt-internal.h"

#define RANGES          6

/* The lengths' ranges in steps: under 1.0, to 32.0, to 181.0, to 1000.0, to 32767.0, and past it. */
static const double _edges[RANGES + 1] = {
	1.0, 65536.0, 32.0 * 65536.0, 181.0 * 65536.0, 1000.0 * 65536.0, 32767.0 * 65536.0, 65536.0 * 65536.0
};

static uint64_t _state;

static uint64_t
_random(void)
{
	/* splitmix64 */
	uint64_t z = (_state += UINT64_C(0x9E3779B97F4A7C15));

	z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
	z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);

	return z ^ (z >> 31);
}

static double
_random_unit(void)
{
	return (double)(_random() >> 11) / 9007199254740992.0;
}

/* Whether root is floor(sqrt(n)). */
static int
_is_root(uint32_t root, uint64_t n)
{
	const uint64_t r = root;

	return ((r * r) <= n) && (((r + 1) * (r + 1)) > n);
}

static uint64_t _values;
static uint64_t _wrong;
static uint64_t _wrong_n;
static uint32_t _wrong_root;

static void
_check_root(uint64_t n)
{
	const uint32_t got = __fix16_sqrt_wide(n);

	_values++;

	if (!_is_root(got, n)) {
		if (_wrong == 0) {
			_wrong_n = n;
			_wrong_root = got;
		}

		_wrong++;
	}
}

static void
_report_roots(void)
{
	printf("%llu %llu\n", (unsigned long long)_values, (unsigned long long)_wrong);

	if (_wrong != 0) {
		printf("%016llX: %08X\n", (unsigned long long)_wrong_n, _wrong_root);
	}
}

static void
_roots_every_v(uint64_t first, uint64_t count)
{
	for (uint64_t v = first; v < (first + count); v++) {
		const uint64_t high = v << 32;

		_check_root(high >> 2);
		_check_root((high | UINT64_C(0xFFFFFFFC)) >> 2);
		_check_root((high | (uint32_t)(_random() & 0xFFFFFFFCU)) >> 2);
	}
}

static void
_roots_edges(uint64_t count)
{
	for (uint32_t width = 33; width <= 62; width++) {
		const uint64_t base = UINT64_C(1) << (width - 1);

		_check_root(base);
		_check_root((base << 1) - 1);

		for (uint64_t i = 0; i < count; i++) {
			_check_root(base | (_random() & (base - 1)));
		}
	}

	for (uint64_t i = 0; i < count; i++) {
		/* A square from 2^32 up to under 2^62, its root of every width, and its neighbours. */
		uint64_t root = (UINT64_C(1) << (16 + (i % 15))) | (_random() & ((UINT64_C(1) << (16 + (i % 15))) - 1));
		const uint64_t square = root * root;

		_check_root(square);
		/* The function takes 2^32 and up. */
		if (square > (UINT64_C(1) << 32)) {
			_check_root(square - 1);
		}
		_check_root(square + 1);
		_check_root(square + (root << 1));
	}

	_check_root(UINT64_C(1) << 32);
	_check_root((UINT64_C(1) << 62) - 1);
}

/* The exact floor of the length, fix16's largest past it: the sum of four squares of -32768.0 is 2^64. */
static int32_t
_exact_floor(const fix16_t *v, int dim, double *real)
{
	unsigned __int128 sum = 0;

	for (int i = 0; i < dim; i++) {
		const int64_t c = v[i];

		sum += (unsigned __int128)(c * c);
	}

	const long double root = sqrtl((long double)sum);

	*real = (double)root;

	if (sum >= ((unsigned __int128)1 << 62)) {
		*real = (double)INT32_MAX;

		return INT32_MAX;
	}

	uint64_t floor_root = (uint64_t)root;

	while ((floor_root * floor_root) > (uint64_t)sum) {
		floor_root--;
	}
	while (((floor_root + 1) * (floor_root + 1)) <= (uint64_t)sum) {
		floor_root++;
	}

	return (int32_t)floor_root;
}

static void
_vector_make(fix16_t *v, int dim, int range, uint64_t index)
{
	/* The length, as likely in each power of two of the range. */
	const double low = _edges[range];
	const double length = low * pow(_edges[range + 1] / low, _random_unit());
	double direction[4];
	double norm = 0.0;

	for (int i = 0; i < dim; i++) {
		direction[i] = (2.0 * _random_unit()) - 1.0;

		/* One in eight along an axis or a pair of them. */
		if (((index & 7) == 0) && (i > (int)((index >> 3) & 1))) {
			direction[i] = 0.0;
		}

		norm += direction[i] * direction[i];
	}

	norm = sqrt(norm);

	/* Every other vector with the low bits the scale before #1270 drops all at one: its worst case. */
	double largest = 0.0;

	for (int i = 0; i < dim; i++) {
		const double c = (length * direction[i]) / ((norm > 0.0) ? norm : 1.0);

		if (fabs(c) > largest) {
			largest = fabs(c);
		}

		double rounded = floor(fabs(c) + 0.5);

		if (rounded > 2147483647.0) {
			rounded = 2147483647.0;
		}

		v[i] = (fix16_t)((c < 0.0) ? -(int64_t)rounded : (int64_t)rounded);
	}

	if (((index & 1) != 0) && (largest >= 2097152.0)) {
		uint32_t dropped = 1;

		while (largest >= ((double)dropped * 2097152.0)) {
			dropped <<= 1;
		}

		for (int i = 0; i < dim; i++) {
			uint32_t magnitude = __fix16_vec_magnitude(v[i]) | (dropped - 1);

			if (magnitude > (uint32_t)INT32_MAX) {
				magnitude = (uint32_t)INT32_MAX;
			}

			v[i] = (fix16_t)((v[i] < 0) ? -(int32_t)magnitude : (int32_t)magnitude);
		}
	}
}

static fix16_t
_library_length(const fix16_t *v, int dim)
{
	if (dim == 2) {
		const fix16_vec2_t a = { .x = v[0], .y = v[1] };

		return fix16_vec2_length(&a);
	}

	if (dim == 3) {
		const fix16_vec3_t a = { .x = v[0], .y = v[1], .z = v[2] };

		return fix16_vec3_length(&a);
	}

	const fix16_vec4_t a = { .x = v[0], .y = v[1], .z = v[2], .w = v[3] };

	return fix16_vec4_length(&a);
}

static fix16_t
_before_length(const fix16_t *v, int dim)
{
	if (dim == 2) {
		const fix16_vec2_t a = { .x = v[0], .y = v[1] };

		return _before_vec2_length(&a);
	}

	if (dim == 3) {
		const fix16_vec3_t a = { .x = v[0], .y = v[1], .z = v[2] };

		return _before_vec3_length(&a);
	}

	const fix16_vec4_t a = { .x = v[0], .y = v[1], .z = v[2], .w = v[3] };

	return _before_vec4_length(&a);
}

static void
_lengths(int dim, uint64_t count, int use_before)
{
	/* Each end of fix16 with each component count, before the generator's. */
	static const fix16_t named[][4] = {
		{ INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN },
		{ INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX },
		{ INT32_MIN, 0, 0, 0 },
		{ 0x00200000, 0, 0, 0 },
		{ 0x001FFFFF, 0x001FFFFF, 0x001FFFFF, 0x001FFFFF },
		{ 0x40000000, 0x40000000, 0, 0 },
		{ 0x00300000, 0x00400000, 0, 0 },
		{ 1, 0, 0, 0 },
		{ 0, 0, 0, 0 },
	};
	const uint64_t named_count = sizeof(named) / sizeof(named[0]);

	for (int range = 0; range < RANGES; range++) {
		double before_worst = 0.0;
		double library_worst = 0.0;
		uint64_t wrong = 0;
		uint64_t changed = 0;
		uint64_t checked = 0;
		fix16_t first[4] = { 0, 0, 0, 0 };
		int32_t first_got = 0;
		int32_t first_want = 0;

		for (uint64_t i = 0; i < (count + named_count); i++) {
			fix16_t v[4] = { 0, 0, 0, 0 };

			if (i < named_count) {
				if (range != 0) {
					continue;
				}
				memcpy(v, named[i], sizeof(v));
			} else {
				_vector_make(v, dim, range, i);
			}

			double real;
			const int32_t floor_root = _exact_floor(v, dim, &real);
			const int32_t before = _before_length(v, dim);
			const int32_t got = use_before ? before : _library_length(v, dim);
			uint32_t largest = 0;

			for (int k = 0; k < dim; k++) {
				largest |= __fix16_vec_magnitude(v[k]);
			}

			checked++;

			/* The named ones of other ranges count for nothing in this range's figure. */
			if (i >= named_count) {
				const double before_error = fabs((double)before - real);
				const double library_error = fabs((double)got - real);

				before_worst = (before_error > before_worst) ? before_error : before_worst;
				library_worst = (library_error > library_worst) ? library_error : library_worst;
			}

			if (largest >= FIX16_VEC_SCALED_LIMIT) {
				if (got != floor_root) {
					if (wrong == 0) {
						memcpy(first, v, sizeof(first));
						first_got = got;
						first_want = floor_root;
					}
					wrong++;
				}
			} else if (got != before) {
				changed++;
			}
		}

		printf("range %d %llu %.4f %.4f %llu %llu\n", range, (unsigned long long)checked, before_worst,
		    library_worst, (unsigned long long)wrong, (unsigned long long)changed);

		if (wrong != 0) {
			printf("wrong %08X %08X %08X %08X %08X %08X\n", (unsigned)first[0], (unsigned)first[1],
			    (unsigned)first[2], (unsigned)first[3], (unsigned)first_got, (unsigned)first_want);
		}
	}
}

int
main(int argc, char **argv)
{
	if (argc < 4) {
		return 2;
	}

	if (strcmp(argv[1], "root") == 0) {
		const uint64_t first = strtoull(argv[2], NULL, 10);

		_state = first;
		_roots_every_v(first, strtoull(argv[3], NULL, 10));
		_report_roots();
	} else if (strcmp(argv[1], "edges") == 0) {
		_state = strtoull(argv[2], NULL, 10);
		_roots_edges(strtoull(argv[3], NULL, 10));
		_report_roots();
	} else if ((strcmp(argv[1], "length") == 0) && (argc == 6)) {
		_state = strtoull(argv[3], NULL, 10);
		_lengths(atoi(argv[2]), strtoull(argv[4], NULL, 10), strcmp(argv[5], "before") == 0);
	} else {
		return 2;
	}

	return 0;
}
