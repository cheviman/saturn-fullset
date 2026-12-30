/**
 *    Name:         math.c
 *    Description:  SGL's math module (#18): the matrix stack, the transforms and the point and vector
 *                  products, from spec/sgl/math.md, over gamemath's fix16_mat43_stack_t (#569)
 *    Version:      0.4.2
 *    Created:      28-11-2026
 *    Modified:     08-12-2026 (0.2.0: the stack and its products are gamemath's, #569; 0.3.0: the sine is
 *                  gamemath's with SGL's exceptions over it, #576)
 *                  09-12-2026 (0.4.0: the layout, the stack's start, slRotAX, slInversMatrix and slLookAt are
 *                  gamemath's, with SGL's choices passed and slInversMatrix's translation an exception, #585;
 *                  0.4.1: the products floored apart a choice, Sebas's ruling, #585)
 *                  30-12-2026 (0.4.2: slLookAt straight up or down gives SGL's view, #1254)
 *    Author:       Sebastian Toyos
 *
 *    The conventions are math_internal.h's. What math.md doesn't settle is //? at its place, with its issue:
 *    the rounding and the sine are #256, the stack's depth and starting level #255.
 *
 *    Everything here is gamemath's (fix16_mat43_stack.h, fix16_mat43_affine.h), called with SGL's choices: its
 *    matrix by columns (FIX16_MAT43_LAYOUT_COLUMNS, where a matrix crosses the face), its stack's depth and start
 *    level, its sine at 32768 steps (fix16_sincos_trunc_step), and each product floored on its own in slRotAX and
 *    slInversMatrix (FIX16_MAT43_SUM_PRODUCTS_16_16: a choice by Sebas's ruling of 09-12-2026, as #577's
 *    SPRITE_TURN_CORNERS_SIDES_16_16 was). Where SGL is wrong, libsgl keeps SGL's value over the call,
 *    marked `SGL exception:` and counted: the sine's and cosine's steps (#576), slInversMatrix's translation and
 *    slLookAt's view straight up or down.
 *    slTransposeMatrix's cleared translation and the address slCalcPoint returns are SGL's interface, two calls
 *    and a return.
 */

#include <stddef.h>
#include <stdint.h>

#include <gamemath/fix16/fix16_mat43_affine.h>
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
	(void)fix16_mat43_stack_level_init(&_sgl_matrix_stack, _sgl_matrices, SGL_MATRIX_STACK_DEPTH,
	    SGL_MATRIX_START_LEVEL);
}

static fix16_mat43_t *
_sgl_current(void)
{
	return fix16_mat43_stack_top(&_sgl_matrix_stack);
}

const fix16_mat43_t *
_sgl_matrix_current(void)
{
	return _sgl_current();
}

/* SGL's MATRIX is gamemath's layout by columns: m[i][j] (i < 3) is the rotation's row j, component i; row 3 the
 * translation (math_internal.h). */
static void
_sgl_matrix_from(fix16_mat43_t *out, FIXED (*m)[SGL_MATRIX_COLS])
{
	fix16_mat43_words_load(out, &m[0][0], FIX16_MAT43_LAYOUT_COLUMNS);
}

