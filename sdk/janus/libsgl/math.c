/**
 *    Name:         math.c
 *    Description:  SGL's math module (#18): the matrix stack, the transforms and the point and vector
 *                  products, from spec/sgl/math.md
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The conventions are math_internal.h's. What math.md doesn't settle is //? at its place, with its issue:
 *    the rounding and the sine are #256, the stack's depth and starting level #255.
 */

#include <stddef.h>
#include <string.h>

#include "math_internal.h"

/* SGL's sine: 32768 steps, the angle's lowest bit unused (math.md, "The sine and cosine of the rotations",
 * #256). sine_table.inc holds the quarter wave and the cosine's digits; gen_sine.py writes it from math.md
 * and checks the 65536 pairs against the SHA-256 math.md gives. */
#include "sine_table.inc"

#define SGL_SINE_STEPS		32768
#define SGL_SINE_HALF		(SGL_SINE_STEPS / 2)
#define SGL_SINE_QUARTER	(SGL_SINE_STEPS / 4)
#define SGL_SINE_LAST_EIGHTH	(SGL_SINE_STEPS - SGL_SINE_STEPS / 8)
#define SGL_SINE_STEP_SHIFT	1
#define SGL_SINE_STEP_MASK	(SGL_SINE_STEPS - 1)

/* math.md's two steps where the sine is not the rule's: 3/8 and 7/8 of the turn give B503 in size where the
 * rule's truncation gives B504. */
#define SGL_SINE_EXCEPTION_3_8	0x3000
#define SGL_SINE_EXCEPTION_7_8	0x7000
#define SGL_SINE_EXCEPTION_SIZE	0x0000B503

/* A digit of the cosine's last eighth: four bits, two to a byte. */
#define SGL_DIGIT_BITS		4
#define SGL_DIGIT_MASK		0x0F

static FIXED
_sgl_sine_step(uint32_t i)
{
	i &= SGL_SINE_STEP_MASK;

	if (i == SGL_SINE_EXCEPTION_3_8) {
		return SGL_SINE_EXCEPTION_SIZE;
	}
	if (i == SGL_SINE_EXCEPTION_7_8) {
		return -SGL_SINE_EXCEPTION_SIZE;
	}

	/* The rule truncates toward zero, so the second quarter mirrors the first and the second half is the
	 * first's negative, step for step (gen_sine.py checks the rebuild against the whole table). */
	const uint32_t half = i % SGL_SINE_HALF;
	const uint32_t q = (half <= SGL_SINE_QUARTER) ? half : SGL_SINE_HALF - half;
	const FIXED value = (q == SGL_SINE_QUARTER) ? SGL_FIXED_ONE : (FIXED)_sgl_sine_quarter[q];

	return (i < SGL_SINE_HALF) ? value : -value;
}

void
_sgl_sincos(ANGLE angle, FIXED *sine, FIXED *cosine)
{
	const uint32_t i = (uint32_t)(uint16_t)angle >> SGL_SINE_STEP_SHIFT;

	*sine = _sgl_sine_step(i);
	*cosine = _sgl_sine_step(i + SGL_SINE_QUARTER);

	/* In the last eighth of the turn the cosine is the sine a quarter on plus its digit (math.md). */
	if (i >= SGL_SINE_LAST_EIGHTH) {
		const uint32_t k = i - SGL_SINE_LAST_EIGHTH;

		*cosine += (_sgl_cosine_digits[k >> 1] >> ((k & 1) * SGL_DIGIT_BITS)) & SGL_DIGIT_MASK;
	}
}

/* A unit matrix at the bottom and at the level a program starts at (SGL_MATRIX_START_LEVEL). */
#define SGL_UNIT_MATRIX_INIT	{ { SGL_FIXED_ONE, 0, 0 }, { 0, SGL_FIXED_ONE, 0 }, { 0, 0, SGL_FIXED_ONE }, { 0, 0, 0 } }

