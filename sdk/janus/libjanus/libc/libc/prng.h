#ifndef _LIB_PRNG_H_
#define _LIB_PRNG_H_

/// @file
/// @brief Pseudo-random number generators: xorshift32 and xorwow, with seed functions.

#include <stdint.h>

#include <sys/cdefs.h>

typedef uint8_t crc_t;

__BEGIN_DECLS

/// @brief Sets the xorshift32 generator state to the given seed value.
/// @details The seed must be non-zero; a zero state produces only zeros.
/// @param seed Initial 32-bit state for the xorshift32 generator.
///
/// ### Example
/// @code{.c}
/// prng_xorshift32_seed(0xDEADBEEF);
/// @endcode
extern void prng_xorshift32_seed(uint32_t seed);
/// @brief Generates the next pseudo-random 32-bit value using xorshift32.
/// @details Uses Marsaglia's xorshift algorithm with shifts 13, 17, 5.
/// @return The next pseudo-random uint32_t value.
///
/// ### Example
/// @code{.c}
/// uint32_t r = prng_xorshift32();
/// @endcode
extern uint32_t prng_xorshift32(void);

/// @brief Seeds the xorwow generator with a single 32-bit value.
/// @details Fills the five-word state array with s in x[0] and zeros elsewhere.
/// @param seed Initial seed placed in the first word of the state array.
///
/// ### Example
/// @code{.c}
/// prng_xorwow_seed(0x12345678);
/// @endcode
extern void prng_xorwow_seed(uint32_t seed);
/// @brief Generates the next pseudo-random 32-bit value using xorwow.
/// @details Uses Marsaglia's xorwow algorithm with a 362437-word counter.
/// @return The next pseudo-random uint32_t value.
///
/// ### Example
/// @code{.c}
/// uint32_t r = prng_xorwow();
/// @endcode
extern uint32_t prng_xorwow(void);

__END_DECLS

#endif /* _LIB_PRNG_H_ */
