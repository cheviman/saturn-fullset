/**
 *    Name:         main.c
 *    Description:  The bound gamemath's exact unit vectors meet (#628) on the SH-2: fix16_vec3_normalized,
 *                  fix16_vec3_normalize, fix16_vec3_normalize_start/_end, fix16_vec2_normalized and
 *                  fix16_vec2_normalize over a sweep across fix16's range, a control and a variant rounded to the
 *                  nearest step exactly (half a step, which #628 measured and left out), written to VDP2 VRAM for
 *                  fix16_vec_unit_bound.py to check against the exact unit vector; and the cycles of one unit
 *                  vector, the library's against the variant's, in interleaved passes over the master's FRT.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The vectors, for the 3-vector and then the 2-vector (fix16_vec_unit_bound.py makes the same lists by the same
 *    rules and checks that the record holds them):
 *    - the sweep: SWEEP_SCALES scales, k from 0 to 31, SWEEP_PER_SCALE vectors at each, every component a word of
 *      the LCG read as signed and shifted right by k: from components of all 32 bits (+-32768.0) to one step;
 *    - in range: RANGE_COUNT vectors whose largest component is already in [16.0, 32.0): the first component
 *      16.0 plus 20 bits of the LCG, its sign the LCG's top bit, the others the LCG's words shifted right by 12;
 *    - the named: #628's two (the largest errors #588 measured), fix16's largest and most negative components,
 *      one step, (3, -4) steps and the zero vector.
 *
 *    The record, 32-bit words in VDP2 VRAM from RECORD_OFFSET (nothing else writes VDP2 VRAM in this program): for
 *    each 3-vector the input, fix16_vec3_normalized's, fix16_vec3_normalize's, fix16_vec3_normalize_start and
 *    _end's, the control's (the components cut to the step below instead of rounded, which must pass the stated
 *    bound) and the variant's (rounded to the nearest exactly), three words each; for each 2-vector the input,
 *    fix16_vec2_normalized's, fix16_vec2_normalize's, the control's and the variant's, two words each; and last,
 *    at RECORD_OFFSET itself, RECORD_MAGIC, the vector counts after it, written when every vector is.
 *
 *    The cost's line, "cost <CKS1-0>" and then each pass as "<function><version><set>:<calls>:<FRT ticks>": the
 *    function u (the 3-vector) or v (the 2-vector), the version x (the library's fix16_vec3_normalized or
 *    fix16_vec2_normalized), h (the variant) or w (the variant with every component checked, its slowest), the set
 *    s (the sweep) or r (in range); and the baseline e, a call that does nothing, first and last. The library's and
 *    each variant run four pairs, x h, h x, h x, x h: each takes each place as often. Each call goes through a
 *    volatile pointer.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16/fix16_vec2.h>
#include <gamemath/fix16/fix16_vec3.h>

/* gamemath's private header: the scale, the reciprocal and the components the control and the variant share with
 * the library. */
#include "fix16_vec-internal.h"

/* fix16's largest and most negative values. */
#define TEST_FIX16_MAX		((fix16_t)INT32_MAX)
#define TEST_FIX16_MIN		((fix16_t)INT32_MIN)

/* The sweep's LCG: Numerical Recipes' 32-bit one (s * 1664525 + 1013904223 modulo 2^32), as fix16_vec_newton's;
 * SWEEP_SEED is #628. */
#define SWEEP_LCG_MUL		1664525UL
#define SWEEP_LCG_ADD		1013904223UL
#define SWEEP_SEED		628UL
#define SWEEP_SCALES		32U
#define SWEEP_PER_SCALE		32U
#define SWEEP_COUNT		(SWEEP_SCALES * SWEEP_PER_SCALE)

#define RANGE_COUNT		64U
#define RANGE_FRACTION_MASK	0x000FFFFFUL
#define RANGE_SIGN_BIT		0x80000000UL
#define RANGE_OTHER_SHIFT	12

#define NAMED_COUNT		8U

#define VEC_COUNT		(SWEEP_COUNT + RANGE_COUNT + NAMED_COUNT)