sgl_matrix_t _sgl_matrix_stack[SGL_MATRIX_STACK_DEPTH] = {
	SGL_UNIT_MATRIX_INIT,
	SGL_UNIT_MATRIX_INIT,
};

uint32_t _sgl_matrix_level = SGL_MATRIX_START_LEVEL;

void
_sgl_matrix_unit(sgl_matrix_t m)
{
	static sgl_matrix_t unit = SGL_UNIT_MATRIX_INIT;

	memcpy(m, unit, sizeof(sgl_matrix_t));
}

void
_sgl_matrix_copy(sgl_matrix_t dst, sgl_matrix_t src)
{
	memcpy(dst, src, sizeof(sgl_matrix_t));
}

void
_sgl_matrix_multiply(sgl_matrix_t m, sgl_matrix_t a, sgl_matrix_t b)
{
	sgl_matrix_t r;

	for (uint32_t i = 0; i < SGL_MATRIX_ROWS; i++) {
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			r[i][j] = _sgl_dot3(a[i][0], b[0][j], a[i][1], b[1][j], a[i][2], b[2][j]);
		}
	}

	/* The translation row of a also carries b's translation: a point is a row with a fourth element of 1. */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		r[SGL_MATRIX_ROW_T][j] += b[SGL_MATRIX_ROW_T][j];
	}

	_sgl_matrix_copy(m, r);
}

void
_sgl_matrix_apply(sgl_matrix_t t)
{
	_sgl_matrix_multiply(SGL_CURRENT_MATRIX, t, SGL_CURRENT_MATRIX);
}

void
slGetMatrix(FIXED (*m)[3])
{
	/* Copies the current matrix to m (math.md: the unit current matrix reads back as the unit rotation). */
	_sgl_matrix_copy(m, SGL_CURRENT_MATRIX);
}

void
slLoadMatrix(FIXED (*m)[3])
{
	/* The current matrix becomes m (math.md: rows 1..12 read back exactly). */
	_sgl_matrix_copy(SGL_CURRENT_MATRIX, m);
}

void
slUnitMatrix(FIXED (*m)[3])
{
	/* m becomes the unit matrix; CURRENT means the current matrix (math.md). */
	if (m == NULL) {
		_sgl_matrix_unit(SGL_CURRENT_MATRIX);
	} else {
		_sgl_matrix_unit(m);
	}
}

void
slUnitAngle(FIXED (*m)[3])
{
	/* m's rotation rows become unit, its translation stays (math.md: a unit matrix after it). */
	//? The record can't tell whether row 3 is kept (#256).
	if (m == NULL) {
		for (uint32_t i = 0; i < SGL_MATRIX_ROW_T; i++) {
			for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
				SGL_CURRENT_MATRIX[i][j] = (i == j) ? SGL_FIXED_ONE : 0;
			}
		}
	} else {
		for (uint32_t i = 0; i < SGL_MATRIX_ROW_T; i++) {
			for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
				m[i][j] = (i == j) ? SGL_FIXED_ONE : 0;
			}
		}
	}
}

void
slUnitTranslate(FIXED (*m)[3])
{
	/* m's translation row becomes 0, its rotation stays (math.md: after slTranslate and slRotZ, the rotation is left and the translation is 0). */
	if (m == NULL) {
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][j] = 0;
		}
	} else {
		for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
			m[SGL_MATRIX_ROW_T][j] = 0;
		}
	}
}

bool
slPushMatrix(void)
{
	/* Pushes the current matrix onto the stack (math.md: three calls returned 1, 1, 1). */
	//? What SGL does when the stack is full is not measured (#255).
	if (_sgl_matrix_level + 1 < SGL_MATRIX_STACK_DEPTH) {
		_sgl_matrix_copy(_sgl_matrix_stack[_sgl_matrix_level + 1], SGL_CURRENT_MATRIX);
		_sgl_matrix_level++;
		return true;
	}
	return false;
}

