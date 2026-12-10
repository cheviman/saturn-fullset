/**
 *    Name:         main.c
 *    Description:  gamemath's entries that take the sine and cosine from the caller (#590), and the angle functions
 *                  that call them, on the SH-2: each entry over CASE_COUNT cases of its arguments and each angle
 *                  function over every one of the 65536 angles, each with its control, hashed by blocks and printed
 *                  over the master's SCI; fix16_rotation_sincos.py works the same hashes out from the arithmetic the
 *                  headers state and compares
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A hash line is "<sweep> <side> <function> <block> <hash>": sweep "entry" (the entry's cases) or "angle" (the
 *    angle function's angles), side "ours" or "control", the hash FNV-1a over the 32-bit words of each result in
 *    order (a 3x3 matrix's nine row by row, a 4x3's then its translation, a quaternion's x, y, z and w).
 *
 *    | function | entry                                  | angle function                      |
 *    |----------|----------------------------------------|-------------------------------------|
 *    | mx       | fix16_mat33_x_sincos_rotate            | fix16_mat33_x_rotate                |
 *    | my       | fix16_mat33_y_sincos_rotate            | fix16_mat33_y_rotate                |
 *    | mz       | fix16_mat33_z_sincos_rotate            | fix16_mat33_z_rotate                |
 *    | cx       | fix16_mat33_x_rotation_sincos_create   | fix16_mat33_x_rotation_create       |
 *    | cy       | fix16_mat33_y_rotation_sincos_create   | fix16_mat33_y_rotation_create       |
 *    | cz       | fix16_mat33_z_rotation_sincos_create   | fix16_mat33_z_rotation_create       |
 *    | cxyz     | fix16_mat33_rotation_sincos_create     | fix16_mat33_rotation_create         |
 *    | tx       | fix16_mat43_x_sincos_rotate            | fix16_mat43_x_rotate                |
 *    | ty       | fix16_mat43_y_sincos_rotate            | fix16_mat43_y_rotate                |
 *    | tz       | fix16_mat43_z_sincos_rotate            | fix16_mat43_z_rotate                |
 *    | euler    | fix16_quat_euler_sincos                | fix16_quat_euler                    |
 *    | axis     | fix16_quat_axis_sincos                 | fix16_quat_axis_angle               |
 *
 *    An entry's case k takes its words from _word(k, j), a fixed mix of k and j that the script repeats: the
 *    matrix, the result's words before the call, the sines and cosines and the axis. The words are taken whole or
 *    sign-extended from fewer bits (CASE_BITS), so both values past fix16's 1.0 and the wrap of a sum past 32 bits
 *    are in the sweep. An odd case turns the matrix in place (result is m0), an even one into another matrix. The
 *    entry's control is the same case with its first sine one step larger.
 *
 *    The angle sweep turns ANGLE_M33 or ANGLE_M43 in place, or creates into a matrix holding ANGLE_FILL's words,
 *    with the angle a (and 3a + ANGLE_Y_ADD, 5a + ANGLE_Z_ADD for the functions of three angles). Its control is
 *    the entry given fix16_sincos_trunc's sine and cosine instead of fix16_sincos's (of the half angle for the
 *    quaternions): the sweep must tell which sine the angle function took.
 *
 *    The cost lines, information only, are "cost <function> <CKS1-0> <ticks>": COST_CALLS calls of the angle
 *    function, then of its entry with fix16_sincos before it, each with the loop and the hash, at interrupt mask 15.
 *
 *    FIX16_ROTATION_SINCOS_ANGLES_ONLY 1 builds the angle sweep (ours side) and the angle functions' cost lines
 *    alone: the same program for a tree before #590, which has no entries, so their hashes and cycles can be compared
 *    before and after.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_mat33.h>
#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/fix16/fix16_quat.h>
#include <gamemath/fix16/fix16_trig.h>
#include <gamemath/fix16/fix16_trig_trunc.h>

/* 1 builds the angle functions' sweep and cost alone, ours side only: the same disc for a tree before #590,
 * which has no entries (fix16_rotation_sincos.py --angles-only). */