static void
_sgl_matrix_to(FIXED (*m)[SGL_MATRIX_COLS], const fix16_mat43_t *in)
{
	fix16_mat43_words_store(in, &m[0][0], FIX16_MAT43_LAYOUT_COLUMNS);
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
	const fix16_vec3_t axis = { x, y, z };
	FIXED s, c;

	/* Rodrigues' turn, the axis taken as it is (math.md: (1,0,1) leaves 1.0 on the diagonal; axis (12.75, 0, 1)
	 * gives 22.6350 as R[0][0]): gamemath's, with SGL's sine and each product floored on its own (SGL's choice,
	 * FIX16_MAT43_SUM_PRODUCTS_16_16, #585). */
	_sgl_sincos(a, &s, &c);
	fix16_mat43_inplace_axis_sincos_rotate(_sgl_current(), &axis, s, c, FIX16_MAT43_SUM_PRODUCTS_16_16);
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

/* SGL exception: slInversMatrix's translation keeps the sum's bits from 24 up (math.md, #256). */
#define SGL_INV_T_DIVISOR	((int64_t)1 << 24)
#define SGL_INV_T_LOST_BITS	8

void
slInversMatrix(void)
{
	fix16_mat43_t * const m = _sgl_current();
	const fix16_vec3_t t = m->translation;

	/* gamemath's inverse by the cofactors over the determinant along the first column, the quotients truncated,
	 * with each product floored on its own (SGL's choice, FIX16_MAT43_SUM_PRODUCTS_16_16, #585). //? The rotation
	 * part's arithmetic is not found for the general matrix (math.md lists the dead models): this is the model
	 * that gives the most of records/slInversMatrix.txt. //? Not measured: whether SGL touches the matrix when the
	 * determinant is zero (#256): gamemath leaves it. */
	if (!fix16_mat43_cofactor_invert(m, m, FIX16_MAT43_SUM_PRODUCTS_16_16)) {
		return;
	}

	/* SGL exception: the translation is -(trunc(S / 2^24) << 8), S the exact sum of row j of the inverse times the
	 * old translation, so its low 8 bits are lost and it rounds toward zero, where gamemath's is floor(-S / 2^16)
	 * with its products floored apart: math.md's rule for a diagonal's translation (#256). Against gamemath's,
	 * it changes 403 words in 154 of records/slInversMatrix.txt's 646 cases, and gives SGL's word in 1709 of their
	 * 1938 translation words where gamemath's gives 1548. */
	for (uint32_t j = 0; j < SGL_MATRIX_COLS; j++) {
		const fix16_vec3_t * const row = &m->rotation.row[j];
		const int64_t sum = (int64_t)t.x * row->x + (int64_t)t.y * row->y + (int64_t)t.z * row->z;
		const FIXED word = -(FIXED)((sum / SGL_INV_T_DIVISOR) << SGL_INV_T_LOST_BITS);

		if (j == 0) {
			m->translation.x = word;
		} else if (j == 1) {
			m->translation.y = word;
		} else {
			m->translation.z = word;
		}
	}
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

/* SGL exception: straight up or down (H = 0) SGL's two quotients of 0 by 0 come out cy = 7FFFFFFF and sy =
 * 80000001, and its view is math.md's formula with them (cp = 0, sp = 1 or -1): all 24 words of the two such views
 * of records/slLookAt.txt, and case 4's translation. gamemath refuses a view with no yaw, which stays right for ours.
 * //? Measured with angle 0 and on a unit matrix only (#1254): with an angle the matrix stays. */
#define SGL_LOOKAT_VERTICAL_COS_YAW	((fix16_t)INT32_MAX)
#define SGL_LOOKAT_VERTICAL_SIN_YAW	((fix16_t)-INT32_MAX)

static void
_look_vertical(const fix16_vec3_t *from, fix16_t sin_pitch)
{
	fix16_mat43_t * const m = _sgl_current();
	const fix16_vec3_t back = { -from->x, -from->y, -from->z };
	fix16_mat43_t view;

	/* gamemath's view (fix16_mat43_affine.h): rows x = (cy, 0, -sy), y = (-sy sp, cp, -cy sp) and z = (sy cp, sp,
	 * cy cp). */
	view.rotation.row[0].x = SGL_LOOKAT_VERTICAL_COS_YAW;
	view.rotation.row[0].y = 0;
	view.rotation.row[0].z = -SGL_LOOKAT_VERTICAL_SIN_YAW;
	view.rotation.row[1].x = fix16_mul(-SGL_LOOKAT_VERTICAL_SIN_YAW, sin_pitch);
	view.rotation.row[1].y = 0;
	view.rotation.row[1].z = fix16_mul(-SGL_LOOKAT_VERTICAL_COS_YAW, sin_pitch);
	view.rotation.row[2].x = 0;
	view.rotation.row[2].y = sin_pitch;
	view.rotation.row[2].z = 0;
	fix16_vec3_zero(&view.translation);

	fix16_mat43_inplace_mul(m, &view);
	fix16_mat43_inplace_translate(m, &back);
}

/* slLookAt (math.md, #256) is gamemath's look-at with SGL's sine: with d = target - camera, H and L the integer
 * roots of the 64-bit sums of the squares of (dx, dz) and of (dx, dy, dz), cy = trunc(dz 2^16 / H), sy = trunc(dx
 * 2^16 / H), cp = trunc(H 2^16 / L), sp = trunc(dy 2^16 / L), the view is rows (cy, f(-sy sp), f(sy cp)), (0, cp,
 * sp), (-sy, f(-cy sp), f(cy cp)), f the product floored with the sign taken first, which is
 * fix16_mat43_inplace_lookat_sincos's view by its columns. The angle turns its columns 0 and 1, each element one
 * 64-bit sum floored, and the camera is taken off as slTranslate does: after a unit matrix that is math.md's
 * translation, floor(sum of -camera[i] M[i][j] / 2^16), and after another matrix it gives case 5 word for word. */
void
slLookAt(FIXED *cam, FIXED *target, ANGLE angle)
{
	const fix16_vec3_t from = { cam[0], cam[1], cam[2] };
	const fix16_vec3_t to = { target[0], target[1], target[2] };
	FIXED s;
	FIXED c;

	/* //? The turn by the angle misses the last bit in 58 of math.md's 258 turned words, and SGL's root is one or
	 * two below floor(sqrt) for directions under a unit (#256): neither SGL rule is found, so neither is an
	 * exception here. //? A direction of 32768.0 or more, which gamemath refuses too, is not measured. */
	if (angle == 0 && from.x == to.x && from.z == to.z && from.y != to.y) {
		_look_vertical(&from, (to.y > from.y) ? FIX16(1.0) : FIX16(-1.0));
		return;
	}

	_sgl_sincos(angle, &s, &c);
	(void)fix16_mat43_inplace_lookat_sincos(_sgl_current(), &from, &to, s, c);
}
