/**
 *    Name:         main.c
 *    Description:  gamemath's vector scale without libgcc's shifts by a count (#627) on the SH-2: the library's
 *                  unit vectors (exact and #588's option) and lengths, for the 3-vector and the 2-vector, against a
 *                  copy of the same functions with the scale as it was before #627 (shifts by a count, which GCC
 *                  calls __ashrsi3 and __ashlsi3 for), over a sweep across fix16's range; written to VDP2 VRAM for
 *                  fix16_vec_scale.py to check that both give the same words; and the cycles of each, before
 *                  against after, in interleaved passes over the master's FRT.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The vectors, for the 3-vector and then the 2-vector (fix16_vec_scale.py makes the same lists by the same
 *    rules and checks that the record holds them):
 *    - the sweep: SWEEP_SCALES scales, k from 0 to 31, SWEEP_PER_SCALE vectors at each, every component a word of
 *      the LCG read as signed and shifted right by k: from components of all 32 bits (+-32768.0), scaled down by
 *      2^11, to one step, scaled up by 2^20; every scale #627 changes is reached;
 *    - in range: RANGE_COUNT vectors whose largest component is already in [16.0, 32.0), which the scale leaves
 *      alone: the first component 16.0 plus 20 bits of the LCG, its sign the LCG's top bit, the others the LCG's
 *      words shifted right by 12 (under 16.0 in magnitude);
 *    - the named ends: fix16's largest and most negative components, one step, (3, -4) steps and the zero vector.
 *
 *    The record, 32-bit words in VDP2 VRAM from RECORD_OFFSET (nothing else writes VDP2 VRAM in this program): for
 *    each vector the input, then for each function in FUNCTIONS' order the library's (after) and the copy's
 *    (before) result, a vector's words or a length's one; then the control's (the copy's unit vector and length
 *    with the down scale rounded to the nearest instead of cut, which must differ from the library's on some
 *    vectors); and last, at RECORD_OFFSET itself, RECORD_MAGIC, the vector counts after it, written when every
 *    vector is.
 *
 *    The cost's line, "cost <CKS1-0>" and then each pass as "<function><version><set>:<calls>:<FRT ticks>": the
 *    function u (vec3 exact unit vector), n (vec3 option), l (vec3 length), v, m, k (the vec2 ones), the version b
 *    (before, the copy) or a (after, the library), the set s (the sweep) or r (in range); and the baseline e, a call
 *    that does nothing, first and last. Each function and set runs four pairs, b a, a b, a b, b a: each version
 *    takes each place as often. Each call goes through a volatile pointer.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec2.h>
#include <gamemath/fix16/fix16_vec3.h>

/* gamemath's private header: the reciprocals and the components the copy shares with the library. */
#include "fix16_vec-internal.h"

/* fix16's largest and most negative values. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)

/* The sweep's LCG: Numerical Recipes' 32-bit one (s * 1664525 + 1013904223 modulo 2^32), as fix16_vec_newton's;
 * SWEEP_SEED is #627. */
#define SWEEP_LCG_MUL		1664525UL
#define SWEEP_LCG_ADD		1013904223UL
#define SWEEP_SEED		627UL
#define SWEEP_SCALES		32U
#define SWEEP_PER_SCALE		8U
#define SWEEP_COUNT		(SWEEP_SCALES * SWEEP_PER_SCALE)

/* In range: 16.0 (FIX16_VEC_SCALED_MIN) plus RANGE_FRACTION_MASK's bits, and the other components shifted right by
 * RANGE_OTHER_SHIFT, under 2^20 in magnitude. */
#define RANGE_COUNT		64U
#define RANGE_FRACTION_MASK	0x000FFFFFUL
#define RANGE_SIGN_BIT		0x80000000UL
#define RANGE_OTHER_SHIFT	12

#define NAMED_COUNT		7U

#define VEC_COUNT		(SWEEP_COUNT + RANGE_COUNT + NAMED_COUNT)

/* The record: in VDP2 VRAM's first bank, which this program leaves alone. RECORD_MAGIC is "627S". */
#define RECORD_OFFSET		0x00000UL
#define RECORD_MAGIC		0x36323753UL
#define RECORD_HEADER_WORDS	4U

