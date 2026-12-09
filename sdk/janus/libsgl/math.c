/**
 *    Name:         math.c
 *    Description:  SGL's math module (#18): the matrix stack, the transforms and the point and vector
 *                  products, from spec/sgl/math.md, over gamemath's fix16_mat43_stack_t (#569)
 *    Version:      0.3.0
 *    Created:      28-11-2026
 *    Modified:     08-12-2026 (0.2.0: the stack and its products are gamemath's, #569; 0.3.0: the sine is
 *                  gamemath's with SGL's exceptions over it, #576)
 *    Author:       Sebastian Toyos
 *
 *    The conventions are math_internal.h's. What math.md doesn't settle is //? at its place, with its issue:
 *    the rounding and the sine are #256, the stack's depth and starting level #255.
 *
 *    The stack, the transforms, and the point and vector products are gamemath's (fix16_mat43_stack.h): each of
 *    their elements is one exact sum of products floored by 2^16, as SGL's are (math.md's slMultiMatrix and
 *    slCalcPoint, #256), so SGL's matrix comes out bit for bit with its layout turned where it crosses the face
 *    (_sgl_matrix_from, _sgl_matrix_to). The sine and cosine are gamemath's too, at SGL's 32768 steps, with SGL's
 *    errors over them marked `SGL exception:` (#576). What stays SGL's own is marked where it is: the depth and
 *    the start level (#255), slTransposeMatrix's cleared translation, slRotAX, slInversMatrix and slLookAt (their
 *    arithmetic isn't gamemath's: fix16_quat_axis_angle normalizes the axis, fix16_mat43_invert transposes, and
 *    fix16_mat43_lookat takes an up vector), and the address slCalcPoint returns.
 */

#include <stddef.h>

#include <gamemath/fix16/fix16_mat43_stack.h>
#include <gamemath/fix16/fix16_trig_trunc.h>

#include "math_internal.h"

/* SGL's sine and cosine (math.md, "The sine and cosine of the rotations", #256) are gamemath's
 * fix16_sincos_trunc_step with SGL's choice of 32768 steps a turn, the angle's lowest bit unused (#576): the true
 * values truncated toward zero, which libsgl passes its angle to as it is. */
#define SGL_SINE_STEP_SHIFT	1

/* SGL exception: where SGL's sine and cosine are wrong, SGL's values over gamemath's (#576, Sebas 08-12-2026:
 * ours stays right, libsgl keeps SGL's error on top). The sine differs at 2 of the 32768 steps (3/8 and 7/8 of the
 * turn: B503 in size where the true value truncated is B504), the cosine at 3891 (the same two a quarter before,
 * and 3889 of the last eighth's 4096 steps, where SGL's is larger by 1 to 9). sine_table.inc lists them;
 * gen_sine.py finds them by comparing math.md's table with gamemath's and checks that both together rebuild
 * math.md's 65536 pairs. */
#include "sine_table.inc"

#define SGL_SINE_STEPS		32768
#define SGL_SINE_QUARTER	(SGL_SINE_STEPS / 4)
#define SGL_SINE_LAST_EIGHTH	(SGL_SINE_STEPS - SGL_SINE_STEPS / 8)
/* An addition of the cosine's last eighth: four bits, two to a byte. */
#define SGL_ADD_BITS		4
#define SGL_ADD_MASK		0x0F

uint32_t
_sgl_sine_quarter_get(uint32_t step)
{
	FIXED sine;
	FIXED cosine;

	/* The quarter wave's steps, 0 to 8191 (the step taken modulo a quarter, as before), are gamemath's at the angle
	 * 2 step: no exception of SGL's sine falls in them. */
	fix16_sincos_trunc_step((angle_t)((step & (SGL_SINE_QUARTER - 1)) << SGL_SINE_STEP_SHIFT), SGL_SINE_STEP_SHIFT,
	    &sine, &cosine);

	return (uint32_t)sine;
}

