/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FLOAT_H_
#define _JANUS_GAMEMATH_FLOAT_H_

/**
 * @file
 * @brief Provides C++-only inline definitions of floating-point fmod and fmodf remainder functions for the game math
 * library.
 */

#include <sys/cdefs.h>

#include <stdint.h>

/// @defgroup MATH_FLOAT Float
/// @ingroup MATH

#if defined(__cplusplus)
constexpr static inline double fmod(double x, double y) { return (x - static_cast<int>(x / y) * y); }

constexpr static inline float fmodf(float x, float y) { return (x - static_cast<int>(x / y) * y); }
#endif /* !__cplusplus */

#endif /* !_JANUS_GAMEMATH_FLOAT_H_ */
