/**
 *    Name:         main.c
 *    Description:  gamemath's fix16_mat43_affine.h, the stack's start at a level, uint64_sqrt and fix16_div on the
 *                  SH-2 (#585): each case of cases.h goes through gamemath's function, and the program compares its
 *                  words with every set of results fix16_mat43_affine.py worked out (the header's rule first, then
 *                  each control's) and prints how many cases each set misses over the master's SCI
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     31-12-2026 (0.2.0: the inverse by elimination and its record of steps, #1254)
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A case gives TEST_OUT_WORDS words: a matrix's 12 (rotation rows x, y, z, then the translation, fix16_mat43_t's
 *    order) and the function's return, or a root or a quotient in word 0 and zeros after it. A run's line is
 *    "run <name> <cases> <sum> <set>=<misses> ...", the sum FNV-1a over the bytes of every word gamemath gave, high
 *    byte first, and a set's misses the cases where any of its words differs; the rule's first misses are
 *    "miss <run> <case> <word> <got> <want>".
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_mat43_affine.h>
#include <gamemath/fix16/fix16_mat43_stack.h>
#include <gamemath/uint64.h>

#define TEST_WORDS		12
#define TEST_ROT_WORDS		9
#define TEST_ARG_WORDS		8
#define TEST_OUT_WORDS		13
#define TEST_RETURN_WORD	12
#define TEST_MISSES_SHOWN	4

/* FNV-1a's 32-bit offset basis and prime. */
#define TEST_FNV_BASIS		0x811C9DC5UL
#define TEST_FNV_PRIME		0x01000193UL

/* What the stack's start fills its levels with first, so a level left unwritten shows. */
#define TEST_STACK_FILL		0xA5A5A5A5UL
/* The levels the start's cases may ask for. */
#define TEST_STACK_LEVELS	24

typedef struct {
	uint32_t m[TEST_WORDS];
	uint32_t arg[TEST_ARG_WORDS];
} test_case_t;

typedef void (*test_fn_t)(const test_case_t *tc, uint32_t *out);

typedef struct {
	const char *name;
	const uint32_t (*want)[TEST_OUT_WORDS];
} test_set_t;

typedef struct {
	const char *name;
	const test_case_t *cases;
	uint32_t count;
	test_fn_t fn;
	const test_set_t *sets;
	uint32_t set_count;
} test_run_t;

static void
_load(fix16_mat43_t *m, const uint32_t *w)
{
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		m->rotation.row[j].x = (fix16_t)w[(j * 3) + 0];
		m->rotation.row[j].y = (fix16_t)w[(j * 3) + 1];
		m->rotation.row[j].z = (fix16_t)w[(j * 3) + 2];
	}
	m->translation.x = (fix16_t)w[TEST_ROT_WORDS + 0];
	m->translation.y = (fix16_t)w[TEST_ROT_WORDS + 1];
	m->translation.z = (fix16_t)w[TEST_ROT_WORDS + 2];
}

static void
_store(uint32_t *w, const fix16_mat43_t *m)
{
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		w[(j * 3) + 0] = (uint32_t)m->rotation.row[j].x;
		w[(j * 3) + 1] = (uint32_t)m->rotation.row[j].y;
		w[(j * 3) + 2] = (uint32_t)m->rotation.row[j].z;
	}
	w[TEST_ROT_WORDS + 0] = (uint32_t)m->translation.x;
	w[TEST_ROT_WORDS + 1] = (uint32_t)m->translation.y;
	w[TEST_ROT_WORDS + 2] = (uint32_t)m->translation.z;
}

static fix16_vec3_t
_vec3(const uint32_t *w)
{
	const fix16_vec3_t v = { (fix16_t)w[0], (fix16_t)w[1], (fix16_t)w[2] };

	return v;
}

static void
_clear(uint32_t *out)
{
	for (uint32_t i = 0; i < TEST_OUT_WORDS; i++) {
		out[i] = 0;
	}
}

/* uint64_sqrt of arg[0]:arg[1] (high word first). */
static void
_run_sqrt(const test_case_t *tc, uint32_t *out)
{
	_clear(out);
	out[0] = uint64_sqrt(((uint64_t)tc->arg[0] << 32) | tc->arg[1]);
}

/* fix16_div(arg[0], arg[1]). */
static void
_run_div(const test_case_t *tc, uint32_t *out)
{
	_clear(out);
	out[0] = (uint32_t)fix16_div((fix16_t)tc->arg[0], (fix16_t)tc->arg[1]);
}