void
_sgl_sincos(ANGLE angle, FIXED *sine, FIXED *cosine)
{
	fix16_sincos_trunc_step(angle, SGL_SINE_STEP_SHIFT, sine, cosine);

	/* SGL exception: SGL's values at the steps sine_table.inc lists. */
	const uint32_t i = (uint32_t)(uint16_t)angle >> SGL_SINE_STEP_SHIFT;

	for (uint32_t k = 0; k < SGL_SINE_EXCEPTION_COUNT; k++) {
		if (i == _sgl_sine_exception_step[k]) {
			*sine = _sgl_sine_exception_value[k];
		}
	}
	for (uint32_t k = 0; k < SGL_COSINE_EXCEPTION_COUNT; k++) {
		if (i == _sgl_cosine_exception_step[k]) {
			*cosine = _sgl_cosine_exception_value[k];
		}
	}
	if (i >= SGL_SINE_LAST_EIGHTH) {
		const uint32_t k = i - SGL_SINE_LAST_EIGHTH;

		*cosine += (_sgl_cosine_last_eighth_add[k >> 1] >> ((k & 1) * SGL_ADD_BITS)) & SGL_ADD_MASK;
	}
}

/* The stack's levels. A program starts with SGL_MATRIX_START_LEVEL unit matrices above a unit one (math.md), as
 * _sgl_matrix_reset leaves them: here before any code runs. */
#define SGL_UNIT_MAT43_INIT	{ { { { SGL_FIXED_ONE, 0, 0 }, { 0, SGL_FIXED_ONE, 0 }, { 0, 0, SGL_FIXED_ONE } } }, { 0, 0, 0 } }

static fix16_mat43_t _sgl_matrices[SGL_MATRIX_STACK_DEPTH] = {
	SGL_UNIT_MAT43_INIT,
	SGL_UNIT_MAT43_INIT,
};

static fix16_mat43_stack_t _sgl_matrix_stack = {
	.matrices = _sgl_matrices,
	.depth = SGL_MATRIX_STACK_DEPTH,
	.level = SGL_MATRIX_START_LEVEL
};

void
_sgl_matrix_reset(void)
{
	fix16_mat43_stack_init(&_sgl_matrix_stack, _sgl_matrices, SGL_MATRIX_STACK_DEPTH);
	for (uint32_t i = 0; i < SGL_MATRIX_START_LEVEL; i++) {
		(void)fix16_mat43_stack_identity_push(&_sgl_matrix_stack);
	}
}

static fix16_mat43_t *
_sgl_current(void)
{
	return fix16_mat43_stack_top(&_sgl_matrix_stack);
}

/* SGL's MATRIX into gamemath's layout: m[i][j] (i < 3) is the rotation's row j, component i; row 3 the
 * translation. */
static void
_sgl_matrix_from(fix16_mat43_t *out, FIXED (*m)[SGL_MATRIX_COLS])
{
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		fix16_vec3_t * const row = &out->rotation.row[j];

		row->x = m[0][j];
		row->y = m[1][j];
		row->z = m[2][j];
	}
	out->translation.x = m[SGL_MATRIX_ROW_T][0];
	out->translation.y = m[SGL_MATRIX_ROW_T][1];
	out->translation.z = m[SGL_MATRIX_ROW_T][2];
}

/* gamemath's layout into SGL's MATRIX. */
static void
_sgl_matrix_to(FIXED (*m)[SGL_MATRIX_COLS], const fix16_mat43_t *in)
{
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		const fix16_vec3_t * const row = &in->rotation.row[j];

		m[0][j] = row->x;
		m[1][j] = row->y;
		m[2][j] = row->z;
	}
	m[SGL_MATRIX_ROW_T][0] = in->translation.x;
	m[SGL_MATRIX_ROW_T][1] = in->translation.y;
	m[SGL_MATRIX_ROW_T][2] = in->translation.z;
}

/* The current matrix becomes t x current, t in SGL's layout: gamemath's current x t, t's transform first. */
static void
_sgl_matrix_apply(FIXED (*t)[SGL_MATRIX_COLS])
{
	fix16_mat43_t m;

	_sgl_matrix_from(&m, t);
	fix16_mat43_inplace_mul(_sgl_current(), &m);
}