#if !defined(FIX16_ROTATION_SINCOS_ANGLES_ONLY)
#define FIX16_ROTATION_SINCOS_ANGLES_ONLY 0
#endif

/* The sides each sweep prints: ours and the control, or ours alone. */
#define SIDE_COUNT		(FIX16_ROTATION_SINCOS_ANGLES_ONLY ? 1U : 2U)

/* The entries' cases, hashed in blocks. */
#define CASE_COUNT		4096UL
#define CASE_BLOCKS		16UL
#define CASE_BLOCK		(CASE_COUNT / CASE_BLOCKS)
/* The bits a case's words keep, by k % 4: whole words, then sign-extended from 18, 20 and 24 bits (up to 2.0,
 * 8.0 and 128.0). */
#define CASE_BITS_COUNT		4UL

/* The angle sweep: the 65536 angles in blocks of 4096. */
#define TURN_ANGLES		65536UL
#define ANGLE_BLOCKS		16UL
#define ANGLE_BLOCK		(TURN_ANGLES / ANGLE_BLOCKS)
/* The second and third angle of the functions of three: 3a + ANGLE_Y_ADD and 5a + ANGLE_Z_ADD. */
#define ANGLE_Y_MUL		3UL
#define ANGLE_Y_ADD		0x1357UL
#define ANGLE_Z_MUL		5UL
#define ANGLE_Z_ADD		0x2468UL
/* The angle sweep's matrices and axis: _word(ANGLE_CASE, j) sign-extended from ANGLE_BITS (up to 2.0). */
#define ANGLE_CASE		0xA5A5UL
#define ANGLE_BITS		18U

/* _word's j for each argument of a case. */
#define J_M0			0U	/* 12 words: a 4x3 matrix, rotation row by row then translation */
#define J_FILL			12U	/* 12 words: the result before the call */
#define J_SC			24U	/* 6 words: sine and cosine of x, of y, of z */
#define J_AXIS			30U	/* 3 words: the axis */
#define J_STRIDE		64U

/* murmur3's 32-bit finaliser (fmix32): its two multipliers and three shifts. */
#define MIX_C1			0x85EBCA6BUL
#define MIX_C2			0xC2B2AE35UL
#define MIX_SEED		0x9E3779B9UL

/* FNV-1a over 32-bit words: the offset basis and the prime of 32 bits. */
#define FNV_OFFSET		0x811C9DC5UL
#define FNV_PRIME		0x01000193UL

/* The cost: calls in a pass, at the SH-2's interrupt mask 15 (SR's I3-I0) so nothing comes between. One pass
 * must stay under one FRC wrap (cpu/perf.h): the script checks it. */
#define COST_CALLS		256UL
#define TIMING_MASK		15U

/* The entry's control: its first sine one step (2^-16) larger. */
#define CONTROL_SIN_STEP	1

typedef enum {
	FN_MX,
	FN_MY,
	FN_MZ,
	FN_CX,
	FN_CY,
	FN_CZ,
	FN_CXYZ,
	FN_TX,
	FN_TY,
	FN_TZ,
	FN_EULER,
	FN_AXIS,
	FN_COUNT
} function_t;

static const char * const _names[FN_COUNT] = {
	"mx", "my", "mz", "cx", "cy", "cz", "cxyz", "tx", "ty", "tz", "euler", "axis"
};

static const uint32_t _case_bits[CASE_BITS_COUNT] = { 32U, 18U, 20U, 24U };

/* The arguments of one call: the six sines and cosines, the matrix, the result and the axis. */
typedef struct {
	fix16_t sc[6];
	fix16_mat43_t m0;
	fix16_mat43_t result;
	fix16_vec3_t axis;
	fix16_quat_t q;
	bool in_place;
} args_t;

static uint32_t _hash[2][2][FN_COUNT][ANGLE_BLOCKS];
static cpu_perf_t _perf;

/* Read through a volatile, so that with -flto no call is worked out by the compiler from a constant. */
static volatile uint32_t _base;

