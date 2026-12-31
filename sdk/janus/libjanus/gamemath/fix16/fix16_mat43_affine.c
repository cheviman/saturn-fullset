/**
 *    Name:         fix16_mat43_affine.c
 *    Description:  A fix16_mat43_t's words by rows or columns, the turn about any axis, the cofactor and elimination
 *                  inverses and the look-at (#585, #1254): the rounding is fix16_mat43_affine.h's
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     31-12-2026 (0.2.0: fix16_mat43_elimination_invert, #1254)
 *    Author:       Sebastian Toyos
 *
 *    The sums are plain C over 64-bit words, kept modulo 2^64 and their bits 16 to 47 taken: the exact sum's floor
 *    by 2^16, modulo 2^32, as mac.l's (GCC makes each product a dmuls.l). The lone products are fix16_mul, the
 *    quotients fix16_div and, for a 64-bit dividend, cpu_divu_64_32_set (the division unit), the roots uint64_sqrt,
 *    and m x T and the move are fix16_mat43_stack.h's: nothing here is redone. With no SH-2 instruction of its own the
 *    file builds on the PC as it is, over sdk/host's fix16_mul and cpu/divu.h, for libsgl's checks there.
 */

#include <cpu/divu.h>

#include <gamemath/fix16/fix16_mat43_affine.h>
#include <gamemath/fix16/fix16_mat43_stack.h>
#include <gamemath/uint64.h>

/* 1.0 in fix16. */
#define AFFINE_ONE		((uint32_t)0x00010000)
/* A fix16 product's fraction bits: the sum is floored by 2^16. */
#define AFFINE_SHIFT		16
/* The division unit's divisor is signed 32 bits (SH7604 Hardware Manual 10.3.1, p.292): a root of 2^31 or more
 * can't be one. */
#define AFFINE_DIVISOR_LIMIT	((uint32_t)1 << 31)

/* A product exact, as a 64-bit word. */
static inline uint64_t
_product(fix16_t a, fix16_t b)
{
	return (uint64_t)((int64_t)a * (int64_t)b);
}

/* A 64-bit sum's bits 16 to 47: the exact sum floored by 2^16, its low 32 bits. */
static inline fix16_t
_floor16(uint64_t sum)
{
	return (fix16_t)(uint32_t)(sum >> AFFINE_SHIFT);
}

/* A word negated, -32768.0 staying itself: C's negation of INT32_MIN is undefined, the word's isn't. */
static inline fix16_t
_word_negate(fix16_t value)
{
	return (fix16_t)(0U - (uint32_t)value);
}

static inline fix16_t
_word_add(fix16_t a, fix16_t b)
{
	return (fix16_t)((uint32_t)a + (uint32_t)b);
}

static inline fix16_t
_word_sub(fix16_t a, fix16_t b)
{
	return (fix16_t)((uint32_t)a - (uint32_t)b);
}

/* a0 b0 + a1 b1 (subtract false) or a0 b0 - a1 b1 (subtract true) under the rule. */
static fix16_t
_sum2(fix16_t a0, fix16_t b0, fix16_t a1, fix16_t b1, bool subtract, fix16_mat43_sum_rule_t rule)
{
	if (rule == FIX16_MAT43_SUM_PRODUCTS_16_16) {
		const fix16_t p0 = fix16_mul(a0, b0);
		const fix16_t p1 = fix16_mul(a1, b1);

		return (subtract ? _word_sub(p0, p1) : _word_add(p0, p1));
	}

	const uint64_t p0 = _product(a0, b0);
	const uint64_t p1 = _product(a1, b1);

	return _floor16(subtract ? (p0 - p1) : (p0 + p1));
}

/* A vector's component i, 0 to 2. */
static inline fix16_t
_component(const fix16_vec3_t *v, uint32_t i)
{
	return ((i == 0) ? v->x : ((i == 1) ? v->y : v->z));
}

static inline void
_component_set(fix16_vec3_t *v, uint32_t i, fix16_t value)
{
	if (i == 0) {
		v->x = value;
	} else if (i == 1) {
		v->y = value;
	} else {
		v->z = value;
	}
}