void
slGetMatrix(FIXED (*m)[3])
{
	/* Copies the current matrix to m (math.md: the unit current matrix reads back as the unit rotation). */
	_sgl_matrix_to(m, _sgl_current());
}

void
slLoadMatrix(FIXED (*m)[3])
{
	/* The current matrix becomes m (math.md: rows 1..12 read back exactly). */
	_sgl_matrix_from(_sgl_current(), m);
}

void
slUnitMatrix(FIXED (*m)[3])
{
	/* m becomes the unit matrix; CURRENT means the current matrix (math.md). */
	if (m == NULL) {
		fix16_mat43_identity(_sgl_current());
	} else {
		fix16_mat43_t unit;

		fix16_mat43_identity(&unit);
		_sgl_matrix_to(m, &unit);
	}
}

void
slUnitAngle(FIXED (*m)[3])
{
	/* m's rotation rows become unit, its translation stays (math.md: a unit matrix after it). */
	//? The record can't tell whether row 3 is kept (#256).
	if (m == NULL) {
		fix16_mat33_identity(&_sgl_current()->rotation);
	} else {
		fix16_mat43_t t;

		_sgl_matrix_from(&t, m);
		fix16_mat33_identity(&t.rotation);
		_sgl_matrix_to(m, &t);
	}
}

void
slUnitTranslate(FIXED (*m)[3])
{
	/* m's translation row becomes 0, its rotation stays (math.md: after slTranslate and slRotZ, the rotation is left and the translation is 0). */
	if (m == NULL) {
		fix16_vec3_zero(&_sgl_current()->translation);
	} else {
		fix16_mat43_t t;

		_sgl_matrix_from(&t, m);
		fix16_vec3_zero(&t.translation);
		_sgl_matrix_to(m, &t);
	}
}

bool
slPushMatrix(void)
{
	/* Pushes the current matrix onto the stack (math.md: three calls returned 1, 1, 1). */
	//? What SGL does when the stack is full is not measured (#255): here nothing changes and it returns 0.
	return fix16_mat43_stack_push(&_sgl_matrix_stack);
}

bool
slPushUnitMatrix(void)
{
	/* Pushes the unit matrix onto the stack (math.md: 1, 1, 1). */
	return fix16_mat43_stack_identity_push(&_sgl_matrix_stack);
}

bool
slPopMatrix(void)
{
	/* Pops the matrix stack (math.md: after slInitSystem, three calls returned 1, 0, 0, so the start level is 1). */
	return fix16_mat43_stack_pop(&_sgl_matrix_stack);
}

void
slMultiMatrix(FIXED (*m)[3])
{
	/* //? The order (m x current, not current x m) is not settled by the record (#256). */
	_sgl_matrix_apply(m);
}

void
slTranslate(FIXED x, FIXED y, FIXED z)
{
	/* Row 3 of T x current: the old translation plus the new one rotated by the current matrix (math.md:
	 * on a unit matrix row 3 becomes (10, -4, 3.5)). */
	const fix16_vec3_t v = { x, y, z };

	fix16_mat43_inplace_translate(_sgl_current(), &v);
}

void
slScale(FIXED x, FIXED y, FIXED z)
{
	/* Rows 0 to 2 scaled, row 3 untouched (math.md: the diagonal (2, 0.5, 3) on a unit matrix): gamemath's columns
	 * x, y and z. */
	const fix16_vec3_t v = { x, y, z };

	fix16_mat43_inplace_scale(_sgl_current(), &v);
}

void
slRotXSC(FIXED s, FIXED c)
{
	/* Rows 1 and 2 mixed, row 0 and row 3 untouched (math.md: (0,c,s) and (0,-s,c) on a unit matrix). */
	fix16_mat43_inplace_x_sincos_rotate(_sgl_current(), s, c);
}

void
slRotYSC(FIXED s, FIXED c)
{
	/* Rows 0 and 2 mixed, row 1 and row 3 untouched (math.md: (c,0,-s) and (s,0,c) on a unit matrix). */
	fix16_mat43_inplace_y_sincos_rotate(_sgl_current(), s, c);
}