/* m's words loaded in a layout, the matrix given back in its own order. */
static void
_run_load(const test_case_t *tc, uint32_t *out, fix16_mat43_layout_t layout)
{
	fix16_mat43_t m;

	_clear(out);
	fix16_mat43_words_load(&m, (const fix16_t *)tc->m, layout);
	_store(out, &m);
}

static void
_run_load_rows(const test_case_t *tc, uint32_t *out)
{
	_run_load(tc, out, FIX16_MAT43_LAYOUT_ROWS);
}

static void
_run_load_columns(const test_case_t *tc, uint32_t *out)
{
	_run_load(tc, out, FIX16_MAT43_LAYOUT_COLUMNS);
}

/* m's words as the matrix in its own order, stored in a layout. */
static void
_run_store(const test_case_t *tc, uint32_t *out, fix16_mat43_layout_t layout)
{
	fix16_mat43_t m;

	_clear(out);
	_load(&m, tc->m);
	fix16_mat43_words_store(&m, (fix16_t *)out, layout);
}

static void
_run_store_rows(const test_case_t *tc, uint32_t *out)
{
	_run_store(tc, out, FIX16_MAT43_LAYOUT_ROWS);
}

static void
_run_store_columns(const test_case_t *tc, uint32_t *out)
{
	_run_store(tc, out, FIX16_MAT43_LAYOUT_COLUMNS);
}

static fix16_mat43_t _levels[TEST_STACK_LEVELS];

/* fix16_mat43_stack_level_init(depth arg[0], level arg[1]) over levels filled with TEST_STACK_FILL: its return, the
 * level it leaves, how many pops pass before one fails, and 1 when every level from 0 to it is the unit matrix. */
static void
_run_level(const test_case_t *tc, uint32_t *out)
{
	fix16_mat43_stack_t stack;
	fix16_mat43_t unit;
	uint32_t unit_words[TEST_WORDS];

	_clear(out);
	fix16_mat43_identity(&unit);
	_store(unit_words, &unit);
	for (uint32_t k = 0; k < TEST_STACK_LEVELS; k++) {
		uint32_t fill[TEST_WORDS];

		for (uint32_t i = 0; i < TEST_WORDS; i++) {
			fill[i] = TEST_STACK_FILL;
		}
		_load(&_levels[k], fill);
	}

	out[0] = fix16_mat43_stack_level_init(&stack, _levels, tc->arg[0], tc->arg[1]) ? 1 : 0;
	out[1] = stack.level;

	bool units = true;

	for (uint32_t k = 0; k <= stack.level; k++) {
		uint32_t words[TEST_WORDS];

		_store(words, &_levels[k]);
		for (uint32_t i = 0; i < TEST_WORDS; i++) {
			units = units && (words[i] == unit_words[i]);
		}
	}

	uint32_t pops = 0;

	while (fix16_mat43_stack_pop(&stack)) {
		pops++;
	}
	out[2] = pops;
	out[3] = units ? 1 : 0;
}

/* The turn about arg[0..2] by sine arg[3] and cosine arg[4]. */
static void
_run_turn(const test_case_t *tc, uint32_t *out, fix16_mat43_sum_rule_t rule)
{
	fix16_mat43_t m;
	const fix16_vec3_t axis = _vec3(&tc->arg[0]);

	_clear(out);
	_load(&m, tc->m);
	fix16_mat43_inplace_axis_sincos_rotate(&m, &axis, (fix16_t)tc->arg[3], (fix16_t)tc->arg[4], rule);
	_store(out, &m);
}

static void
_run_turn_exact(const test_case_t *tc, uint32_t *out)
{
	_run_turn(tc, out, FIX16_MAT43_SUM_EXACT);
}

static void
_run_turn_products(const test_case_t *tc, uint32_t *out)
{
	_run_turn(tc, out, FIX16_MAT43_SUM_PRODUCTS_16_16);
}

/* The inverse, written over its operand as libsgl's slInversMatrix does, and its return. */
static void
_run_invert(const test_case_t *tc, uint32_t *out, fix16_mat43_sum_rule_t rule)
{
	fix16_mat43_t m;

	_clear(out);
	_load(&m, tc->m);
	out[TEST_RETURN_WORD] = fix16_mat43_cofactor_invert(&m, &m, rule) ? 1 : 0;
	_store(out, &m);
}