void
fix16_mat43_words_load(fix16_mat43_t *result, const fix16_t *words, fix16_mat43_layout_t layout)
{
	for (uint32_t i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
			const fix16_t word = words[(i * FIX16_MAT33_ROWS) + j];

			if (layout == FIX16_MAT43_LAYOUT_COLUMNS) {
				_component_set(&result->rotation.row[j], i, word);
			} else {
				_component_set(&result->rotation.row[i], j, word);
			}
		}
	}

	result->translation.x = words[FIX16_MAT43_LAYOUT_T_WORD];
	result->translation.y = words[FIX16_MAT43_LAYOUT_T_WORD + 1];
	result->translation.z = words[FIX16_MAT43_LAYOUT_T_WORD + 2];
}

void
fix16_mat43_words_store(const fix16_mat43_t *m0, fix16_t *words, fix16_mat43_layout_t layout)
{
	for (uint32_t i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
			words[(i * FIX16_MAT33_ROWS) + j] = (layout == FIX16_MAT43_LAYOUT_COLUMNS)
			    ? _component(&m0->rotation.row[j], i)
			    : _component(&m0->rotation.row[i], j);
		}
	}

	words[FIX16_MAT43_LAYOUT_T_WORD] = m0->translation.x;
	words[FIX16_MAT43_LAYOUT_T_WORD + 1] = m0->translation.y;
	words[FIX16_MAT43_LAYOUT_T_WORD + 2] = m0->translation.z;
}

void
fix16_mat43_inplace_axis_sincos_rotate(fix16_mat43_t *m0, const fix16_vec3_t *axis, fix16_t sin_value,
    fix16_t cos_value, fix16_mat43_sum_rule_t rule)
{
	const fix16_t x = axis->x;
	const fix16_t y = axis->y;
	const fix16_t z = axis->z;
	const fix16_t s = sin_value;
	const fix16_t c = cos_value;
	const fix16_t t = (fix16_t)(AFFINE_ONE - (uint32_t)c);

	/* The axis's products, each rounded before it enters an element (the header). */
	const fix16_t xy = fix16_mul(x, y);
	const fix16_t xz = fix16_mul(x, z);
	const fix16_t yz = fix16_mul(y, z);

	fix16_mat43_t turn;

	turn.rotation.row[0].x = _word_add(c, fix16_mul(fix16_mul(x, x), t));
	turn.rotation.row[0].y = _sum2(xy, t, z, s, true, rule);
	turn.rotation.row[0].z = _sum2(xz, t, y, s, false, rule);

	turn.rotation.row[1].x = _sum2(xy, t, z, s, false, rule);
	turn.rotation.row[1].y = _word_add(c, fix16_mul(fix16_mul(y, y), t));
	turn.rotation.row[1].z = _sum2(yz, t, x, s, true, rule);

	turn.rotation.row[2].x = _sum2(xz, t, y, s, true, rule);
	turn.rotation.row[2].y = _sum2(yz, t, x, s, false, rule);
	turn.rotation.row[2].z = _word_add(c, fix16_mul(fix16_mul(z, z), t));

	turn.translation.x = 0;
	turn.translation.y = 0;
	turn.translation.z = 0;

	fix16_mat43_inplace_mul(m0, &turn);
}

/* The rotation's element g[i][j]. */
static inline fix16_t
_element(const fix16_mat43_t *m0, uint32_t i, uint32_t j)
{
	return _component(&m0->rotation.row[i], j);
}

/* The minor M[i][j]: the 2 x 2 determinant without row i and column j, its main diagonal's product first. */
static fix16_t
_minor(const fix16_mat43_t *m0, uint32_t i, uint32_t j, fix16_mat43_sum_rule_t rule)
{
	const uint32_t r0 = (i == 0) ? 1 : 0;
	const uint32_t r1 = (i == 2) ? 1 : 2;
	const uint32_t c0 = (j == 0) ? 1 : 0;
	const uint32_t c1 = (j == 2) ? 1 : 2;

	return _sum2(_element(m0, r0, c0), _element(m0, r1, c1), _element(m0, r0, c1), _element(m0, r1, c0), true,
	    rule);
}