static uint32_t
_fnv(uint32_t h, uint32_t word)
{
	return (h ^ word) * FNV_PRIME;
}

static uint32_t
_word(uint32_t k, uint32_t j)
{
	uint32_t h = (k * J_STRIDE + j) ^ MIX_SEED;

	h ^= h >> 16;
	h *= MIX_C1;
	h ^= h >> 13;
	h *= MIX_C2;
	h ^= h >> 16;

	return h;
}

static fix16_t
_sext(uint32_t word, uint32_t bits)
{
	const uint32_t sign = 1UL << (bits - 1U);
	const uint32_t low = (bits == 32U) ? word : (word & ((sign << 1) - 1U));

	return (fix16_t)((low ^ sign) - sign);
}

static void
_mat43_words(uint32_t k, uint32_t j, uint32_t bits, fix16_mat43_t *m)
{
	fix16_t *w = (fix16_t *)m;

	for (uint32_t i = 0; i < 12U; i++) {
		w[i] = _sext(_word(k, j + i), bits);
	}
}

static uint32_t
_hash_words(uint32_t h, const void *p, uint32_t count)
{
	const fix16_t *w = (const fix16_t *)p;

	for (uint32_t i = 0; i < count; i++) {
		h = _fnv(h, (uint32_t)w[i]);
	}

	return h;
}

static uint32_t
_hash_quat(uint32_t h, const fix16_quat_t *q)
{
	h = _fnv(h, (uint32_t)q->comp.x);
	h = _fnv(h, (uint32_t)q->comp.y);
	h = _fnv(h, (uint32_t)q->comp.z);

	return _fnv(h, (uint32_t)q->w);
}

