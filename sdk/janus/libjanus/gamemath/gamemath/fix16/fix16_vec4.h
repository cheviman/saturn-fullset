/**
 *    Name:         fix16_vec4.h
 *    Description:  gamemath's 4-vector (#96): a homogeneous point or direction, or a quaternion's four numbers.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     01-01-2027 (0.2.0: fix16_vec4_length's floor of the exact root past 32.0, #1270),
 *                  24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_GAMEMATH_FIX16_VEC4_H_
#define _JANUS_GAMEMATH_FIX16_VEC4_H_

/**
 * @file
 * @brief Declares the fixed-point 4-vector, x y z w: its sums, its products and its unit vector.
 */

#include <gamemath/fix16.h>

/// @addtogroup MATH_FIX16_VECTOR
/// @defgroup MATH_FIX16_VEC4 4-vector
/// @ingroup MATH_FIX16_VECTOR
/// @{

/// @brief A vector of four fixed-point components, the same in C and in C++.
typedef struct fix16_vec4 {
	/// @brief The vector's x component.
	fix16_t x;
	/// @brief The vector's y component.
	fix16_t y;
	/// @brief The vector's z component.
	fix16_t z;
	/// @brief The vector's w component: 1.0 for a point, 0.0 for a direction.
	fix16_t w;
} fix16_vec4_t;

#if !defined(__cplusplus)
/// @brief Creates a fix16_vec4_t compound literal from four numbers, each converted with FIX16.
///
/// @param x The x component, a number FIX16 converts (1.0 for one).
/// @param y The y component, a number FIX16 converts (1.0 for one).
/// @param z The z component, a number FIX16 converts (1.0 for one).
/// @param w The w component, a number FIX16 converts (1.0 for one).
#define FIX16_VEC4(x, y, z, w)	((fix16_vec4_t){ FIX16(x), FIX16(y), FIX16(z), FIX16(w) })
#endif /* !__cplusplus */

/// @brief Sets the four components.
///
/// @param x The x component.
/// @param y The y component.
/// @param z The z component.
/// @param w The w component.
/// @param[out] result The vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t point;
/// fix16_vec4_set(FIX16(1.0), FIX16(2.0), FIX16(3.0), FIX16(1.0), &point);
/// @endcode
static inline void __always_inline
fix16_vec4_set(fix16_t x, fix16_t y, fix16_t z, fix16_t w, fix16_vec4_t *result)
{
	result->x = x;
	result->y = y;
	result->z = z;
	result->w = w;
}

/// @brief Adds two vectors, component by component. The result may be either.
///
/// @param v0 The first vector.
/// @param v1 The second vector.
/// @param[out] result The sum.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t a = FIX16_VEC4(1.0, 2.0, 3.0, 1.0), b = FIX16_VEC4(0.5, 0.5, 0.5, 0.0), sum;
/// fix16_vec4_add(&a, &b, &sum);
/// @endcode
static inline void __always_inline
fix16_vec4_add(const fix16_vec4_t *v0, const fix16_vec4_t *v1, fix16_vec4_t *result)
{
	fix16_vec4_set(v0->x + v1->x, v0->y + v1->y, v0->z + v1->z, v0->w + v1->w, result);
}

/// @brief Subtracts v0 from v1, component by component, in fix16_vec3_sub's order. The result may be either.
///
/// @param v1 The vector to subtract from.
/// @param v0 The vector to subtract.
/// @param[out] result The difference.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t a = FIX16_VEC4(1.0, 2.0, 3.0, 1.0), b = FIX16_VEC4(0.5, 0.5, 0.5, 0.0), diff;
/// fix16_vec4_sub(&a, &b, &diff);
/// @endcode
static inline void __always_inline
fix16_vec4_sub(const fix16_vec4_t *v1, const fix16_vec4_t *v0, fix16_vec4_t *result)
{
	fix16_vec4_set(v1->x - v0->x, v1->y - v0->y, v1->z - v0->z, v1->w - v0->w, result);
}

/// @brief Multiplies a vector by a scalar, each product rounded down as fix16_mul's. The result may be v.
///
/// @param scalar The factor.
/// @param v The vector.
/// @param[out] result The scaled vector.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t v = FIX16_VEC4(1.0, 2.0, 3.0, 1.0), twice;
/// fix16_vec4_scaled(FIX16(2.0), &v, &twice);
/// @endcode
static inline void __always_inline
fix16_vec4_scaled(fix16_t scalar, const fix16_vec4_t *v, fix16_vec4_t *result)
{
	fix16_vec4_set(fix16_mul(scalar, v->x), fix16_mul(scalar, v->y), fix16_mul(scalar, v->z), fix16_mul(scalar, v->w),
		result);
}

