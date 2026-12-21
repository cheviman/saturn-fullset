/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_INT16_H_
#define _JANUS_GAMEMATH_INT16_H_

/**
 * @file
 * @brief Declares the int16_vec2_t 2D vector type and inline arithmetic operations (add, sub, scale, dup, zero) for
 * 16-bit integer vectors.
 */

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @addtogroup MATH
/// @defgroup MATH_INT16 Int16
/// @ingroup MATH
/// @{

/// @brief 2-vector of type @p int16_t.
typedef struct {
    /// @brief _X_ component.
    int16_t x;
    /// @brief _Y_ component.
    int16_t y;
} __aligned(4) int16_vec2_t;

/// @brief 2-vector initializer.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define INT16_VEC2_INITIALIZER(x, y)                                           \
{                                                                              \
    (x),                                                                       \
    (y)                                                                        \
}

/// @brief 2-vector setter.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define INT16_VEC2(x, y)                                                       \
((int16_vec2_t){                                                               \
    (x),                                                                       \
    (y)                                                                        \
})

/// @brief Sets both components of a 2-vector to zero.
///
/// @param[out] result The vector to zero.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t pos;
/// int16_vec2_zero(&pos);
/// @endcode
static inline void __always_inline
int16_vec2_zero(int16_vec2_t *result)
{
    result->x = 0;
    result->y = 0;
}

/// @brief Copies the components of one 2-vector into another.
///
/// @param[in] v0 The source vector.
/// @param[out] result The vector to copy into.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t start = INT16_VEC2(10, 20), backup;
/// int16_vec2_dup(&start, &backup);
/// @endcode
static inline void __always_inline
int16_vec2_dup(const int16_vec2_t * __restrict v0,
  int16_vec2_t * __restrict result)
{
    result->x = v0->x;
    result->y = v0->y;
}

/// @brief Adds two 2-vectors, component by component, into result.
///
/// @param[in] v0 The first vector.
/// @param[in] v1 The second vector.
/// @param[out] result The sum.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t a = INT16_VEC2(1, 2), b = INT16_VEC2(3, 4), sum;
/// int16_vec2_add(&a, &b, &sum);
/// @endcode
static inline void __always_inline
int16_vec2_add(const int16_vec2_t * __restrict v0,
  const int16_vec2_t * __restrict v1,
  int16_vec2_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
}

/// @brief Subtracts two 2-vectors, component by component, into result.
///
/// @param[in] v0 The first vector.
/// @param[in] v1 The second vector.
/// @param[out] result The difference.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t a = INT16_VEC2(1, 2), b = INT16_VEC2(3, 4), diff;
/// int16_vec2_sub(&a, &b, &diff);
/// @endcode
static inline void __always_inline
int16_vec2_sub(const int16_vec2_t * __restrict v0,
  const int16_vec2_t * __restrict v1,
  int16_vec2_t * __restrict result)
{
    result->x = v0->x - v1->x;
    result->y = v0->y - v1->y;
}

/// @brief Multiplies a 2-vector by a scalar, component by component, into result.
///
/// @param scalar The multiplier.
/// @param[in] v0 The vector to scale.
/// @param[out] result The scaled vector.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t dir = INT16_VEC2(100, 200), scaled;
/// int16_vec2_scale(3, &dir, &scaled);
/// @endcode
static inline void __always_inline
int16_vec2_scale(int8_t scalar, const int16_vec2_t * __restrict v0,
  int16_vec2_t * __restrict result)
{
    result->x = scalar * v0->x;
    result->y = scalar * v0->y;
}

/// @brief Multiplies a 2-vector by a scalar, component by component, in place.
///
/// @param scalar The multiplier.
/// @param in_out The vector to scale in place.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t velocity = INT16_VEC2(3, -1);
/// int16_vec2_scaled(2, &velocity);
/// @endcode
static inline void __always_inline
int16_vec2_scaled(int8_t scalar, int16_vec2_t *in_out)
{
    in_out->x = scalar * in_out->x;
    in_out->y = scalar * in_out->y;
}

/// @brief Formats a 2-vector as "(x,y)" into a string buffer.
///
/// @param v0 The vector to format.
/// @param[out] buffer The buffer to write into.
///
/// @return The string length, not counting the `NUL` character.
///
/// ### Example
/// @code{.c}
/// int16_vec2_t pos = INT16_VEC2(10, 20);
/// char buf[32]; int16_vec2_str(&pos, buf);
/// @endcode
extern size_t int16_vec2_str(const int16_vec2_t *v0, char *buffer);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_INT16_H_ */