/* The passes: the baseline, each function and set's four pairs, the baseline again. */
#define TIMING_FUNCTIONS	"unlvmk"
#define TIMING_FUNCTION_COUNT	(sizeof(TIMING_FUNCTIONS) - 1)
#define TIMING_SETS		"sr"
#define TIMING_SET_COUNT	(sizeof(TIMING_SETS) - 1)
#define TIMING_ORDER		"baababba"
#define TIMING_ORDER_COUNT	(sizeof(TIMING_ORDER) - 1)
#define TIMING_PASSES		(2U + (TIMING_FUNCTION_COUNT * TIMING_SET_COUNT * TIMING_ORDER_COUNT))
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK		15U

typedef void (*vec3_unit_t)(const fix16_vec3_t * __restrict, fix16_vec3_t * __restrict);
typedef void (*vec2_unit_t)(const fix16_vec2_t * __restrict, fix16_vec2_t * __restrict);
typedef fix16_t (*vec3_length_t)(const fix16_vec3_t *);
typedef fix16_t (*vec2_length_t)(const fix16_vec2_t *);

/* The scale as it was before #627 (3ff51cfd's fix16_vec-internal.h): a count of halvings or doublings, and the
 * components and the length shifted by it. `round` is the control's: the down scale rounded to the nearest. */
static int32_t
_before_scale_shift(uint32_t largest)
{
	int32_t shift = 0;

	while (largest >= FIX16_VEC_SCALED_LIMIT) {
		largest >>= 1;
		shift++;
	}

	while (largest < FIX16_VEC_SCALED_MIN) {
		largest <<= 1;
		shift--;
	}

	return shift;
}

static inline fix16_t __always_inline
_before_shifted(fix16_t value, int32_t shift, bool round)
{
	if (shift >= 0) {
		if (round && (shift > 0)) {
			/* As unsigned: the sum may pass INT32_MAX; then shifted back as signed. */
			value = (fix16_t)((uint32_t)value + (1UL << (uint32_t)(shift - 1)));
		}

		return (value >> shift);
	}

	return (fix16_t)((uint32_t)value << (uint32_t)(-shift));
}

static inline fix16_t __always_inline
_before_length_unscaled(fix16_t length, int32_t shift)
{
	if (shift < 0) {
		return (length >> (-shift));
	}

	if (length > (FIX16_VEC_LENGTH_MAX >> shift)) {
		return FIX16_VEC_LENGTH_MAX;
	}

	return (length << shift);
}

static inline bool __always_inline
_before_vec3_scale(const fix16_vec3_t *v0, fix16_vec3_t *scaled, int32_t *shift, bool round)
{
	uint32_t largest = __fix16_vec_magnitude(v0->x);
	const uint32_t y = __fix16_vec_magnitude(v0->y);
	const uint32_t z = __fix16_vec_magnitude(v0->z);

	if (y > largest) {
		largest = y;
	}
	if (z > largest) {
		largest = z;
	}
	if (largest == 0) {
		return false;
	}

	const int32_t s = _before_scale_shift(largest);

	scaled->x = _before_shifted(v0->x, s, round);
	scaled->y = _before_shifted(v0->y, s, round);
	scaled->z = _before_shifted(v0->z, s, round);

	*shift = s;

	return true;
}

static inline bool __always_inline
_before_vec2_scale(const fix16_vec2_t *v0, fix16_vec2_t *scaled, int32_t *shift)
{
	uint32_t largest = __fix16_vec_magnitude(v0->x);
	const uint32_t y = __fix16_vec_magnitude(v0->y);

	if (y > largest) {
		largest = y;
	}
	if (largest == 0) {
		return false;
	}

	const int32_t s = _before_scale_shift(largest);

	scaled->x = _before_shifted(v0->x, s, false);
	scaled->y = _before_shifted(v0->y, s, false);

	*shift = s;

	return true;
}

/* fix16_vec3_normalized as it was: the scale in place, the root, the DIVU's reciprocal, the components. */
static inline void __always_inline
_before_vec3_unit(const fix16_vec3_t *v0, fix16_vec3_t *result, bool round)
{
	int32_t shift;

	*result = *v0;

	if (!_before_vec3_scale(result, result, &shift, round)) {
		return;
	}

	const fix16_t length = fix16_sqrt(fix16_vec3_sqr_length(result));

	__fix16_vec_reciprocal_start(length);

	const int32_t reciprocal = __fix16_vec_reciprocal_get();

	result->x = __fix16_vec_unit_component(result->x, reciprocal);
	result->y = __fix16_vec_unit_component(result->y, reciprocal);
	result->z = __fix16_vec_unit_component(result->z, reciprocal);
}

static void __attribute__ ((__noinline__))
_before_vec3_normalized(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	_before_vec3_unit(v0, result, false);
}

static void __attribute__ ((__noinline__))
_control_vec3_normalized(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	_before_vec3_unit(v0, result, true);
}

