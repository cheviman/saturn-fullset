/*-
 * Copyright (c) Authors of libfixmath
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 * OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef _JANUS_GAMEMATH_UINT32_H_
#define _JANUS_GAMEMATH_UINT32_H_

/**
 * @file
 * @brief Declares utility functions for 32-bit unsigned integer operations, including logarithms, powers of two, and
 * bitwise rounding.
 */

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @addtogroup MATH
/// @defgroup MATH_UINT32 UInt32
/// @ingroup MATH
/// @{

/// @brief Returns the base-2 logarithm of a 32-bit unsigned integer, computed by binary search (returns 0 when the
/// value is 0).
///
/// @param value The number to take the logarithm of.
///
/// @return The integer base-2 logarithm of value.
///
/// ### Example
/// @code{.c}
/// uint32_log2(256);
/// @endcode
extern uint32_t uint32_log2(uint32_t value);

/// @brief Returns the base-2 logarithm of a 32-bit unsigned integer: @ref uint32_log2 by libyaul's other name, 0 for 0.
///
/// @details libyaul's counted right shifts until the value reached 1; it gave the same for every value (#927).
///
/// @param value The number to take the logarithm of.
///
/// @return The integer base-2 logarithm of value.
///
/// ### Example
/// @code{.c}
/// uint32_loop_log2(256);
/// @endcode
extern uint32_t uint32_loop_log2(uint32_t value);

/// @brief Rounds a 32-bit unsigned integer up to the next power of two.
///
/// @param value The number to round up.
///
/// @return The smallest power of two that is greater than or equal to value.
///
/// ### Example
/// @code{.c}
/// uint32_pow2_round_next(100);
/// @endcode
extern uint32_t uint32_pow2_round_next(uint32_t value);

/// @brief Rounds a 32-bit unsigned integer up to a multiple of 2^pow.
///
/// @param value The number to round.
/// @param pow The exponent: the result is a multiple of 2^pow.
///
/// @return The smallest multiple of 2^pow that is value or more.
///
/// ### Example
/// @code{.c}
/// uint32_pow2_round(100, 4);
/// @endcode
static inline uint32_t __always_inline
uint32_pow2_round(uint32_t value, uint32_t pow)
{
    return (((value + ((1 << pow) - 1)) >> pow) << pow);
}

/// @brief Reads a number's hexadecimal digits as decimal ones: the number a BCD value stands for (#933).
///
/// @details Digit k, bits 4k to 4k + 3, counts its value times 10^k, a digit above 9 too: 0x1A gives 20. Any value
/// fits: 0xFFFFFFFF gives 166666665.
///
/// @param value The digits, four bits each.
///
/// @return The digits' sum, each times its power of ten.
///
/// ### Example
/// @code{.c}
/// uint32_t year = uint32_digits_decimal(0x1997); // 1997, from the SMPC's clock
/// @endcode
static inline uint32_t
uint32_digits_decimal(uint32_t value)
{
    uint32_t number = 0;

    // From the highest digit, each step times 10 and the next one: a multiply by a constant and no division.
    for (int32_t shift = 28; shift >= 0; shift -= 4) {
        number = (number * 10) + ((value >> shift) & 0xF);
    }

    return number;
}

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_UINT32_H_ */