void
slRotZSC(FIXED s, FIXED c)
{
	/* Rows 0 and 1 mixed, row 2 and row 3 untouched (math.md: (c,s,0) and (-s,c,0) on a unit matrix). */
	fix16_mat43_inplace_z_sincos_rotate(_sgl_current(), s, c);
}

void
slRotX(ANGLE a)
{
	FIXED s, c;

	/* slRotXSC with the angle's sine and cosine (math.md): gamemath's at SGL's 32768 steps, with SGL's exceptions
	 * (_sgl_sincos, #256, #576). */
	_sgl_sincos(a, &s, &c);
	slRotXSC(s, c);
}

void
slRotY(ANGLE a)
{
	FIXED s, c;

	/* slRotYSC with the angle's sine and cosine (math.md). */
	_sgl_sincos(a, &s, &c);
	slRotYSC(s, c);
}

void
slRotZ(ANGLE a)
{
	FIXED s, c;

	/* slRotZSC with the angle's sine and cosine (math.md). */
	_sgl_sincos(a, &s, &c);
	slRotZSC(s, c);
}

void
slRotAX(FIXED x, FIXED y, FIXED z, ANGLE a)
{
	sgl_matrix_t r;
	FIXED s, c, t;
	FIXED xy, yz, xz;

	/* Rodrigues' formula, the axis taken as it is (math.md: (1,0,1) leaves 1.0 on the diagonal;
	 * axis (12.75, 0, 1) gives 22.6350 as R[0][0]). */
	_sgl_sincos(a, &s, &c);
	t = SGL_FIXED_ONE - c;

	xy = _sgl_mul(x, y);
	yz = _sgl_mul(y, z);
	xz = _sgl_mul(x, z);

	r[0][0] = c + _sgl_mul(_sgl_mul(x, x), t);
	r[0][1] = _sgl_mul(xy, t) + _sgl_mul(z, s);
	r[0][2] = _sgl_mul(xz, t) - _sgl_mul(y, s);

	r[1][0] = _sgl_mul(xy, t) - _sgl_mul(z, s);
	r[1][1] = c + _sgl_mul(_sgl_mul(y, y), t);
	r[1][2] = _sgl_mul(yz, t) + _sgl_mul(x, s);

	r[2][0] = _sgl_mul(xz, t) + _sgl_mul(y, s);
	r[2][1] = _sgl_mul(yz, t) - _sgl_mul(x, s);
	r[2][2] = c + _sgl_mul(_sgl_mul(z, z), t);

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		r[SGL_MATRIX_ROW_T][j] = 0;
	}

	_sgl_matrix_apply(r);
}
/* The rotation part is transposed in place and the translation is dropped (record: rows 1..9 with
 * translation 10, 11, 12 become 1,4,7; 2,5,8; 3,6,9 and a zero row 3). The transpose is gamemath's, of the same
 * rotation in either layout; the dropped translation is SGL's (math.md). */
void
slTransposeMatrix(void)
{
	fix16_mat43_t * const m = _sgl_current();

	fix16_mat33_inplace_transpose(&m->rotation);
	fix16_vec3_zero(&m->translation);
}

/* The current matrix becomes its inverse as an affine transform (record: after slTranslate(10, -4, 3) and
 * slRotY(30 degrees) the rotation read back is the transpose, with DDB9 where DDB8 was in row 2, and the
 * translation (-7.1601, 4.0, -7.5938)). */

/* slInversMatrix's translation keeps the sum's bits from 24 up (math.md, #256). */
#define SGL_INV_T_DIVISOR	((int64_t)1 << 24)
#define SGL_INV_T_LOST_BITS	8