static void __attribute__ ((__noinline__))
_before_vec3_normalized_table_newton2(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	int32_t shift;

	*result = *v0;

	if (!_before_vec3_scale(result, result, &shift, false)) {
		return;
	}

	const int32_t reciprocal = __fix16_vec_reciprocal_newton(fix16_vec3_sqr_length(result),
	    __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS);

	result->x = __fix16_vec_unit_component(result->x, reciprocal);
	result->y = __fix16_vec_unit_component(result->y, reciprocal);
	result->z = __fix16_vec_unit_component(result->z, reciprocal);
}

static inline fix16_t __always_inline
_before_vec3_length_rounded(const fix16_vec3_t *v0, bool round)
{
	fix16_vec3_t scaled;
	int32_t shift;

	if (!_before_vec3_scale(v0, &scaled, &shift, round)) {
		return FIX16(0.0);
	}

	const fix16_t length = fix16_sqrt(fix16_vec3_sqr_length(&scaled));

	return _before_length_unscaled(length, shift);
}

static fix16_t __attribute__ ((__noinline__))
_before_vec3_length(const fix16_vec3_t *v0)
{
	return _before_vec3_length_rounded(v0, false);
}

static fix16_t __attribute__ ((__noinline__))
_control_vec3_length(const fix16_vec3_t *v0)
{
	return _before_vec3_length_rounded(v0, true);
}

static void __attribute__ ((__noinline__))
_before_vec2_normalized(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
	fix16_vec2_t scaled;
	int32_t shift;

	if (!_before_vec2_scale(v0, &scaled, &shift)) {
		fix16_vec2_zero(result);
		return;
	}

	const fix16_t length = fix16_sqrt(fix16_vec2_sqr_length(&scaled));
	const int32_t reciprocal = __fix16_vec_reciprocal(length);

	result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
	result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
}

static void __attribute__ ((__noinline__))
_before_vec2_normalized_table_newton2(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
	fix16_vec2_t scaled;
	int32_t shift;

	if (!_before_vec2_scale(v0, &scaled, &shift)) {
		fix16_vec2_zero(result);
		return;
	}

	const int32_t reciprocal = __fix16_vec_reciprocal_newton(fix16_vec2_sqr_length(&scaled),
	    __fix16_vec_newton_table, FIX16_VEC_NEWTON_STEPS);

	result->x = __fix16_vec_unit_component(scaled.x, reciprocal);
	result->y = __fix16_vec_unit_component(scaled.y, reciprocal);
}

static fix16_t __attribute__ ((__noinline__))
_before_vec2_length(const fix16_vec2_t *v0)
{
	fix16_vec2_t scaled;
	int32_t shift;

	if (!_before_vec2_scale(v0, &scaled, &shift)) {
		return FIX16(0.0);
	}

	const fix16_t length = fix16_sqrt(fix16_vec2_sqr_length(&scaled));

	return _before_length_unscaled(length, shift);
}

/* The baseline: a call that does nothing, so the call through the pointer and the loop can be taken out. */
static void __attribute__ ((__noinline__))
_empty_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	(void)v0;
	(void)result;
}

/* Each function through a volatile pointer: with -flto it could be inlined into the loop or worked out from
 * constants, and neither the check nor the cost would then be the call a program makes. Index 0 the before, 1 the
 * after. */
static vec3_unit_t volatile _vec3_unit[2] = { _before_vec3_normalized, fix16_vec3_normalized };
static vec3_unit_t volatile _vec3_option[2] = { _before_vec3_normalized_table_newton2,
	fix16_vec3_normalized_table_newton2 };
static vec3_length_t volatile _vec3_length[2] = { _before_vec3_length, fix16_vec3_length };
static vec2_unit_t volatile _vec2_unit[2] = { _before_vec2_normalized, fix16_vec2_normalized };
static vec2_unit_t volatile _vec2_option[2] = { _before_vec2_normalized_table_newton2,
	fix16_vec2_normalized_table_newton2 };
static vec2_length_t volatile _vec2_length[2] = { _before_vec2_length, fix16_vec2_length };
static vec3_unit_t volatile _vec3_control_unit = _control_vec3_normalized;
static vec3_length_t volatile _vec3_control_length = _control_vec3_length;
static vec3_unit_t volatile _vec3_empty = _empty_vec3;