bool
fix16_mat43_cofactor_invert(const fix16_mat43_t *m0, fix16_mat43_t *result, fix16_mat43_sum_rule_t rule)
{
	fix16_t cofactor[FIX16_MAT33_ROWS][FIX16_MAT33_ROWS];

	for (uint32_t i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
			const fix16_t minor = _minor(m0, i, j, rule);

			cofactor[i][j] = (((i + j) & 1) != 0) ? _word_negate(minor) : minor;
		}
	}

	/* Along the first column: g[0][0] M[0][0] - g[1][0] M[1][0] + g[2][0] M[2][0], the minors as they are. */
	const fix16_t g00 = _element(m0, 0, 0);
	const fix16_t g10 = _element(m0, 1, 0);
	const fix16_t g20 = _element(m0, 2, 0);
	const fix16_t m00 = cofactor[0][0];
	const fix16_t m10 = _word_negate(cofactor[1][0]);
	const fix16_t m20 = cofactor[2][0];
	fix16_t determinant;

	if (rule == FIX16_MAT43_SUM_PRODUCTS_16_16) {
		determinant = _word_add(_word_sub(fix16_mul(g00, m00), fix16_mul(g10, m10)), fix16_mul(g20, m20));
	} else {
		determinant = _floor16(_product(g00, m00) - _product(g10, m10) + _product(g20, m20));
	}

	if (determinant == 0) {
		return false;
	}

	const fix16_vec3_t translation = m0->translation;
	fix16_mat43_t inverse;

	for (uint32_t i = 0; i < FIX16_MAT33_ROWS; i++) {
		for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
			_component_set(&inverse.rotation.row[i], j, fix16_div(cofactor[j][i], determinant));
		}
	}

	/* -(inverse x t): row j times -t, under the rule. */
	for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
		const fix16_vec3_t * const row = &inverse.rotation.row[j];
		fix16_t component;

		if (rule == FIX16_MAT43_SUM_PRODUCTS_16_16) {
			component = _word_add(_word_add(fix16_mul(row->x, _word_negate(translation.x)),
				fix16_mul(row->y, _word_negate(translation.y))),
			    fix16_mul(row->z, _word_negate(translation.z)));
		} else {
			const uint64_t sum = _product(row->x, translation.x) + _product(row->y, translation.y)
			    + _product(row->z, translation.z);

			component = _floor16(0U - sum);
		}

		_component_set(&inverse.translation, j, component);
	}

	*result = inverse;

	return true;
}

/* q(n, d): the division unit's quotient of a 64-bit dividend (the header's rule). */
static inline fix16_t
_quotient(int64_t dividend, fix16_t divisor)
{
	cpu_divu_64_32_set((uint32_t)((uint64_t)dividend >> 32), (uint32_t)dividend, (uint32_t)divisor);

	return (fix16_t)cpu_divu_quotient_get();
}

/* A word's magnitude, -32768.0's being the largest of all. */
static inline uint32_t
_magnitude(fix16_t value)
{
	return ((value < 0) ? (0U - (uint32_t)value) : (uint32_t)value);
}

bool
fix16_mat43_elimination_invert(const fix16_mat43_t *m0, fix16_mat43_t *result,
    fix16_mat43_elimination_t *elimination)
{
	/* The columns' layout: word 3i + j is the rotation's column i, component j, and row 3 the translation, so the
	 * four rows take the same step. */
	fix16_t a[FIX16_MAT43_LAYOUT_WORDS];
	uint32_t order[FIX16_MAT33_ROWS] = { 0, 1, 2 };
	bool invertible = true;

	fix16_mat43_words_store(m0, a, FIX16_MAT43_LAYOUT_COLUMNS);

	for (uint32_t k = 0; k < FIX16_MAT33_ROWS; k++) {
		fix16_t * const row = &a[k * FIX16_MAT33_ROWS];
		uint32_t best = k;

		for (uint32_t i = k + 1; i < FIX16_MAT33_ROWS; i++) {
			if (_magnitude(row[order[i]]) > _magnitude(row[order[best]])) {
				best = i;
			}
		}

		const uint32_t c = order[best];

		order[best] = order[k];
		order[k] = c;

		const fix16_t pivot = row[c];

		invertible = invertible && (pivot != 0);
		if (elimination != NULL) {
			elimination->axis[k] = c;
			elimination->column[k].x = row[0];
			elimination->column[k].y = row[1];
			elimination->column[k].z = row[2];
		}

		/* The other rows first: they read row k as the step found it. */
		for (uint32_t i = 0; i < FIX16_MAT43_LAYOUT_WORDS; i += FIX16_MAT33_ROWS) {
			fix16_t * const other = &a[i];

			if (other == row) {
				continue;
			}

			const fix16_t taken = other[c];

			other[c] = _word_negate(fix16_div(taken, pivot));
			for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
				if (j != c) {
					other[j] = _word_sub(other[j], _quotient((int64_t)taken * row[j], pivot));
				}
			}
		}

		for (uint32_t j = 0; j < FIX16_MAT33_ROWS; j++) {
			if (j != c) {
				row[j] = fix16_div(row[j], pivot);
			}
		}
		/* 1 / pivot in fix16: 2^32 over its word. */
		row[c] = _quotient((int64_t)1 << 32, pivot);
	}

	/* The rows and components back in the order the steps took them. */
	fix16_t words[FIX16_MAT43_LAYOUT_WORDS];

	for (uint32_t k = 0; k < FIX16_MAT33_ROWS; k++) {
		for (uint32_t m = 0; m < FIX16_MAT33_ROWS; m++) {
			words[(order[k] * FIX16_MAT33_ROWS) + m] = a[(k * FIX16_MAT33_ROWS) + order[m]];
		}
		words[FIX16_MAT43_LAYOUT_T_WORD + k] = a[FIX16_MAT43_LAYOUT_T_WORD + order[k]];
	}

	fix16_mat43_words_load(result, words, FIX16_MAT43_LAYOUT_COLUMNS);

	return invertible;
}

