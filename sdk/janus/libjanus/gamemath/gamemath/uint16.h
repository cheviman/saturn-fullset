/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_UINT16_H_
#define _JANUS_GAMEMATH_UINT16_H_

/**
 * @file
 * @brief Declares uint16_vec2_t, a 2D vector of uint16_t components, with macros and inline functions for
 * initialization, copying, addition, subtraction, and scaling.
 */

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @addtogroup MATH
/// @defgroup MATH_UINT16 Uint16
/// @ingroup MATH
/// @{

/// @brief 2-vector of type @p uint16_t.
typedef struct {
    /// @brief _X_ component.
    uint16_t x;
    /// @brief _Y_ component.
    uint16_t y;
} __aligned(4) uint16_vec2_t;

/// @brief 2-vector initializer.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define UINT16_VEC2_INITIALIZER(x, y)                                          \
{                                                                              \
    (x),                                                                       \
    (y)                                                                        \
}

/// @brief 2-vector.
///
/// @param x The _X_ component.
/// @param y The _Y_ component.
#define UINT16_VEC2(x, y)                                                      \
((uint16_vec2_t){                                                              \
    (x),                                                                       \
    (y)                                                                        \
})

/// @brief Sets a 2-vector to zero.
///
/// @param[out] result The vector to zero.
///
/// ### Example
/// @code{.c}
/// uint16_vec2_t v;
/// uint16_vec2_zero(&v);
/// @endcode
static inline void __always_inline
uint16_vec2_zero(uint16_vec2_t *result)
{
    result->x = 0;
    result->y = 0;
}

/// @brief Copies a 2-vector into another.
///
/// @param[in] v0 The vector to copy.
/// @param[out] result The destination vector.
///
/// ### Example
/// @code{.c}
/// uint16_vec2_t src = UINT16_VEC2(1, 2), dst;
/// uint16_vec2_dup(&src, &dst);
/// @endcode
static inline void __always_inline
uint16_vec2_dup(const uint16_vec2_t * __restrict v0,
  uint16_vec2_t * __restrict result)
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
/// uint16_vec2_t a = UINT16_VEC2(1, 2), b = UINT16_VEC2(3, 4), c;
/// uint16_vec2_add(&a, &b, &c);
/// @endcode
static inline void __always_inline
uint16_vec2_add(const uint16_vec2_t * __restrict v0,
  const uint16_vec2_t * __restrict v1,
  uint16_vec2_t * __restrict result)
{
    result->x = v0->x + v1->x;
    result->y = v0->y + v1->y;
}

/// @brief Subtracts two 2-vectors, component by component, into result.
///
/// @param[in] v0 The vector to subtract from.
/// @param[in] v1 The vector to subtract.
/// @param[out] result The difference.
///
/// ### Example
/// @code{.c}
/// uint16_vec2_t a = UINT16_VEC2(3, 4), b = UINT16_VEC2(1, 2), c;
/// uint16_vec2_sub(&a, &b, &c);
/// @endcode
static inline void __always_inline
uint16_vec2_sub(const uint16_vec2_t * __restrict v0,
  const uint16_vec2_t * __restrict v1,
  uint16_vec2_t * __restrict result)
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
/// uint16_vec2_t a = UINT16_VEC2(1, 2), b;
/// uint16_vec2_scale(3, &a, &b);
/// @endcode
static inline void __always_inline
uint16_vec2_scale(const uint8_t scalar, const uint16_vec2_t * __restrict v0,
  uint16_vec2_t * __restrict result)
{
    result->x = scalar * v0->x;
    result->y = scalar * v0->y;
}

/// @brief Multiplies a 2-vector in place by a scalar.
///
/// @param scalar The multiplier.
/// @param in_out The vector to scale in place.
///
/// ### Example
/// @code{.c}
/// uint16_vec2_t v = UINT16_VEC2(10, 20);
/// uint16_vec2_scaled(3, &v);
/// @endcode
static inline void __always_inline
uint16_vec2_scaled(const uint8_t scalar, uint16_vec2_t *in_out)
{
    in_out->x = scalar * in_out->x;
    in_out->y = scalar * in_out->y;
}

/// @brief Formats a 2-vector as "(x,y)" into a string buffer.
///
/// @param v0 The vector to format.
/// @param buffer The buffer to write into.
///
/// @return The string length, not counting the NUL character.
///
/// ### Example
/// @code{.c}
/// uint16_vec2_t v = UINT16_VEC2(100, 200);
/// char buf[64];
/// uint16_vec2_str(&v, buf);
/// @endcode
extern size_t uint16_vec2_str(const uint16_vec2_t *v0, char *buffer);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_UINT16_H_ */