static fix16_vec3_t _vec3[VEC_COUNT];
static fix16_vec2_t _vec2[VEC_COUNT];
static fix16_vec3_t _vec3_out[VEC_COUNT];
static fix16_vec2_t _vec2_out[VEC_COUNT];
static fix16_t _length_out[VEC_COUNT];
static cpu_perf_t _perf[TIMING_PASSES];
static char _pass_name[TIMING_PASSES][4];
static uint32_t _calls[TIMING_PASSES];
static uint32_t _lcg;

static volatile uint32_t *_record;
static uint32_t _record_at;

static fix16_t
_lcg_next(void)
{
	_lcg = (_lcg * SWEEP_LCG_MUL) + SWEEP_LCG_ADD;

	return (fix16_t)_lcg;
}

/* A component whose magnitude is in [16.0, 32.0), its sign the LCG's top bit. */
static fix16_t
_range_largest(void)
{
	const uint32_t word = (uint32_t)_lcg_next();
	const fix16_t magnitude = (fix16_t)(FIX16_VEC_SCALED_MIN | (word & RANGE_FRACTION_MASK));

	return (((word & RANGE_SIGN_BIT) != 0) ? -magnitude : magnitude);
}

static void
_vectors_build(void)
{
	uint32_t i = 0;

	_lcg = SWEEP_SEED;
	for (uint32_t k = 0; k < SWEEP_SCALES; k++) {
		for (uint32_t j = 0; j < SWEEP_PER_SCALE; j++) {
			const fix16_t x = _lcg_next() >> k;
			const fix16_t y = _lcg_next() >> k;
			const fix16_t z = _lcg_next() >> k;

			_vec3[i++] = (fix16_vec3_t){ .x = x, .y = y, .z = z };
		}
	}
	for (uint32_t j = 0; j < RANGE_COUNT; j++) {
		const fix16_t x = _range_largest();
		const fix16_t y = _lcg_next() >> RANGE_OTHER_SHIFT;
		const fix16_t z = _lcg_next() >> RANGE_OTHER_SHIFT;

		_vec3[i++] = (fix16_vec3_t){ .x = x, .y = y, .z = z };
	}
	_vec3[i++] = (fix16_vec3_t){ TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX };
	_vec3[i++] = (fix16_vec3_t){ TEST_FIX16_MIN, 0, 0 };
	_vec3[i++] = (fix16_vec3_t){ TEST_FIX16_MIN, TEST_FIX16_MAX, 0 };
	_vec3[i++] = (fix16_vec3_t){ 1, 0, 0 };
	_vec3[i++] = (fix16_vec3_t){ 0, 0, -1 };
	_vec3[i++] = (fix16_vec3_t){ 3, -4, 0 };
	_vec3[i++] = (fix16_vec3_t){ 0, 0, 0 };

	i = 0;
	for (uint32_t k = 0; k < SWEEP_SCALES; k++) {
		for (uint32_t j = 0; j < SWEEP_PER_SCALE; j++) {
			const fix16_t x = _lcg_next() >> k;
			const fix16_t y = _lcg_next() >> k;

			_vec2[i++] = (fix16_vec2_t){ .x = x, .y = y };
		}
	}
	for (uint32_t j = 0; j < RANGE_COUNT; j++) {
		const fix16_t x = _range_largest();
		const fix16_t y = _lcg_next() >> RANGE_OTHER_SHIFT;

		_vec2[i++] = (fix16_vec2_t){ .x = x, .y = y };
	}
	_vec2[i++] = (fix16_vec2_t){ TEST_FIX16_MAX, TEST_FIX16_MAX };
	_vec2[i++] = (fix16_vec2_t){ TEST_FIX16_MIN, 0 };
	_vec2[i++] = (fix16_vec2_t){ TEST_FIX16_MIN, TEST_FIX16_MIN };
	_vec2[i++] = (fix16_vec2_t){ 1, 0 };
	_vec2[i++] = (fix16_vec2_t){ 0, -1 };
	_vec2[i++] = (fix16_vec2_t){ 3, -4 };
	_vec2[i++] = (fix16_vec2_t){ 0, 0 };
}

static void
_record_word(fix16_t word)
{
	_record[_record_at++] = (uint32_t)word;
}

static void
_record_vec3(const fix16_vec3_t *v)
{
	_record_word(v->x);
	_record_word(v->y);
	_record_word(v->z);
}

static void
_record_vec2(const fix16_vec2_t *v)
{
	_record_word(v->x);
	_record_word(v->y);
}