bool
slPushUnitMatrix(void)
{
	/* Pushes the unit matrix onto the stack (math.md: 1, 1, 1). */
	if (_sgl_matrix_level + 1 < SGL_MATRIX_STACK_DEPTH) {
		_sgl_matrix_unit(_sgl_matrix_stack[_sgl_matrix_level + 1]);
		_sgl_matrix_level++;
		return true;
	}
	return false;
}

bool
slPopMatrix(void)
{
	/* Pops the matrix stack (math.md: after slInitSystem, three calls returned 1, 0, 0, so the start level is 1). */
	if (_sgl_matrix_level > 0) {
		_sgl_matrix_level--;
		return true;
	}
	return false;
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
	SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][0] = _sgl_dot3(x, SGL_CURRENT_MATRIX[0][0], y, SGL_CURRENT_MATRIX[1][0], z, SGL_CURRENT_MATRIX[2][0])
		+ SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][0];
	SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][1] = _sgl_dot3(x, SGL_CURRENT_MATRIX[0][1], y, SGL_CURRENT_MATRIX[1][1], z, SGL_CURRENT_MATRIX[2][1])
		+ SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][1];
	SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][2] = _sgl_dot3(x, SGL_CURRENT_MATRIX[0][2], y, SGL_CURRENT_MATRIX[1][2], z, SGL_CURRENT_MATRIX[2][2])
		+ SGL_CURRENT_MATRIX[SGL_MATRIX_ROW_T][2];
}

void
slScale(FIXED x, FIXED y, FIXED z)
{
	/* Rows 0 to 2 scaled, row 3 untouched (math.md: the diagonal (2, 0.5, 3) on a unit matrix). */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		SGL_CURRENT_MATRIX[0][j] = _sgl_mul(SGL_CURRENT_MATRIX[0][j], x);
		SGL_CURRENT_MATRIX[1][j] = _sgl_mul(SGL_CURRENT_MATRIX[1][j], y);
		SGL_CURRENT_MATRIX[2][j] = _sgl_mul(SGL_CURRENT_MATRIX[2][j], z);
	}
}

void
slRotXSC(FIXED s, FIXED c)
{
	FIXED old_row1[SGL_MATRIX_COLS];
	FIXED old_row2[SGL_MATRIX_COLS];

	/* Rows 1 and 2 mixed, row 0 and row 3 untouched (math.md: (0,c,s) and (0,-s,c) on a unit matrix). */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		old_row1[j] = SGL_CURRENT_MATRIX[1][j];
		old_row2[j] = SGL_CURRENT_MATRIX[2][j];
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		SGL_CURRENT_MATRIX[1][j] = _sgl_dot3(c, old_row1[j], s, old_row2[j], 0, 0);
		SGL_CURRENT_MATRIX[2][j] = _sgl_dot3(-s, old_row1[j], c, old_row2[j], 0, 0);
	}
}

void
slRotYSC(FIXED s, FIXED c)
{
	FIXED old_row0[SGL_MATRIX_COLS];
	FIXED old_row2[SGL_MATRIX_COLS];

	/* Rows 0 and 2 mixed, row 1 and row 3 untouched (math.md: (c,0,-s) and (s,0,c) on a unit matrix). */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		old_row0[j] = SGL_CURRENT_MATRIX[0][j];
		old_row2[j] = SGL_CURRENT_MATRIX[2][j];
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		SGL_CURRENT_MATRIX[0][j] = _sgl_dot3(c, old_row0[j], -s, old_row2[j], 0, 0);
		SGL_CURRENT_MATRIX[2][j] = _sgl_dot3(s, old_row0[j], c, old_row2[j], 0, 0);
	}
}