bool
fix16_mat43_inplace_lookat_sincos(fix16_mat43_t *m0, const fix16_vec3_t *from, const fix16_vec3_t *to,
    fix16_t sin_value, fix16_t cos_value)
{
	const fix16_t dx = _word_sub(to->x, from->x);
	const fix16_t dy = _word_sub(to->y, from->y);
	const fix16_t dz = _word_sub(to->z, from->z);
	/* Each square is at most 2^62, so the three add up under 2^64. */
	const uint64_t h_squared = _product(dx, dx) + _product(dz, dz);
	const uint64_t l_squared = h_squared + _product(dy, dy);

	if (h_squared == 0) {
		return false;
	}

	const uint32_t h = uint64_sqrt(h_squared);
	const uint32_t l = uint64_sqrt(l_squared);

	if (l >= AFFINE_DIVISOR_LIMIT) {
		return false;
	}

	const fix16_t cy = fix16_div(dz, (fix16_t)h);
	const fix16_t sy = fix16_div(dx, (fix16_t)h);
	const fix16_t cp = fix16_div((fix16_t)h, (fix16_t)l);
	const fix16_t sp = fix16_div(dy, (fix16_t)l);

	/* The axes as rows (the header), then the turn of x and y about z. */
	const fix16_vec3_t x_axis = { cy, 0, _word_negate(sy) };
	const fix16_vec3_t y_axis = {
		fix16_mul(_word_negate(sy), sp), cp, fix16_mul(_word_negate(cy), sp)
	};
	fix16_mat43_t view;

	view.rotation.row[0].x = _sum2(x_axis.x, cos_value, y_axis.x, sin_value, true, FIX16_MAT43_SUM_EXACT);
	view.rotation.row[0].y = _sum2(x_axis.y, cos_value, y_axis.y, sin_value, true, FIX16_MAT43_SUM_EXACT);
	view.rotation.row[0].z = _sum2(x_axis.z, cos_value, y_axis.z, sin_value, true, FIX16_MAT43_SUM_EXACT);

	view.rotation.row[1].x = _sum2(x_axis.x, sin_value, y_axis.x, cos_value, false, FIX16_MAT43_SUM_EXACT);
	view.rotation.row[1].y = _sum2(x_axis.y, sin_value, y_axis.y, cos_value, false, FIX16_MAT43_SUM_EXACT);
	view.rotation.row[1].z = _sum2(x_axis.z, sin_value, y_axis.z, cos_value, false, FIX16_MAT43_SUM_EXACT);

	view.rotation.row[2].x = fix16_mul(sy, cp);
	view.rotation.row[2].y = sp;
	view.rotation.row[2].z = fix16_mul(cy, cp);

	view.translation.x = 0;
	view.translation.y = 0;
	view.translation.z = 0;

	const fix16_vec3_t back = {
		_word_negate(from->x), _word_negate(from->y), _word_negate(from->z)
	};

	fix16_mat43_inplace_mul(m0, &view);
	fix16_mat43_inplace_translate(m0, &back);

	return true;
}