static void
_timed_pass(uint32_t pass, char function, uint32_t version, char set)
{
	const uint32_t first = ((set == 's') ? 0U : SWEEP_COUNT);
	const uint32_t count = ((set == 's') ? SWEEP_COUNT : RANGE_COUNT);

	_pass_name[pass][0] = function;
	_pass_name[pass][1] = ((version == 0) ? 'b' : 'a');
	_pass_name[pass][2] = set;
	_pass_name[pass][3] = '\0';
	_calls[pass] = count;

	vec3_unit_t vec3_unit = NULL;
	vec3_length_t vec3_length = NULL;
	vec2_unit_t vec2_unit = NULL;
	vec2_length_t vec2_length = NULL;

	switch (function) {
	case 'u': vec3_unit = _vec3_unit[version]; break;
	case 'n': vec3_unit = _vec3_option[version]; break;
	case 'l': vec3_length = _vec3_length[version]; break;
	case 'v': vec2_unit = _vec2_unit[version]; break;
	case 'm': vec2_unit = _vec2_option[version]; break;
	case 'k': vec2_length = _vec2_length[version]; break;
	default: vec3_unit = _vec3_empty; break;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf[pass]);
	cpu_perf_start(&_perf[pass]);
	if (vec3_unit != NULL) {
		for (uint32_t i = first; i < (first + count); i++) {
			vec3_unit(&_vec3[i], &_vec3_out[i]);
		}
	} else if (vec3_length != NULL) {
		for (uint32_t i = first; i < (first + count); i++) {
			_length_out[i] = vec3_length(&_vec3[i]);
		}
	} else if (vec2_unit != NULL) {
		for (uint32_t i = first; i < (first + count); i++) {
			vec2_unit(&_vec2[i], &_vec2_out[i]);
		}
	} else {
		for (uint32_t i = first; i < (first + count); i++) {
			_length_out[i] = vec2_length(&_vec2[i]);
		}
	}
	cpu_perf_stop(&_perf[pass]);
	cpu_intc_mask_set(mask);
}

int
main(void)
{
	cpu_perf_init();

	_vectors_build();

	_record = (volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + RECORD_OFFSET);
	_record_at = RECORD_HEADER_WORDS;

	for (uint32_t i = 0; i < VEC_COUNT; i++) {
		fix16_vec3_t out;

		_record_vec3(&_vec3[i]);
		for (uint32_t version = 0; version < 2; version++) {
			_vec3_unit[1U - version](&_vec3[i], &out);
			_record_vec3(&out);
		}
		for (uint32_t version = 0; version < 2; version++) {
			_vec3_option[1U - version](&_vec3[i], &out);
			_record_vec3(&out);
		}
		for (uint32_t version = 0; version < 2; version++) {
			_record_word(_vec3_length[1U - version](&_vec3[i]));
		}
		_vec3_control_unit(&_vec3[i], &out);
		_record_vec3(&out);
		_record_word(_vec3_control_length(&_vec3[i]));
	}

	for (uint32_t i = 0; i < VEC_COUNT; i++) {
		fix16_vec2_t out;

		_record_vec2(&_vec2[i]);
		for (uint32_t version = 0; version < 2; version++) {
			_vec2_unit[1U - version](&_vec2[i], &out);
			_record_vec2(&out);
		}
		for (uint32_t version = 0; version < 2; version++) {
			_vec2_option[1U - version](&_vec2[i], &out);
			_record_vec2(&out);
		}
		for (uint32_t version = 0; version < 2; version++) {
			_record_word(_vec2_length[1U - version](&_vec2[i]));
		}
	}

	_record[1] = VEC_COUNT;
	_record[2] = VEC_COUNT;
	_record[3] = _record_at;
	_record[0] = RECORD_MAGIC;

	uint32_t pass = 0;

	_timed_pass(pass++, 'e', 0, 's');
	for (uint32_t s = 0; s < TIMING_SET_COUNT; s++) {
		for (uint32_t f = 0; f < TIMING_FUNCTION_COUNT; f++) {
			for (uint32_t o = 0; o < TIMING_ORDER_COUNT; o++) {
				_timed_pass(pass++, TIMING_FUNCTIONS[f], ((TIMING_ORDER[o] == 'b') ? 0U : 1U),
				    TIMING_SETS[s]);
			}
		}
	}
	_timed_pass(pass++, 'e', 0, 's');

	printf("cost %u", (unsigned int)_perf[0].clock_div);
	for (uint32_t p = 0; p < pass; p++) {
		printf(" %s:%lu:%lu", _pass_name[p], (unsigned long)_calls[p],
		    (unsigned long)cpu_perf_ticks_get(&_perf[p]));
	}
	printf("\n");

	printf("done\n");

	while (true) {
	}

	return 0;
}
