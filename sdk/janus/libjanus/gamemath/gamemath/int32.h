/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_INT32_H_
#define _JANUS_GAMEMATH_INT32_H_

/**
 * @file
 * @brief Declares int32_vec2_t, a 2-vector of int32_t components, with inline arithmetic operations (add, sub, scale,
 * dup, zero) and a string formatting function.
 */

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @addtogroup MATH
/// @defgroup MATH_INT32 Int32
/// @ingroup MATH
/// @{

/// @brief 2-vector of type @p int32_t.
typedef struct {
    /// @brief _X_ component.
    int32_t x;
    /// @brief _Y_ component.
    int32_t y;
} __aligned(4) int32_vec2_t;

/// @brief 2-vector initializer.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define INT32_VEC2_INITIALIZER(x, y)                                           \
{                                                                              \
    (x),                                                                       \
    (y)                                                                        \
}

/// @brief 2-vector.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define INT32_VEC2(x, y)                                                       \
((int32_vec2_t){                                                               \
    (x),                                                                       \
    (y)                                                                        \
})

/// @brief Sets both components of a 2-vector to zero.
///
/// @param[out] result The vector to zero.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t v;
/// int32_vec2_zero(&v);
/// @endcode
static inline void __always_inline
int32_vec2_zero(int32_vec2_t *result)
{
    result->x = 0;
    result->y = 0;
}

/// @brief Copies one 2-vector into another, component by component.
///
/// @param[in] v0 The vector to copy from.
/// @param[out] result The vector to copy into.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t a = INT32_VEC2(1, 2), b;
/// int32_vec2_dup(&a, &b);
/// @endcode
static inline void __always_inline
int32_vec2_dup(const int32_vec2_t * __restrict v0,
  int32_vec2_t * __restrict result)
{
    result->x = v0->x;
    result->y = v0->y;
}

/// @brief Adds two 2-vectors, component by component, into result.
///
/// @param[in] v0 The first vector.
/// @param[in] v1 The second vector.
/// @param[out] result Where the sum is written.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t a = INT32_VEC2(1, 2), b = INT32_VEC2(3, 4), c;
/// int32_vec2_add(&a, &b, &c);
/// @endcode
static inline void __always_inline
int32_vec2_add(const int32_vec2_t * __restrict v0,
  const int32_vec2_t * __restrict v1,
  int32_vec2_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
}

/// @brief Subtracts two 2-vectors, component by component, into result.
///
/// @param[in] v0 The vector to subtract from.
/// @param[in] v1 The vector to subtract.
/// @param[out] result Where the difference is written.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t a = INT32_VEC2(1, 2), b = INT32_VEC2(3, 4), c;
/// int32_vec2_sub(&a, &b, &c);
/// @endcode
static inline void __always_inline
int32_vec2_sub(const int32_vec2_t * __restrict v0,
  const int32_vec2_t * __restrict v1,
  int32_vec2_t * __restrict result)
{
    result->x = v0->x - v1->x;
    result->y = v0->y - v1->y;
}

/// @brief Multiplies a 2-vector by a scalar, component by component, into result.
///
/// @param scalar The multiplier.
/// @param[in] v0 The vector to scale.
/// @param[out] result Where the scaled vector is written.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t a = INT32_VEC2(10, 20), b;
/// int32_vec2_scale(3, &a, &b);
/// @endcode
static inline void __always_inline
int32_vec2_scale(int8_t scalar, const int32_vec2_t * __restrict v0,
  int32_vec2_t * __restrict result)
{
    result->x = scalar * v0->x;
    result->y = scalar * v0->y;
}

/// @brief Multiplies a 2-vector by a scalar in place, component by component.
///
/// @param scalar The multiplier.
/// @param in_out The vector to scale in place.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t v = INT32_VEC2(10, 20);
/// int32_vec2_scaled(2, &v);
/// @endcode
static inline void __always_inline
int32_vec2_scaled(int8_t scalar, int32_vec2_t *in_out)
{
    in_out->x = scalar * in_out->x;
    in_out->y = scalar * in_out->y;
}

/// @brief Formats a 2-vector as "(x,y)" into a buffer.
///
/// @param v0 The vector to format.
/// @param buffer The buffer to write into.
///
/// @return The string length, not counting the NUL character.
///
/// ### Example
/// @code{.c}
/// int32_vec2_t v = INT32_VEC2(10, 20);
/// char buf[64];
/// int32_vec2_str(&v, buf);
/// @endcode
extern size_t int32_vec2_str(const int32_vec2_t *v0, char *buffer);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_INT32_H_ */