void
slInversMatrix(void)
{
	sgl_matrix_t m;

	_sgl_matrix_to(m, _sgl_current());

	FIXED a00 = m[0][0], a01 = m[0][1], a02 = m[0][2];
	FIXED a10 = m[1][0], a11 = m[1][1], a12 = m[1][2];
	FIXED a20 = m[2][0], a21 = m[2][1], a22 = m[2][2];
	FIXED t0 = m[SGL_MATRIX_ROW_T][0], t1 = m[SGL_MATRIX_ROW_T][1], t2 = m[SGL_MATRIX_ROW_T][2];
	FIXED det;

	det = _sgl_mul(a00, _sgl_mul(a11, a22) - _sgl_mul(a12, a21))
	    - _sgl_mul(a01, _sgl_mul(a10, a22) - _sgl_mul(a12, a20))
	    + _sgl_mul(a02, _sgl_mul(a10, a21) - _sgl_mul(a11, a20));

	//? Not measured: whether SGL touches the matrix when the determinant is zero (#256).
	if (det == 0) {
		return;
	}

	/* Cofactors of A, cof[i][j] = (-1)^(i+j) times the minor. */
	FIXED c00 = _sgl_mul(a11, a22) - _sgl_mul(a12, a21);
	FIXED c01 = -(_sgl_mul(a10, a22) - _sgl_mul(a12, a20));
	FIXED c02 = _sgl_mul(a10, a21) - _sgl_mul(a11, a20);
	FIXED c10 = -(_sgl_mul(a01, a22) - _sgl_mul(a02, a21));
	FIXED c11 = _sgl_mul(a00, a22) - _sgl_mul(a02, a20);
	FIXED c12 = -(_sgl_mul(a00, a21) - _sgl_mul(a01, a20));
	FIXED c20 = _sgl_mul(a01, a12) - _sgl_mul(a02, a11);
	FIXED c21 = -(_sgl_mul(a00, a12) - _sgl_mul(a02, a10));
	FIXED c22 = _sgl_mul(a00, a11) - _sgl_mul(a01, a10);

	/* inv[i][j] = cof[j][i] * 65536 / det: the adjugate (cofactor transposed) scaled by 1/det. */
	for (uint32_t i = 0; i < SGL_MATRIX_ROW_T; i++) {
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			FIXED cof;

			switch (i * SGL_MATRIX_COLS + j) {
			case 0: cof = c00; break;
			case 1: cof = c10; break;
			case 2: cof = c20; break;
			case 3: cof = c01; break;
			case 4: cof = c11; break;
			case 5: cof = c21; break;
			case 6: cof = c02; break;
			case 7: cof = c12; break;
			case 8: cof = c22; break;
			default: cof = 0; break;
			}

			m[i][j] = (FIXED)(((int64_t)cof << SGL_FIXED_SHIFT) / (int64_t)det);
		}
	}

	/* The new translation: -(t . inv) with its low 8 bits lost, -(trunc(sum / 2^24) << 8): math.md's rule for
	 * a diagonal's translation (#256), which gives 488 of records/slInversMatrix.txt's 646 cases where the
	 * whole sum shifted by 16 gives 453. //? The rotation part's arithmetic is not found for the general
	 * matrix (math.md lists the dead models): cofactors over the determinant here. */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		const int64_t sum = (int64_t)t0 * m[0][j] + (int64_t)t1 * m[1][j] + (int64_t)t2 * m[2][j];

		m[SGL_MATRIX_ROW_T][j] = -(FIXED)((sum / SGL_INV_T_DIVISOR) << SGL_INV_T_LOST_BITS);
	}

	_sgl_matrix_from(_sgl_current(), m);
}

/* The current matrix applied to the point (x, y, z): out[j] = x*row0[j] + y*row1[j] + z*row2[j] + row3[j]
 * (record: on a unit matrix out is (x, y, z)), gamemath's point through the matrix. */
FIXED
slCalcPoint(FIXED x, FIXED y, FIXED z, FIXED *out)
{
	const fix16_vec3_t point = { x, y, z };
	fix16_vec3_t result;

	fix16_mat43_pos3_mul(_sgl_current(), &point, &result);
	out[0] = result.x;
	out[1] = result.y;
	out[2] = result.z;

	//? The records return a work RAM address that is the same for every call with the same out buffer
	//? (060066AC in round 1, 0600694C in round 2's binary), which the spec does not name (#256).
	return (FIXED)(uintptr_t)out;
}