/// @brief The dot product of two vectors, in the caller's own code: the four products' exact 64-bit sum, rounded down
/// once. It wraps past fix16.
///
/// @param a The first vector.
/// @param b The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t a = FIX16_VEC4(1.0, 2.0, 3.0, 4.0), b = FIX16_VEC4(4.0, 3.0, 2.0, 1.0);
/// fix16_t d = fix16_vec4_inline_dot(&a, &b);
/// @endcode
__BEGIN_ASM
static inline fix16_t __always_inline
fix16_vec4_inline_dot(const fix16_vec4_t *a, const fix16_vec4_t *b)
{
#if defined(__sh__)
	__register uint32_t aux0;
	__register uint32_t aux1;

	/* As fix16_vec3_inline_dot: each "m" operand is its vector whole, so GCC writes it before the asm reads it. */
	__declare_asm("\tclrmac\n"
	              "\tmac.l @%[a]+, @%[b]+\n"
	              "\tmac.l @%[a]+, @%[b]+\n"
	              "\tmac.l @%[a]+, @%[b]+\n"
	              "\tmac.l @%[a]+, @%[b]+\n"
	              "\tsts mach, %[aux0]\n"
	              "\tsts macl, %[aux1]\n"
	              "\txtrct %[aux0], %[aux1]\n"
	              : [a] "+r" (a),
	                [b] "+r" (b),
	                [aux0] "=&r" (aux0),
	                [aux1] "=&r" (aux1)
	              : "m" (*a),
	                "m" (*b)
	              : "mach", "macl");

	return (fix16_t)aux1;
#else
	/* A game's logic built for the PC (sdk/host, #27): MAC wraps at 64 bits, so the sum is unsigned. */
	const uint64_t mac = (uint64_t)((int64_t)a->x * b->x) + (uint64_t)((int64_t)a->y * b->y) +
		(uint64_t)((int64_t)a->z * b->z) + (uint64_t)((int64_t)a->w * b->w);

	return (fix16_t)(uint32_t)(mac >> 16);
#endif /* __sh__ */
}
__END_ASM

__BEGIN_DECLS

/// @brief The dot product of two vectors: fix16_vec4_inline_dot as a call.
///
/// @param v0 The first vector.
/// @param v1 The second vector.
///
/// @return The dot product.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t a = FIX16_VEC4(1.0, 2.0, 3.0, 4.0), b = FIX16_VEC4(4.0, 3.0, 2.0, 1.0);
/// fix16_t d = fix16_vec4_dot(&a, &b);
/// @endcode
extern fix16_t fix16_vec4_dot(const fix16_vec4_t *v0, const fix16_vec4_t *v1);

/// @brief The length of a vector, for any vector fix16 holds.
///
/// @details As fix16_vec3_length.
///
/// @details The largest error against the exact length, in steps of 1/65536, over 2 million vectors in each range
/// (sdk/tests/fix16_vec_length.py, which prints these figures):
///
/// | Length                | Error | Before #1270 |
/// |-----------------------|-------|--------------|
/// | under 32.0            | 1.03  | 1.03         |
/// | 32.0 to 181.0         | 1.01  | 21.18        |
/// | 181.0 to 1000.0       | 1.00  | 93.81        |
/// | 1000.0 to 32767.0     | 1.00  | 3045.28      |
///
/// With every component under 32.0 the length is the root of the vector scaled by a power of two into [16.0, 32.0)
/// (fix16_vec4.c). With one of 32.0 or more (#1270) it is the floor of the exact root, of the 64-bit sum of the raw squares:
/// under the true length by less than a step. About 205 to 217 cycles under 32.0 and 195 (76 saturated) past it on the
/// emulator. There is no division: an interrupt handler may call it.
///
/// @param v0 The vector.
///
/// @returns The length; fix16's largest value when the length is past it (up to 65536.0).
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t v = FIX16_VEC4(1.0, 2.0, 2.0, 4.0);
/// fix16_t len = fix16_vec4_length(&v);
/// @endcode
extern fix16_t fix16_vec4_length(const fix16_vec4_t *v0);

/// @brief The unit vector of a vector, for any vector fix16 holds: each component within one step of the vector's own
/// divided by its length.
///
/// @note It divides with the DIVU: not from an interrupt handler (cpu/divu.h says who may, #765).
///
/// @param      v0     The vector.
/// @param[out] result Its unit vector, the zero vector for the zero vector; it may be v0.
///
/// ### Example
/// @code{.c}
/// fix16_vec4_t v = FIX16_VEC4(1.0, 2.0, 2.0, 4.0);
/// fix16_vec4_normalized(&v, &v);
/// @endcode
extern void fix16_vec4_normalized(const fix16_vec4_t *v0, fix16_vec4_t *result);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_VEC4_H_ */