/* The record: in VDP2 VRAM's first bank, which this program leaves alone. RECORD_MAGIC is "628B". */
#define RECORD_OFFSET		0x00000UL
#define RECORD_MAGIC		0x36323842UL
#define RECORD_HEADER_WORDS	4U

/* The passes: the baseline, each function, variant and set's four pairs, the baseline again. */
#define TIMING_FUNCTIONS	"uv"
#define TIMING_FUNCTION_COUNT	(sizeof(TIMING_FUNCTIONS) - 1)
#define TIMING_VARIANTS		"hw"
#define TIMING_VARIANT_COUNT	(sizeof(TIMING_VARIANTS) - 1)
#define TIMING_SETS		"sr"
#define TIMING_SET_COUNT	(sizeof(TIMING_SETS) - 1)
#define TIMING_ORDER		"xhhxhxxh"
#define TIMING_ORDER_COUNT	(sizeof(TIMING_ORDER) - 1)
#define TIMING_PASSES		(2U + (TIMING_FUNCTION_COUNT * TIMING_VARIANT_COUNT * TIMING_SET_COUNT * \
				    TIMING_ORDER_COUNT))
/* A pass over the sweep runs every TIMING_SWEEP_STRIDE-th vector, eight of each scale, so it stays under one FRC
 * wrap. */
#define TIMING_SWEEP_STRIDE	4U
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TIMING_MASK		15U

typedef void (*vec3_unit_t)(const fix16_vec3_t * __restrict, fix16_vec3_t * __restrict);
typedef void (*vec2_unit_t)(const fix16_vec2_t * __restrict, fix16_vec2_t * __restrict);

/* The variant: the library's unit vector, then each component whose rounding the arithmetic's other errors could
 * have moved checked against the exact unit vector in integers. The pre-rounding value p (the component times
 * the reciprocal, over 2^32) is within 0.1265 steps of the exact one for a 3-vector and 0.110 for a 2-vector
 * (fix16_vec3.h, fix16_vec2.h: the bound less its rounding), so the nearest step to the exact value is p's own
 * unless p + 0.5's fraction is under that or over one less that. VARIANT_WINDOW is 0.1328 of 2^32, over both. */
#define VARIANT_WINDOW		0x22000000UL
#define VARIANT_ROUND		0x80000000LL
/* The exact check, v_i * 2^16 / |v| >= k + 1/2, is X >= a * |v| with X = |v_i| * 2^17 and a = |2k + 1|, both sides
 * of one sign: X^2 - a^2 * Q against 0, Q = |v|^2. X is under 2^48, Q under 3 * 2^62 and a^2 under 2^35, so each
 * side passes 64 bits; but X - a * |v| = 2 * |v| * (t - m), t the exact value and m = k + 1/2 within 1.7 steps of
 * it (the variant checks u - 1/2 and u + 1/2, u within 0.63 of t), under 2^34 in magnitude, and X + a * |v| under
 * 2^49, so the difference is under 2^83 in magnitude: taken modulo 2^96, its top word's sign is its own. X is the
 * high word |v_i| >> 15 and the low word |v_i| << 17. */
#define VARIANT_HIGH_SHIFT	15
#define VARIANT_LOW_SHIFT	17