#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
/* Calls the entry with the arguments and hashes its result. */
static uint32_t
_entry_call(function_t fn, args_t *a, uint32_t h)
{
	fix16_mat43_t *r = &a->result;
	const fix16_t *sc = a->sc;

	if (a->in_place) {
		*r = a->m0;
	}

	const fix16_mat43_t *m0 = a->in_place ? r : &a->m0;

	switch (fn) {
	case FN_MX:
		fix16_mat33_x_sincos_rotate(&m0->rotation, sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_MY:
		fix16_mat33_y_sincos_rotate(&m0->rotation, sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_MZ:
		fix16_mat33_z_sincos_rotate(&m0->rotation, sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CX:
		fix16_mat33_x_rotation_sincos_create(sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CY:
		fix16_mat33_y_rotation_sincos_create(sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CZ:
		fix16_mat33_z_rotation_sincos_create(sc[0], sc[1], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CXYZ:
		fix16_mat33_rotation_sincos_create(sc[0], sc[1], sc[2], sc[3], sc[4], sc[5], &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_TX:
		fix16_mat43_x_sincos_rotate(m0, sc[0], sc[1], r);
		return _hash_words(h, r, 12U);
	case FN_TY:
		fix16_mat43_y_sincos_rotate(m0, sc[0], sc[1], r);
		return _hash_words(h, r, 12U);
	case FN_TZ:
		fix16_mat43_z_sincos_rotate(m0, sc[0], sc[1], r);
		return _hash_words(h, r, 12U);
	case FN_EULER:
		fix16_quat_euler_sincos(sc[0], sc[1], sc[2], sc[3], sc[4], sc[5], &a->q);
		return _hash_quat(h, &a->q);
	default:
		fix16_quat_axis_sincos(&a->axis, sc[0], sc[1], &a->q);
		return _hash_quat(h, &a->q);
	}
}

/* Case k's arguments; side 1, the control, has its first sine one step larger. */
static void
_entry_args(uint32_t k, uint32_t side, args_t *a)
{
	const uint32_t bits = _case_bits[k % CASE_BITS_COUNT];

	_mat43_words(k, J_M0, bits, &a->m0);
	_mat43_words(k, J_FILL, bits, &a->result);
	for (uint32_t i = 0; i < 6U; i++) {
		a->sc[i] = _sext(_word(k, J_SC + i), bits);
	}
	a->axis.x = _sext(_word(k, J_AXIS), bits);
	a->axis.y = _sext(_word(k, J_AXIS + 1U), bits);
	a->axis.z = _sext(_word(k, J_AXIS + 2U), bits);
	a->in_place = ((k & 1U) != 0U);

	if (side != 0U) {
		a->sc[0] += CONTROL_SIN_STEP;
	}
}

#endif /* !FIX16_ROTATION_SINCOS_ANGLES_ONLY */

static angle_t
_angle_y(uint32_t a)
{
	return (angle_t)(uint16_t)(a * ANGLE_Y_MUL + ANGLE_Y_ADD);
}

static angle_t
_angle_z(uint32_t a)
{
	return (angle_t)(uint16_t)(a * ANGLE_Z_MUL + ANGLE_Z_ADD);
}

/* The quaternions' half angle, as fix16_quat.c takes it. */
static angle_t
_half(angle_t a)
{
	return (angle_t)(angle_int32_to(a) >> 1);
}

/* The angle sweep's arguments before each call: the matrix to turn in place or the one to create into. */
static void
_angle_args(args_t *a)
{
	_mat43_words(ANGLE_CASE, J_M0, ANGLE_BITS, &a->m0);
	_mat43_words(ANGLE_CASE, J_FILL, ANGLE_BITS, &a->result);
	a->axis.x = _sext(_word(ANGLE_CASE, J_AXIS), ANGLE_BITS);
	a->axis.y = _sext(_word(ANGLE_CASE, J_AXIS + 1U), ANGLE_BITS);
	a->axis.z = _sext(_word(ANGLE_CASE, J_AXIS + 2U), ANGLE_BITS);
	a->in_place = true;
}

/* The angle function at angle u (side 0), or its entry with fix16_sincos_trunc's values (side 1). */
static uint32_t
_angle_call(function_t fn, uint32_t side, uint32_t u, args_t *a, uint32_t h)
{
	const angle_t ax = (angle_t)(uint16_t)u;
	const angle_t ay = _angle_y(u);
	const angle_t az = _angle_z(u);
	fix16_mat43_t *r = &a->result;

#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
	if (side != 0U) {
		const bool quat = (fn == FN_EULER) || (fn == FN_AXIS);

		fix16_sincos_trunc(quat ? _half(ax) : ax, &a->sc[0], &a->sc[1]);
		fix16_sincos_trunc(quat ? _half(ay) : ay, &a->sc[2], &a->sc[3]);
		fix16_sincos_trunc(quat ? _half(az) : az, &a->sc[4], &a->sc[5]);

		return _entry_call(fn, a, h);
	}
#else
	(void)side;
#endif

	switch (fn) {
	case FN_MX:
		*r = a->m0;
		fix16_mat33_x_rotate(&r->rotation, ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_MY:
		*r = a->m0;
		fix16_mat33_y_rotate(&r->rotation, ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_MZ:
		*r = a->m0;
		fix16_mat33_z_rotate(&r->rotation, ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CX:
		fix16_mat33_x_rotation_create(ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CY:
		fix16_mat33_y_rotation_create(ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CZ:
		fix16_mat33_z_rotation_create(ax, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_CXYZ:
		fix16_mat33_rotation_create(ax, ay, az, &r->rotation);
		return _hash_words(h, &r->rotation, 9U);
	case FN_TX:
		*r = a->m0;
		fix16_mat43_x_rotate(r, ax, r);
		return _hash_words(h, r, 12U);
	case FN_TY:
		*r = a->m0;
		fix16_mat43_y_rotate(r, ax, r);
		return _hash_words(h, r, 12U);
	case FN_TZ:
		*r = a->m0;
		fix16_mat43_z_rotate(r, ax, r);
		return _hash_words(h, r, 12U);
	case FN_EULER:
		fix16_quat_euler(ax, ay, az, &a->q);
		return _hash_quat(h, &a->q);
	default:
		fix16_quat_axis_angle(&a->axis, ax, &a->q);
		return _hash_quat(h, &a->q);
	}
}

#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
/* The entry with fix16_sincos's values, for the cost lines: what a program that takes its own sine pays. */
static uint32_t
_entry_fix16_sincos(function_t fn, uint32_t u, args_t *a, uint32_t h)
{
	const bool quat = (fn == FN_EULER) || (fn == FN_AXIS);
	const angle_t ax = (angle_t)(uint16_t)u;

	fix16_sincos(quat ? _half(ax) : ax, &a->sc[0], &a->sc[1]);
	if ((fn == FN_CXYZ) || (fn == FN_EULER)) {
		const angle_t ay = _angle_y(u);
		const angle_t az = _angle_z(u);

		fix16_sincos(quat ? _half(ay) : ay, &a->sc[2], &a->sc[3]);
		fix16_sincos(quat ? _half(az) : az, &a->sc[4], &a->sc[5]);
	}

	return _entry_call(fn, a, h);
}
#endif /* !FIX16_ROTATION_SINCOS_ANGLES_ONLY */

static void
_cost(function_t fn, bool entry)
{
	static args_t a;
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t h = FNV_OFFSET;

	_angle_args(&a);

	cpu_intc_mask_set(TIMING_MASK);
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	for (uint32_t i = 0; i < COST_CALLS; i++) {
		const uint32_t u = (_base + i * (TURN_ANGLES / COST_CALLS)) & (TURN_ANGLES - 1U);

#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
		h = entry ? _entry_fix16_sincos(fn, u, &a, h) : _angle_call(fn, 0U, u, &a, h);
#else
		h = _angle_call(fn, 0U, u, &a, h);
#endif
	}
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(mask);

	printf("cost %s_%s %u %lu %08lX\n", _names[fn], entry ? "entry" : "angle", (unsigned int)_perf.clock_div,
		(unsigned long)cpu_perf_ticks_get(&_perf), (unsigned long)h);
}

int
main(void)
{
	static args_t a;

	cpu_perf_init();

#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
	for (uint32_t side = 0; side < SIDE_COUNT; side++) {
		for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
			for (uint32_t b = 0; b < CASE_BLOCKS; b++) {
				uint32_t h = FNV_OFFSET;

				for (uint32_t i = 0; i < CASE_BLOCK; i++) {
					_entry_args(_base + b * CASE_BLOCK + i, side, &a);
					h = _entry_call((function_t)fn, &a, h);
				}
				_hash[0][side][fn][b] = h;
			}
		}
	}
#endif

	for (uint32_t side = 0; side < SIDE_COUNT; side++) {
		for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
			_angle_args(&a);
			for (uint32_t b = 0; b < ANGLE_BLOCKS; b++) {
				uint32_t h = FNV_OFFSET;

				for (uint32_t i = 0; i < ANGLE_BLOCK; i++) {
					h = _angle_call((function_t)fn, side, _base + b * ANGLE_BLOCK + i, &a, h);
				}
				_hash[1][side][fn][b] = h;
			}
		}
	}

	for (uint32_t sweep = (FIX16_ROTATION_SINCOS_ANGLES_ONLY ? 1U : 0U); sweep < 2U; sweep++) {
		for (uint32_t side = 0; side < SIDE_COUNT; side++) {
			for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
				const uint32_t blocks = (sweep == 0U) ? CASE_BLOCKS : ANGLE_BLOCKS;

				for (uint32_t b = 0; b < blocks; b++) {
					printf("%s %s %s %lu %08lX\n", (sweep == 0U) ? "entry" : "angle",
						(side == 0U) ? "ours" : "control", _names[fn], (unsigned long)b,
						(unsigned long)_hash[sweep][side][fn][b]);
				}
			}
		}
	}

	for (uint32_t fn = 0; fn < FN_COUNT; fn++) {
		_cost((function_t)fn, false);
#if !FIX16_ROTATION_SINCOS_ANGLES_ONLY
		_cost((function_t)fn, true);
#endif
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