void
slRotZSC(FIXED s, FIXED c)
{
	FIXED old_row0[SGL_MATRIX_COLS];
	FIXED old_row1[SGL_MATRIX_COLS];

	/* Rows 0 and 1 mixed, row 2 and row 3 untouched (math.md: (c,s,0) and (-s,c,0) on a unit matrix). */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		old_row0[j] = SGL_CURRENT_MATRIX[0][j];
		old_row1[j] = SGL_CURRENT_MATRIX[1][j];
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		SGL_CURRENT_MATRIX[0][j] = _sgl_dot3(c, old_row0[j], s, old_row1[j], 0, 0);
		SGL_CURRENT_MATRIX[1][j] = _sgl_dot3(-s, old_row0[j], c, old_row1[j], 0, 0);
	}
}

void
slRotX(ANGLE a)
{
	FIXED s, c;

	/* slRotXSC with the angle's sine and cosine (math.md). */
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
 * translation 10, 11, 12 become 1,4,7; 2,5,8; 3,6,9 and a zero row 3). */
void
slTransposeMatrix(void)
{
	FIXED (*m)[SGL_MATRIX_COLS] = SGL_CURRENT_MATRIX;
	FIXED tmp;

	for (uint32_t i = 0; i < SGL_MATRIX_ROW_T; i++) {
		for (uint32_t j = i + 1; j < SGL_MATRIX_ROW_T; j++) {
			tmp = m[i][j];
			m[i][j] = m[j][i];
			m[j][i] = tmp;
		}
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		m[SGL_MATRIX_ROW_T][j] = 0;
	}
}

/* The current matrix becomes its inverse as an affine transform (record: after slTranslate(10, -4, 3) and
 * slRotY(30 degrees) the rotation read back is the transpose, with DDB9 where DDB8 was in row 2, and the
 * translation (-7.1601, 4.0, -7.5938)). */

void
slInversMatrix(void)
{
	FIXED (*m)[SGL_MATRIX_COLS] = SGL_CURRENT_MATRIX;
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

	/* The new translation: -(t . inv), row 3 of the inverse affine transform. */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		m[SGL_MATRIX_ROW_T][j] = -_sgl_dot3(t0, m[0][j], t1, m[1][j], t2, m[2][j]);
	}

	//? The record's last bits depend on SGL's own arithmetic, not in spec/ (#256).
}

/* The current matrix applied to the point (x, y, z): out[j] = x*row0[j] + y*row1[j] + z*row2[j] + row3[j]
 * (record: on a unit matrix out is (x, y, z)). */
FIXED
slCalcPoint(FIXED x, FIXED y, FIXED z, FIXED *out)
{
	FIXED (*m)[SGL_MATRIX_COLS] = SGL_CURRENT_MATRIX;

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		out[j] = _sgl_dot3(x, m[0][j], y, m[1][j], z, m[2][j]) + m[SGL_MATRIX_ROW_T][j];
	}

	//? The records return a work RAM address that is the same for every call with the same out buffer
	//? (060066AC in round 1, 0600694C in round 2's binary), which the spec does not name (#256).
	return (FIXED)(uintptr_t)out;
}

/* The current matrix's rotation applied to the vector src, no translation: dst[j] = src.x*row0[j] +
 * src.y*row1[j] + src.z*row2[j]. */
FIXED
slCalcVector(FIXED *src, FIXED *dst)
{
	FIXED (*m)[SGL_MATRIX_COLS] = SGL_CURRENT_MATRIX;
	FIXED tmp[SGL_MATRIX_COLS];

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		tmp[j] = _sgl_dot3(src[0], m[0][j], src[1], m[1][j], src[2], m[2][j]);
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		dst[j] = tmp[j];
	}

	//? No return value was measured (#256); it follows slCalcPoint's.
	return (FIXED)(uintptr_t)dst;
}