/* Whether v_i * 2^16 / |v| >= k + 1/2 exactly, Q (q_high, q_low) being |v|^2. */
static inline bool __always_inline
_variant_at_or_past(fix16_t vi, int32_t k, uint32_t q_high, uint32_t q_low)
{
	const int32_t a = (2 * k) + 1;

	if ((vi >= 0) && (a < 0)) {
		return true;
	}
	if ((vi < 0) && (a > 0)) {
		return false;
	}

	const uint32_t mag = __fix16_vec_magnitude(vi);
	const uint32_t x_high = mag >> VARIANT_HIGH_SHIFT;
	const uint32_t x_low = mag << VARIANT_LOW_SHIFT;
	const uint32_t am = (uint32_t)((a < 0) ? -a : a);

	/* X^2 = x_high^2 * 2^64 + 2 * x_high * x_low * 2^32 + x_low^2, modulo 2^96: three words. */
	const uint64_t x_ll = (uint64_t)x_low * x_low;
	const uint64_t x_hl = ((uint64_t)x_high * x_low) << 1;
	const uint64_t x_s1 = (x_ll >> 32) + (uint32_t)x_hl;
	const uint32_t x0 = (uint32_t)x_ll;
	const uint32_t x1 = (uint32_t)x_s1;
	const uint32_t x2 = (x_high * x_high) + (uint32_t)(x_hl >> 32) + (uint32_t)(x_s1 >> 32);

	/* a^2 * Q modulo 2^96, a^2 = a_high * 2^32 + a_low (a_high under 8). */
	const uint64_t a2 = (uint64_t)am * am;
	const uint32_t a_high = (uint32_t)(a2 >> 32);
	const uint32_t a_low = (uint32_t)a2;
	const uint64_t p0 = (uint64_t)a_low * q_low;
	const uint64_t p1 = (uint64_t)a_low * q_high;
	const uint64_t p2 = (uint64_t)a_high * q_low;
	const uint64_t r_s1 = (p0 >> 32) + (uint32_t)p1 + (uint32_t)p2;
	const uint32_t r0 = (uint32_t)p0;
	const uint32_t r1 = (uint32_t)r_s1;
	const uint32_t r2 = (uint32_t)(r_s1 >> 32) + (uint32_t)(p1 >> 32) + (uint32_t)(p2 >> 32) + (a_high * q_high);

	/* D = X^2 - a^2 * Q modulo 2^96, with its borrows. */
	const uint32_t d0 = x0 - r0;
	const uint64_t s1 = (uint64_t)x1 - r1 - (uint64_t)(x0 < r0);
	const uint32_t d1 = (uint32_t)s1;
	const uint32_t d2 = x2 - r2 - (uint32_t)((s1 >> 32) != 0);

	if (vi >= 0) {
		/* X >= a|v|: D >= 0. */
		return ((int32_t)d2 >= 0);
	}

	/* -X >= -a|v|: D <= 0. */
	return (((int32_t)d2 < 0) || ((d0 | d1 | d2) == 0));
}

/* One component of the variant: the product's rounding and, inside the window or always (all), the exact check
 * against Q (*q_high, *q_low = |v|^2), worked out the first time a component needs it (*q_ready). */
static inline fix16_t __always_inline
_variant_component(fix16_t scaled, int32_t reciprocal, fix16_t vi, const fix16_t *v, uint32_t n,
    uint32_t *q_high, uint32_t *q_low, bool *q_ready, bool all)
{
	const int64_t product = ((int64_t)scaled * (int64_t)reciprocal) + VARIANT_ROUND;
	const int32_t u = (int32_t)(product >> 32);
	const uint32_t fraction = (uint32_t)product;
	const bool low = (fraction < VARIANT_WINDOW);
	const bool high = (fraction >= (0U - VARIANT_WINDOW));

	if (!all && !low && !high) {
		return u;
	}

	if (!*q_ready) {
		uint64_t q = 0;

		for (uint32_t i = 0; i < n; i++) {
			q += (uint64_t)((int64_t)v[i] * (int64_t)v[i]);
		}
		*q_high = (uint32_t)(q >> 32);
		*q_low = (uint32_t)q;
		*q_ready = true;
	}

	if (all || low) {
		/* The exact value under u - 1/2: the nearest step is u - 1. */
		if (!_variant_at_or_past(vi, u - 1, *q_high, *q_low)) {
			return (u - 1);
		}
	}
	if (all || high) {
		/* The exact value at u + 1/2 or past it: u + 1. */
		if (_variant_at_or_past(vi, u, *q_high, *q_low)) {
			return (u + 1);
		}
	}

	return u;
}

/* The scaled vector as the library's _vec3_scale and _vec2_scale make it. */
static inline bool __always_inline
_scaled(const fix16_t *v, fix16_t *scaled, uint32_t n)
{
	uint32_t largest = 0;

	for (uint32_t i = 0; i < n; i++) {
		const uint32_t m = __fix16_vec_magnitude(v[i]);

		if (m > largest) {
			largest = m;
		}
	}
	if (largest == 0) {
		return false;
	}

	const __fix16_vec_scale_t scale = __fix16_vec_scale_get(largest);

	if (scale.direction == FIX16_VEC_SCALE_DOWN) {
		for (uint32_t i = 0; i < n; i++) {
			scaled[i] = __fix16_vec_scaled_down(v[i], scale.complement);
		}
	} else if (scale.direction == FIX16_VEC_SCALE_UP) {
		for (uint32_t i = 0; i < n; i++) {
			scaled[i] = __fix16_vec_scaled_up(v[i], scale.power);
		}
	} else {
		for (uint32_t i = 0; i < n; i++) {
			scaled[i] = v[i];
		}
	}

	return true;
}

