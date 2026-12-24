/**
 *    Name:         math.c
 *    Description:  gamemath's functions over some thousands of values each, and a line with the hash of what every one
 *                  gave: built for the PC and for the SH-2 by sdk/tests/host.py, which compares the two (#27)
 *    Version:      0.3.1
 *    Created:      21-12-2026
 *    Modified:     24-12-2026 (0.3.1: fix16_vec3_mat33_mul, #698);
 *                  24-12-2026 (0.3.0: the 4-vector and the 4x4 matrix, #96);
 *                  21-12-2026 (0.2.0: fix16_round_int32_to over all of fix16, and against the exact answer, #953)
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <gamemath.h>
#include <gamemath/fix16/fix16_mat43_affine.h>
#include <gamemath/fix16/fix16_mat43_stack.h>
#include <gamemath/fix16/fix16_mat44.h>
#include <gamemath/fix16/fix16_screen_plane.h>
#include <gamemath/fix16/fix16_trig_trunc.h>
#include <gamemath/fix16/fix16_quat.h>
#include <gamemath/lcg.h>
#include <gamemath/uint64.h>

#ifdef HOST_MATH_CONTROL
#define fix16_mul(a, b)	((fix16_t)((((int64_t)(a) * (b)) + 0x8000) >> 16))
#endif

#define ROUNDS		512
// FNV-1a's, over 32-bit words.
#define HASH_START	0x811C9DC5U
#define HASH_FACTOR	0x01000193U
#define TEXT_SIZE	160

static uint32_t _hash;
static uint32_t _seed;

static void
_put(uint32_t word)
{
	_hash = (_hash ^ word) * HASH_FACTOR;
}

static void
_put_words(const void *words, size_t size)
{
	const uint32_t *word = words;

	for (size_t i = 0; i < size / sizeof(uint32_t); i++) {
		_put(word[i]);
	}
}

static void
_put_text(const char *text)
{
	while (*text != '\0') {
		_put((uint8_t)*text++);
	}
}

// Any 32 bits (Numerical Recipes' ranqd1), the high half first: an LCG's low bits have short periods.
static uint32_t
_any(void)
{
	_seed = (_seed * 1664525U) + 1013904223U;
	const uint32_t high = _seed & 0xFFFF0000U;
	_seed = (_seed * 1664525U) + 1013904223U;
	return high | (_seed >> 16);
}

// A fix16 of the sizes a game uses, under 64.0 each way, one in eight of them of any size, and now and then an edge.
static fix16_t
_value(void)
{
	static const uint32_t edges[] = { 0, 1, 0xFFFFFFFFU, 0x8000U, 0x10000U, 0xFFFF0000U, 0x7FFFFFFFU, 0x80000000U };
	const uint32_t kind = _any() >> 27;

	if (kind == 0) {
		return (fix16_t)edges[_any() >> 29];
	}
	return (kind < 4) ? (fix16_t)_any() : ((fix16_t)_any() / 512);
}

// Under 8.0 each way: what keeps a matrix's sums in range.
static fix16_t
_small(void)
{
	return (fix16_t)_any() / 4096;
}

static angle_t
_angle(void)
{
	return (angle_t)(_any() >> 16);
}

static void
_vec2(fix16_vec2_t *v)
{
	v->x = _small();
	v->y = _small();
}

static void
_vec3_any(fix16_vec3_t *v)
{
	v->x = _value();
	v->y = _value();
	v->z = _value();
}

static void
_vec3(fix16_vec3_t *v)
{
	v->x = _small();
	v->y = _small();
	v->z = _small();
}

static void
_vec4(fix16_vec4_t *v)
{
	v->x = _value();
	v->y = _value();
	v->z = _value();
	v->w = _value();
}

// No call here has two of these in its arguments, nor an initializer: C leaves their order to the compiler, and
// the SH-2's GCC and the PC's compilers don't agree on it.
static void
_mat33(fix16_mat33_t *m)
{
	const angle_t x = _angle();
	const angle_t y = _angle();

	fix16_mat33_rotation_create(x, y, _angle(), m);
}

static void
_mat43(fix16_mat43_t *m)
{
	const angle_t x = _angle();
	const angle_t y = _angle();

	fix16_mat43_identity(m);
	fix16_mat43_rotation_set(x, y, _angle(), m);
	_vec3(&m->translation);
}

// Each function starts from the same seed, so a line is the same whichever lines are before it.
#define CHECK(name, ...) do {							\
	_hash = HASH_START;							\
	_seed = 27;								\
	for (int round = 0; round < ROUNDS; round++) {				\
		__VA_ARGS__							\
	}									\
	printf("%s %08lX\n", name, (unsigned long)_hash);			\
} while (0)

// How many of fix16_round_int32_to's answers aren't the nearest integer, a half away from zero, worked out in 64 bits
// where nothing overflows (#953): both ends of fix16, the halves beside them and zero's, and any value.
static uint32_t
_round_wrong(void)
{
	static const volatile uint32_t ends[] = { 0x7FFFFFFFU, 0x7FFF8000U, 0x7FFF7FFFU, 0x80000000U, 0x80000001U,
		0x80008000U, 0x80008001U, 0, 0x7FFFU, 0x8000U, 0xFFFF8000U, 0xFFFF8001U };
	const uint32_t count = sizeof(ends) / sizeof(ends[0]);
	uint32_t wrong = 0;

	_seed = 27;
	for (uint32_t i = 0; i < count + ROUNDS; i++) {
		const fix16_t value = (i < count) ? (fix16_t)ends[i] : _value();
		const int64_t wide = value;
		const int64_t nearest = ((wide >= 0) ? (wide + 0x8000) : (wide - 0x8000)) / 0x10000;

		wrong += (fix16_round_int32_to(value) != nearest) ? 1 : 0;
	}
	return wrong;
}

static void
_scalars(void)
{
	printf("fix16_round_wrong %08lX\n", (unsigned long)_round_wrong());
	CHECK("fix16_mul", { const fix16_t a = _value(); _put((uint32_t)fix16_mul(a, _value())); });
	CHECK("fix16_low_mul", { const fix16_t a = _value(); _put((uint32_t)fix16_low_mul(a, _value())); });
	CHECK("fix16_high_mul", { const fix16_t a = _value(); _put((uint32_t)fix16_high_mul(a, _value())); });
	CHECK("fix16_div", { const fix16_t a = _value(); _put((uint32_t)fix16_div(a, _value())); });
	CHECK("fix16_sqrt", { _put((uint32_t)fix16_sqrt(_value() & 0x7FFFFFFF)); });
	CHECK("fix16_lerp", { const fix16_t a = _value(); const fix16_t b = _value();
	    _put((uint32_t)fix16_lerp(a, b, (fix16_t)(_any() >> 16))); });
	CHECK("fix16_lerp8", { const fix16_t a = _value(); const fix16_t b = _value();
	    _put((uint32_t)fix16_lerp8(a, b, (uint8_t)(_any() >> 24))); });
	CHECK("fix16_overflow", { const fix16_t a = _value(); const fix16_t b = _value(); fix16_t r = 0;
	    _put(fix16_overflow_add(a, b, &r)); _put((uint32_t)r); _put(fix16_overflow_sub(a, b, &r)); _put((uint32_t)r); });
	CHECK("fix16_round", { const fix16_t a = _value(); _put((uint32_t)fix16_round_int32_to(a));
	    _put((uint32_t)fix16_floor(a)); _put((uint32_t)fix16_ceil(a)); _put((uint32_t)fix16_fractional(a)); });
	CHECK("fix16_str", { char text[TEXT_SIZE]; _put((uint32_t)fix16_str(_value(), text, round % 8)); _put_text(text); });
	CHECK("fix16_sincos", { fix16_t s; fix16_t c; fix16_sincos(_angle(), &s, &c); _put((uint32_t)s); _put((uint32_t)c); });
	CHECK("fix16_tan", { _put((uint32_t)fix16_tan(_angle())); });
	CHECK("fix16_atan2", { const fix16_t y = _value(); _put((uint32_t)fix16_atan2(y, _value())); });
	CHECK("fix16_sincos_trunc", { fix16_t s; fix16_t c; fix16_sincos_trunc(_angle(), &s, &c);
	    _put((uint32_t)s); _put((uint32_t)c); });
	CHECK("fix16_tan_trunc", { _put((uint32_t)fix16_tan_trunc(_angle())); });
	CHECK("uint32_log2", { _put(uint32_log2(_any() | 1)); });
	CHECK("uint32_pow2_round_next", { _put(uint32_pow2_round_next(_any() >> 2)); });
	CHECK("uint64_sqrt", { const uint64_t high = _any(); _put(uint64_sqrt((high << 32) | _any())); });
	CHECK("lcg_next", { lcg_t lcg; memset(&lcg, 0, sizeof(lcg)); lcg.state = _any(); _put(lcg_next(&lcg)); _put(lcg.state); });
}

static void
_vectors(void)
{
	CHECK("fix16_vec2_dot", { fix16_vec2_t a; fix16_vec2_t b; _vec2(&a); _vec2(&b);
	    _put((uint32_t)fix16_vec2_dot(&a, &b));
	    _put((uint32_t)fix16_vec2_inline_dot(&a, &b)); });
	CHECK("fix16_vec2_normalize", { fix16_vec2_t a; a.x = _value(); a.y = _value(); _put((uint32_t)fix16_vec2_length(&a));
	    fix16_vec2_normalize(&a); _put_words(&a, sizeof(a)); });
	CHECK("fix16_vec3_dot", { fix16_vec3_t a; fix16_vec3_t b; _vec3(&a); _vec3(&b);
	    _put((uint32_t)fix16_vec3_dot(&a, &b)); _put((uint32_t)fix16_vec3_inline_dot(&a, &b)); });
	CHECK("fix16_vec3_length", { fix16_vec3_t a; _vec3_any(&a);
	    _put((uint32_t)fix16_vec3_length(&a)); _put((uint32_t)fix16_vec3_sqr_length(&a)); });
	CHECK("fix16_vec3_normalize", { fix16_vec3_t a; _vec3_any(&a);
	    fix16_vec3_normalize(&a); _put_words(&a, sizeof(a)); });
	CHECK("fix16_vec3_normalize_start_end", { fix16_vec3_t a; _vec3(&a); fix16_vec3_normalize_start(&a);
	    fix16_vec3_normalize_end(&a); _put_words(&a, sizeof(a)); });
	CHECK("fix16_vec3_normalize_newton2", { fix16_vec3_t a; _vec3(&a); fix16_vec3_normalize_table_newton2(&a);
	    _put_words(&a, sizeof(a)); });
	CHECK("fix16_vec3_cross", { fix16_vec3_t a; fix16_vec3_t b; fix16_vec3_t r; _vec3(&a); _vec3(&b);
	    fix16_vec3_cross(&a, &b, &r); _put_words(&r, sizeof(r)); _put((uint32_t)fix16_vec3_cross_mag(&a, &b)); });
	CHECK("fix16_quat", { fix16_quat_t q; fix16_quat_t p; fix16_quat_t r; fix16_vec3_t v; fix16_vec3_t w;
	    const angle_t x = _angle(); const angle_t y = _angle(); fix16_quat_euler(x, y, _angle(), &q); _vec3(&v); fix16_vec3_normalize(&v);
	    fix16_quat_axis_angle(&v, _angle(), &p); fix16_quat_mul(&q, &p, &r); fix16_quat_vec3_mul(&r, &v, &w);
	    _put_words(&q, sizeof(q)); _put_words(&p, sizeof(p)); _put_words(&r, sizeof(r)); _put_words(&w, sizeof(w)); });
}

static void
_matrices(void)
{
	CHECK("fix16_mat33_rotation_create", { fix16_mat33_t m; _mat33(&m); _put_words(&m, sizeof(m)); });
	CHECK("fix16_mat33_mul", { fix16_mat33_t a; fix16_mat33_t b; fix16_mat33_t r; fix16_vec3_t v; fix16_vec3_t w;
	    _mat33(&a); _mat33(&b); _vec3(&v); fix16_mat33_mul(&a, &b, &r); fix16_mat33_vec3_mul(&r, &v, &w);
	    fix16_mat33_inplace_transpose(&r); _put_words(&r, sizeof(r)); _put_words(&w, sizeof(w)); });
	// fix16_mat33_mul's product a row at a time, the last in place: its line is that one's (#698)
	CHECK("fix16_vec3_mat33_mul", { fix16_mat33_t a; fix16_mat33_t b; fix16_mat33_t r; fix16_vec3_t v; fix16_vec3_t w;
	    _mat33(&a); _mat33(&b); _vec3(&v); fix16_vec3_mat33_mul(&a.row[0], &b, &r.row[0]);
	    fix16_vec3_mat33_mul(&a.row[1], &b, &r.row[1]); r.row[2] = a.row[2];
	    fix16_vec3_mat33_mul(&r.row[2], &b, &r.row[2]); fix16_mat33_vec3_mul(&r, &v, &w);
	    fix16_mat33_inplace_transpose(&r); _put_words(&r, sizeof(r)); _put_words(&w, sizeof(w)); });
	CHECK("fix16_mat33_rotate", { fix16_mat33_t a; fix16_mat33_t b; _mat33(&a); fix16_mat33_x_rotate(&a, _angle(), &b);
	    fix16_mat33_y_rotate(&b, _angle(), &a); fix16_mat33_z_rotate(&a, _angle(), &b); _put_words(&b, sizeof(b)); });
	CHECK("fix16_mat43_mul", { fix16_mat43_t a; fix16_mat43_t b; fix16_mat43_t r; fix16_vec3_t v; fix16_vec3_t w;
	    _mat43(&a); _mat43(&b); _vec3(&v); fix16_mat43_mul(&a, &b, &r); fix16_mat43_pos3_mul(&r, &v, &w);
	    _put_words(&r, sizeof(r)); _put_words(&w, sizeof(w)); fix16_mat43_vec3_mul(&r, &v, &w); _put_words(&w, sizeof(w)); });
	CHECK("fix16_mat43_invert", { fix16_mat43_t a; fix16_mat43_t r; _mat43(&a); fix16_mat43_invert(&a, &r);
	    _put_words(&r, sizeof(r)); });
	CHECK("fix16_mat43_lookat", { fix16_vec3_t from; fix16_vec3_t to; fix16_mat43_t r;
	    const fix16_vec3_t up = { .x = 0, .y = FIX16(1.0), .z = 0 }; _vec3(&from); _vec3(&to);
	    fix16_mat43_identity(&r); fix16_mat43_lookat(&from, &to, &up, &r); _put_words(&r, sizeof(r)); });
	CHECK("fix16_mat43_stack", { fix16_mat43_t levels[4]; fix16_mat43_stack_t stack; fix16_vec3_t v; fix16_mat43_t m;
	    fix16_mat43_stack_init(&stack, levels, 4); _put(fix16_mat43_stack_push(&stack));
	    fix16_mat43_t * const top = fix16_mat43_stack_top(&stack); _mat43(&m); _vec3(&v); fix16_mat43_inplace_mul(top, &m);
	    fix16_mat43_inplace_translate(top, &v); fix16_mat43_inplace_scale(top, &v);
	    fix16_mat43_inplace_y_sincos_rotate(top, fix16_sin(0x1234), fix16_cos(0x1234)); _put_words(top, sizeof(*top)); });
	CHECK("fix16_vec4", { fix16_vec4_t a; fix16_vec4_t b; _vec4(&a); _vec4(&b); _put((uint32_t)fix16_vec4_dot(&a, &b));
	    _put((uint32_t)fix16_vec4_length(&a)); fix16_vec4_normalized(&a, &a); _put_words(&a, sizeof(a)); });
	CHECK("fix16_mat44_mul", { fix16_mat44_t a; fix16_mat44_t b; fix16_vec4_t v; fix16_vec3_t p;
	    for (int i = 0; i < 4; i++) { _vec4(&a.row[i]); _vec4(&b.row[i]); }
	    _vec3(&p); fix16_mat44_mul(&a, &b, &a); fix16_mat44_transpose(&a, &a); fix16_mat44_pos3_mul(&a, &p, &v);
	    _put_words(&a, sizeof(a)); _put_words(&v, sizeof(v)); });
	CHECK("math3d_view_point_project", { fix16_vec3_t v; xform_t r; memset(&r, 0, sizeof(r)); _vec3(&v);
	    v.z = (v.z & 0x7FFFF) + FIX16(1.0); math3d_view_point_project(FIX16(160.0), &v, &r);
	    _put((uint32_t)r.screen_point.x); _put((uint32_t)r.screen_point.y); _put((uint32_t)r.depth_value); });
}

// The colours' bit fields: the 16 and 32 bits VDP1 and VDP2 read are the same number on both sides.
static void
_colours(void)
{
	CHECK("rgb1555", { const rgb1555_t c = RGB1555(1, round & 31, (round >> 2) & 31, (round >> 4) & 31); rgb888_t d;
	    _put(c.raw); rgb1555_rgb888_conv(&c, &d); _put(d.raw); _put(d.r); _put(d.g); _put(d.b); });
	CHECK("rgb888", { const uint32_t any = _any(); rgb1555_t d; hsv_t h;
	    const rgb888_t c = RGB888(1, any >> 24, (any >> 16) & 0xFF, (any >> 8) & 0xFF);
	    _put(c.raw); rgb888_rgb1555_conv(&c, &d); _put(d.raw); rgb888_hsv_conv(&c, &h); _put(h.h); _put(h.s); _put(h.v); });
}

int
main(void)
{
	_scalars();
	_vectors();
	_matrices();
	_colours();
	printf("host_math: end\n");
	return 0;
}