/* The current matrix's rotation applied to the vector src, no translation: dst[j] = src.x*row0[j] +
 * src.y*row1[j] + src.z*row2[j], gamemath's vector through the matrix. src may be dst. */
FIXED
slCalcVector(FIXED *src, FIXED *dst)
{
	const fix16_vec3_t vector = { src[0], src[1], src[2] };
	fix16_vec3_t result;

	fix16_mat43_vec3_mul(_sgl_current(), &vector, &result);
	dst[0] = result.x;
	dst[1] = result.y;
	dst[2] = result.z;

	//? No return value was measured (#256); it follows slCalcPoint's.
	return (FIXED)(uintptr_t)dst;
}

/* slLookAt (math.md, #256): with d = target - camera, H and L the integer roots of the 64-bit sums of the
 * squares of (dx, dz) and of (dx, dy, dz), cy = trunc(dz 2^16 / H), sy = trunc(dx 2^16 / H), cp = trunc(H 2^16
 * / L), sp = trunc(dy 2^16 / L), the view is rows (cy, f(-sy sp), f(sy cp)), (0, cp, sp), (-sy, f(-cy sp),
 * f(cy cp)), f the product floored with the sign taken first. The angle turns its columns 0 and 1 by the sine
 * table, and the camera is taken off as slTranslate does: after a unit matrix that is math.md's translation,
 * floor(sum of -camera[i] M[i][j] / 2^16), and after another matrix it gives case 5 word for word. */
static uint64_t
_sgl_isqrt64(uint64_t v)
{
	uint64_t result = 0;
	uint64_t bit = (uint64_t)1 << 62;

	while (bit > v) {
		bit >>= 2;
	}

	/* floor(sqrt(v)) bit by bit: result holds the root found so far, shifted left by the bits still to find. */
	while (bit != 0) {
		const uint64_t candidate = result + bit;

		result >>= 1;
		if (v >= candidate) {
			v -= candidate;
			result += bit;
		}

		bit >>= 2;
	}

	return result;
}

static FIXED
_sgl_ratio(FIXED a, FIXED b)
{
	return (FIXED)(((int64_t)a << SGL_FIXED_SHIFT) / b);
}

void
slLookAt(FIXED *cam, FIXED *target, ANGLE angle)
{
	const FIXED dx = target[0] - cam[0];
	const FIXED dy = target[1] - cam[1];
	const FIXED dz = target[2] - cam[2];
	const FIXED h = (FIXED)_sgl_isqrt64((uint64_t)((int64_t)dx * dx + (int64_t)dz * dz));
	const FIXED l = (FIXED)_sgl_isqrt64((uint64_t)((int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz));

	//? The view straight up or down (H = 0) and SGL's root for directions under a unit are not reached
	//? (math.md, #256): left as the current matrix here.
	if ((h == 0) || (l == 0)) {
		return;
	}

	const FIXED cy = _sgl_ratio(dz, h);
	const FIXED sy = _sgl_ratio(dx, h);
	const FIXED cp = _sgl_ratio(h, l);
	const FIXED sp = _sgl_ratio(dy, l);

	sgl_matrix_t v = {
		{ cy, _sgl_mul(-sy, sp), _sgl_mul(sy, cp) },
		{ 0, cp, sp },
		{ -sy, _sgl_mul(-cy, sp), _sgl_mul(cy, cp) },
		{ 0, 0, 0 },
	};

	/* The turn: V times the rows (c, s, 0), (-s, c, 0), (0, 0, 1), each element one 64-bit sum floored. //? It
	 * misses the last bit in 58 of math.md's 258 turned words (#256). */
	FIXED s;
	FIXED c;

	_sgl_sincos(angle, &s, &c);

	for (uint32_t i = 0; i < SGL_MATRIX_ROW_T; i++) {
		const FIXED col0 = v[i][0];
		const FIXED col1 = v[i][1];

		v[i][0] = _sgl_dot3(col0, c, col1, -s, 0, 0);
		v[i][1] = _sgl_dot3(col0, s, col1, c, 0, 0);
	}

	_sgl_matrix_apply(v);
	slTranslate(-cam[0], -cam[1], -cam[2]);
}