/* The library's reciprocal for the scaled vector: 2^48 / length through the DIVU. */
static inline int32_t __always_inline
_reciprocal(const fix16_t *scaled, uint32_t n)
{
	fix16_t sqr_length;

	if (n == 3U) {
		sqr_length = fix16_vec3_sqr_length((const fix16_vec3_t *)scaled);
	} else {
		sqr_length = fix16_vec2_sqr_length((const fix16_vec2_t *)scaled);
	}

	return __fix16_vec_reciprocal(fix16_sqrt(sqr_length));
}

static inline void __always_inline
_variant(const fix16_t *v, fix16_t *result, uint32_t n, bool all)
{
	fix16_t scaled[3];

	if (!_scaled(v, scaled, n)) {
		for (uint32_t i = 0; i < n; i++) {
			result[i] = 0;
		}
		return;
	}

	const int32_t reciprocal = _reciprocal(scaled, n);
	uint32_t q_high = 0;
	uint32_t q_low = 0;
	bool q_ready = false;

	for (uint32_t i = 0; i < n; i++) {
		result[i] = _variant_component(scaled[i], reciprocal, v[i], v, n, &q_high, &q_low, &q_ready, all);
	}
}

/* The control: the library's arithmetic with each component cut to the step below instead of rounded. */
static inline void __always_inline
_control(const fix16_t *v, fix16_t *result, uint32_t n)
{
	fix16_t scaled[3];

	if (!_scaled(v, scaled, n)) {
		for (uint32_t i = 0; i < n; i++) {
			result[i] = 0;
		}
		return;
	}

	const int32_t reciprocal = _reciprocal(scaled, n);

	for (uint32_t i = 0; i < n; i++) {
		result[i] = (fix16_t)(((int64_t)scaled[i] * (int64_t)reciprocal) >> 32);
	}
}

static void __attribute__ ((__noinline__))
_variant_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	_variant(&v0->x, &result->x, 3U, false);
}

static void __attribute__ ((__noinline__))
_variant_all_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	_variant(&v0->x, &result->x, 3U, true);
}

static void __attribute__ ((__noinline__))
_variant_vec2(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
	_variant(&v0->x, &result->x, 2U, false);
}

static void __attribute__ ((__noinline__))
_variant_all_vec2(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
	_variant(&v0->x, &result->x, 2U, true);
}

static void __attribute__ ((__noinline__))
_control_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	_control(&v0->x, &result->x, 3U);
}

static void __attribute__ ((__noinline__))
_control_vec2(const fix16_vec2_t * __restrict v0, fix16_vec2_t * __restrict result)
{
	_control(&v0->x, &result->x, 2U);
}

/* The baseline: a call that does nothing, so the call through the pointer and the loop can be taken out. */
static void __attribute__ ((__noinline__))
_empty_vec3(const fix16_vec3_t * __restrict v0, fix16_vec3_t * __restrict result)
{
	(void)v0;
	(void)result;
}

/* Each function through a volatile pointer: with -flto it could be inlined into the loop or worked out from
 * constants, and neither the check nor the cost would then be the call a program makes. */
static vec3_unit_t volatile _vec3_exact = fix16_vec3_normalized;
static vec3_unit_t volatile _vec3_variant = _variant_vec3;
static vec3_unit_t volatile _vec3_variant_all = _variant_all_vec3;
static vec3_unit_t volatile _vec3_control = _control_vec3;
static vec2_unit_t volatile _vec2_exact = fix16_vec2_normalized;
static vec2_unit_t volatile _vec2_variant = _variant_vec2;
static vec2_unit_t volatile _vec2_variant_all = _variant_all_vec2;
static vec2_unit_t volatile _vec2_control = _control_vec2;
static vec3_unit_t volatile _vec3_empty = _empty_vec3;

