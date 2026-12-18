/**
 *    Name:         uint64.h
 *    Description:  Unsigned 64-bit integers: the integer square root of a 64-bit value (#585)
 *    Version:      0.1.2
 *    Created:      09-12-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The root is the exact floor(sqrt(v)) for every v from 0 to 2^64 - 1: no step is rounded, so it is the largest
 *    r with r * r <= v. It is the length of a vector whose squared length is a sum of 64-bit products (a fix16
 *    difference squared is up to 2^62, three of them under 2^64), the root itself a fix16 when the sum is of fix16
 *    values (sqrt(2^32 * 2^32) = 2^32 for 2^16 * 2^16, the units squared). fix16_sqrt takes a fix16 and gives a fix16;
 *    this takes the 64-bit sum whole, before anything is dropped.
 */

/**
 * @file
 * @brief Unsigned 64-bit integers: the integer square root of a 64-bit value (#585).
 */

#ifndef _JANUS_GAMEMATH_UINT64_H_
#define _JANUS_GAMEMATH_UINT64_H_

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @brief The integer square root, floor(sqrt(@p value)): the largest r with r * r <= @p value.
///
/// @details Found bit by bit (the restoring method: each bit of the root kept when the remainder can take it), from
/// the highest bit the value can have down: one step for each two bits of the value, 32 at most.
///
/// @param value Any 64-bit value.
///
/// @returns The root, 0 to 2^32 - 1.
///
/// ### Example
/// @code{.c}
/// uint32_t side = 1000; // the count of units in a side
/// uint64_t sum = (uint64_t)side * (uint64_t)side; // the squared length, a 64-bit product
/// uint32_t length = uint64_sqrt(sum); // 1000, the root of the sum
/// @endcode
extern uint32_t uint64_sqrt(uint64_t value);

__END_DECLS

#endif /* !_JANUS_GAMEMATH_UINT64_H_ */