static void
_run_invert_exact(const test_case_t *tc, uint32_t *out)
{
	_run_invert(tc, out, FIX16_MAT43_SUM_EXACT);
}

static void
_run_invert_products(const test_case_t *tc, uint32_t *out)
{
	_run_invert(tc, out, FIX16_MAT43_SUM_PRODUCTS_16_16);
}

/* The inverse by elimination, written over its operand, and its return (#1254). */
static void
_run_eliminate(const test_case_t *tc, uint32_t *out)
{
	fix16_mat43_t m;

	_clear(out);
	_load(&m, tc->m);
	out[TEST_RETURN_WORD] = fix16_mat43_elimination_invert(&m, &m, NULL) ? 1 : 0;
	_store(out, &m);
}

/* The same steps' record: the three columns, the components taken, and the return. */
static void
_run_steps(const test_case_t *tc, uint32_t *out)
{
	fix16_mat43_t m;
	fix16_mat43_elimination_t steps;

	_clear(out);
	_load(&m, tc->m);
	out[TEST_RETURN_WORD] = fix16_mat43_elimination_invert(&m, &m, &steps) ? 1 : 0;
	for (uint32_t k = 0; k < 3; k++) {
		out[(k * 3) + 0] = (uint32_t)steps.column[k].x;
		out[(k * 3) + 1] = (uint32_t)steps.column[k].y;
		out[(k * 3) + 2] = (uint32_t)steps.column[k].z;
		out[TEST_ROT_WORDS + k] = steps.axis[k];
	}
}

/* The look-at from arg[0..2] to arg[3..5], turned by sine arg[6] and cosine arg[7], and its return. */
static void
_run_lookat(const test_case_t *tc, uint32_t *out)
{
	fix16_mat43_t m;
	const fix16_vec3_t from = _vec3(&tc->arg[0]);
	const fix16_vec3_t to = _vec3(&tc->arg[3]);

	_clear(out);
	_load(&m, tc->m);
	out[TEST_RETURN_WORD] = fix16_mat43_inplace_lookat_sincos(&m, &from, &to, (fix16_t)tc->arg[6],
	    (fix16_t)tc->arg[7]) ? 1 : 0;
	_store(out, &m);
}

#include "cases.h"

static uint32_t
_fnv(uint32_t h, uint32_t word)
{
	for (int32_t shift = 24; shift >= 0; shift -= 8) {
		h ^= (word >> shift) & 0xFF;
		h *= TEST_FNV_PRIME;
	}

	return h;
}

/* The first word where got and want differ, or -1. */
static int32_t
_first_miss(const uint32_t *got, const uint32_t *want)
{
	for (uint32_t i = 0; i < TEST_OUT_WORDS; i++) {
		if (got[i] != want[i]) {
			return (int32_t)i;
		}
	}

	return -1;
}

static uint32_t _set_misses[TEST_SET_MAX];

static void
_run(const test_run_t *run)
{
	uint32_t h = TEST_FNV_BASIS;
	uint32_t shown = 0;

	for (uint32_t s = 0; s < run->set_count; s++) {
		_set_misses[s] = 0;
	}

	for (uint32_t c = 0; c < run->count; c++) {
		uint32_t got[TEST_OUT_WORDS];

		run->fn(&run->cases[c], got);
		for (uint32_t i = 0; i < TEST_OUT_WORDS; i++) {
			h = _fnv(h, got[i]);
		}

		for (uint32_t s = 0; s < run->set_count; s++) {
			const int32_t first = _first_miss(got, run->sets[s].want[c]);

			if (first < 0) {
				continue;
			}
			_set_misses[s]++;
			if ((s == 0) && (shown < TEST_MISSES_SHOWN)) {
				printf("miss %s %lu %ld %08lX %08lX\n", run->name, (unsigned long)c, (long)first,
				    (unsigned long)got[first], (unsigned long)run->sets[s].want[c][first]);
				shown++;
			}
		}
	}

	printf("run %s %lu %08lX", run->name, (unsigned long)run->count, (unsigned long)h);
	for (uint32_t s = 0; s < run->set_count; s++) {
		printf(" %s=%lu", run->sets[s].name, (unsigned long)_set_misses[s]);
	}
	printf("\n");
}

int
main(void)
{
	for (uint32_t k = 0; k < TEST_RUN_COUNT; k++) {
		_run(&_runs[k]);
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