static fix16_vec3_t _vec3[VEC_COUNT];
static fix16_vec2_t _vec2[VEC_COUNT];
static fix16_vec3_t _vec3_out[VEC_COUNT];
static fix16_vec2_t _vec2_out[VEC_COUNT];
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
	/* #628's: fix16_vec3_normalized 0.53 steps off there (#588's sweep). */
	_vec3[i++] = (fix16_vec3_t){ 100616314, -57557076, 23909852 };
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
	/* #628's: fix16_vec2_normalized 0.51 steps off there (#588's sweep). */
	_vec2[i++] = (fix16_vec2_t){ -500, -404 };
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
_timed_pass(uint32_t pass, char function, char version, char set)
{
	const uint32_t first = ((set == 's') ? 0U : SWEEP_COUNT);
	const uint32_t stride = ((set == 's') ? TIMING_SWEEP_STRIDE : 1U);
	const uint32_t end = ((set == 's') ? SWEEP_COUNT : (SWEEP_COUNT + RANGE_COUNT));
	const uint32_t count = (end - first) / stride;

	_pass_name[pass][0] = function;
	_pass_name[pass][1] = version;
	_pass_name[pass][2] = set;
	_pass_name[pass][3] = '\0';
	_calls[pass] = count;

	vec3_unit_t vec3_unit = NULL;
	vec2_unit_t vec2_unit = NULL;

	if (function == 'u') {
		vec3_unit = ((version == 'x') ? _vec3_exact : ((version == 'h') ? _vec3_variant : _vec3_variant_all));
	} else if (function == 'v') {
		vec2_unit = ((version == 'x') ? _vec2_exact : ((version == 'h') ? _vec2_variant : _vec2_variant_all));
	} else {
		vec3_unit = _vec3_empty;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf[pass]);
	cpu_perf_start(&_perf[pass]);
	if (vec3_unit != NULL) {
		for (uint32_t i = first; i < end; i += stride) {
			vec3_unit(&_vec3[i], &_vec3_out[i]);
		}
	} else {
		for (uint32_t i = first; i < end; i += stride) {
			vec2_unit(&_vec2[i], &_vec2_out[i]);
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
		_vec3_exact(&_vec3[i], &out);
		_record_vec3(&out);
		out = _vec3[i];
		fix16_vec3_normalize(&out);
		_record_vec3(&out);
		out = _vec3[i];
		fix16_vec3_normalize_start(&out);
		fix16_vec3_normalize_end(&out);
		_record_vec3(&out);
		_vec3_control(&_vec3[i], &out);
		_record_vec3(&out);
		_vec3_variant(&_vec3[i], &out);
		_record_vec3(&out);
	}

	for (uint32_t i = 0; i < VEC_COUNT; i++) {
		fix16_vec2_t out;

		_record_vec2(&_vec2[i]);
		_vec2_exact(&_vec2[i], &out);
		_record_vec2(&out);
		out = _vec2[i];
		fix16_vec2_normalize(&out);
		_record_vec2(&out);
		_vec2_control(&_vec2[i], &out);
		_record_vec2(&out);
		_vec2_variant(&_vec2[i], &out);
		_record_vec2(&out);
	}

	_record[1] = VEC_COUNT;
	_record[2] = VEC_COUNT;
	_record[3] = _record_at;
	_record[0] = RECORD_MAGIC;

	uint32_t pass = 0;

	_timed_pass(pass++, 'e', 'x', 's');
	for (uint32_t s = 0; s < TIMING_SET_COUNT; s++) {
		for (uint32_t f = 0; f < TIMING_FUNCTION_COUNT; f++) {
			for (uint32_t w = 0; w < TIMING_VARIANT_COUNT; w++) {
				for (uint32_t o = 0; o < TIMING_ORDER_COUNT; o++) {
					const char version = ((TIMING_ORDER[o] == 'x') ? 'x' : TIMING_VARIANTS[w]);

					_timed_pass(pass++, TIMING_FUNCTIONS[f], version, TIMING_SETS[s]);
				}
			}
		}
	}
	_timed_pass(pass++, 'e', 'x', 's');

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
