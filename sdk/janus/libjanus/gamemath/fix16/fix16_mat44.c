/**
 *    Name:         fix16_mat44.c
 *    Description:  gamemath's 4x4 matrix (#96), on fix16_vec4_inline_dot's four mac.l
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <gamemath/fix16/fix16_mat44.h>

/* As a word and not as FIX16(1.0): the file builds as it is on the PC too (sdk/host, #27). */
#define FIX16_MAT44_ONE		((fix16_t)0x00010000)

//ok, 24-12-2026
void
fix16_mat44_identity(fix16_mat44_t *m0)
{
	fix16_vec4_set(FIX16_MAT44_ONE, 0, 0, 0, &m0->row[0]);
	fix16_vec4_set(0, FIX16_MAT44_ONE, 0, 0, &m0->row[1]);
	fix16_vec4_set(0, 0, FIX16_MAT44_ONE, 0, &m0->row[2]);
	fix16_vec4_set(0, 0, 0, FIX16_MAT44_ONE, &m0->row[3]);
}

//ok, 24-12-2026
void
fix16_mat44_mat43_from(const fix16_mat43_t *m0, fix16_mat44_t *result)
{
	const fix16_vec3_t * const row = m0->rotation.row;

	fix16_vec4_set(row[0].x, row[0].y, row[0].z, m0->translation.x, &result->row[0]);
	fix16_vec4_set(row[1].x, row[1].y, row[1].z, m0->translation.y, &result->row[1]);
	fix16_vec4_set(row[2].x, row[2].y, row[2].z, m0->translation.z, &result->row[2]);
	fix16_vec4_set(0, 0, 0, FIX16_MAT44_ONE, &result->row[3]);
}

//ok, 24-12-2026
void
fix16_mat44_transpose(const fix16_mat44_t *m0, fix16_mat44_t *result)
{
	const fix16_mat44_t m = *m0;

	fix16_vec4_set(m.row[0].x, m.row[1].x, m.row[2].x, m.row[3].x, &result->row[0]);
	fix16_vec4_set(m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y, &result->row[1]);
	fix16_vec4_set(m.row[0].z, m.row[1].z, m.row[2].z, m.row[3].z, &result->row[2]);
	fix16_vec4_set(m.row[0].w, m.row[1].w, m.row[2].w, m.row[3].w, &result->row[3]);
}

/* A row times each column. Written once the four are worked out, so the result may be the row or the vector. */
static inline void __always_inline
_mat44_rows_mul(const fix16_mat44_t *rows, const fix16_vec4_t *v, fix16_vec4_t *result)
{
	const fix16_t x = fix16_vec4_inline_dot(&rows->row[0], v);
	const fix16_t y = fix16_vec4_inline_dot(&rows->row[1], v);
	const fix16_t z = fix16_vec4_inline_dot(&rows->row[2], v);
	const fix16_t w = fix16_vec4_inline_dot(&rows->row[3], v);

	fix16_vec4_set(x, y, z, w, result);
}

//ok, 24-12-2026
void
fix16_mat44_mul(const fix16_mat44_t *m0, const fix16_mat44_t *m1, fix16_mat44_t *result)
{
	/* m1's columns as rows, where mac.l steps along each; a copy, so the result may be m1. */
	fix16_mat44_t columns;

	fix16_mat44_transpose(m1, &columns);

	for (uint32_t i = 0; i < 4; i++) {
		_mat44_rows_mul(&columns, &m0->row[i], &result->row[i]);
	}
}

//ok, 24-12-2026
void
fix16_mat44_vec4_mul(const fix16_mat44_t *m0, const fix16_vec4_t *v, fix16_vec4_t *result)
{
	_mat44_rows_mul(m0, v, result);
}

//ok, 24-12-2026
void
fix16_mat44_pos3_mul(const fix16_mat44_t *m0, const fix16_vec3_t *v, fix16_vec4_t *result)
{
	const fix16_vec4_t point = { v->x, v->y, v->z, FIX16_MAT44_ONE };

	_mat44_rows_mul(m0, &point, result);
}