/* slLookAt: a view transform from the camera, the target and an angle about the view's axis, applied to the
 * current matrix. Columns hold the view's axes r, u, f. //? How SGL builds them is not derived (#256): this
 * vector construction gives math.md's case 0 (camera (0, 0, -100), target (50, 0, 0)) word for word, and misses
 * up to 10 of 12 words where the view tilts (cases 1 and 3) and all of case 4 (looking straight down, where
 * SGL's words are 7FFFFFFF and 80000001, an overflow, and this leaves the matrix as it was). */
static uint32_t
_sgl_isqrt64(uint64_t v)
{
	uint64_t result = 0;
	uint64_t bit = 1ULL << 62; /* 64-bit value: the highest bit pair is 62-63 */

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

	return (uint32_t)result;
}

void
slLookAt(FIXED *cam, FIXED *target, ANGLE angle)
{
	FIXED f[SGL_MATRIX_COLS];
	FIXED r[SGL_MATRIX_COLS];
	FIXED u[SGL_MATRIX_COLS];
	int64_t f_len_sq;
	uint32_t f_len;
	int64_t r_len_sq;
	uint32_t r_len;
	FIXED s;
	FIXED c;

	/* f = target - cam, normalized. */
	for (uint32_t i = 0; i < SGL_MATRIX_COLS; i++) {
		f[i] = target[i] - cam[i];
	}

	f_len_sq = (int64_t)f[0] * f[0] + (int64_t)f[1] * f[1] + (int64_t)f[2] * f[2];
	f_len = _sgl_isqrt64((uint64_t)f_len_sq);

	//? Not measured: if the camera and target coincide the length is 0 and the division is undefined, #256.
	if (f_len == 0) {
		return;
	}

	for (uint32_t i = 0; i < SGL_MATRIX_COLS; i++) {
		f[i] = (FIXED)(((int64_t)f[i] << SGL_FIXED_SHIFT) / (int64_t)f_len);
	}

	/* r = (f.z, 0, -f.x), the world's up (0, 1, 0) crossed with f, normalized. */
	r[0] = f[2];
	r[1] = 0;
	r[2] = -f[0];

	r_len_sq = (int64_t)r[0] * r[0] + (int64_t)r[1] * r[1] + (int64_t)r[2] * r[2];
	r_len = _sgl_isqrt64((uint64_t)r_len_sq);

	//? Not measured: if f is along Y the cross product is 0 and the division is undefined, #256.
	if (r_len == 0) {
		return;
	}

	for (uint32_t i = 0; i < SGL_MATRIX_COLS; i++) {
		r[i] = (FIXED)(((int64_t)r[i] << SGL_FIXED_SHIFT) / (int64_t)r_len);
	}

	/* u = f x r. */
	u[0] = _sgl_mul(f[1], r[2]) - _sgl_mul(f[2], r[1]);
	u[1] = _sgl_mul(f[2], r[0]) - _sgl_mul(f[0], r[2]);
	u[2] = _sgl_mul(f[0], r[1]) - _sgl_mul(f[1], r[0]);

	/* Columns 0, 1, 2 are r, u, f, and the angle turns columns 0 and 1 (math.md's records for 0 and 30 degrees). */
	sgl_matrix_t m;

	_sgl_sincos(angle, &s, &c);

	for (uint32_t i = 0; i < SGL_MATRIX_COLS; i++) {
		m[i][0] = _sgl_mul(c, r[i]) - _sgl_mul(s, u[i]);
		m[i][1] = _sgl_mul(s, r[i]) + _sgl_mul(c, u[i]);
		m[i][2] = f[i];
	}

	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		m[SGL_MATRIX_ROW_T][j] = 0;
	}

	/* Not a replacement: the view's rotation goes before the current matrix and then the camera's position is
	 * taken off, as slTranslate takes it. math.md's case 5 (the current matrix turned by slRotZ(30 degrees) and
	 * moved by slTranslate(1, 2, 3)) gives exactly that, all 12 words, from case 0's rotation. */
	_sgl_matrix_apply(m);
	slTranslate(-cam[0], -cam[1], -cam[2]);
}

