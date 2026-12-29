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
 * @brief C++ only: fmod and fmodf as <math.h> declares them, and a constexpr remainder for the game math library's own constants.
 */

#include <sys/cdefs.h>

#include <stdint.h>

/// @defgroup MATH_FLOAT Float
/// @ingroup MATH

#if defined(__cplusplus)
/* fmod and fmodf as <math.h> has them: the C library's. This file defined its own, static, which <math.h> or <cmath>
 * before or after it refused (#1151). Declared and not included: <math.h> would make M_PI and the others double in
 * every program (defs.h) */
extern "C" {
double fmod(double x, double y);
float fmodf(float x, float y);
}

/* What angle.h's constants take the remainder with: constexpr, which <math.h>'s fmod isn't, and only for a quotient
 * that an int holds */
constexpr static inline double __gamemath_fmod(double x, double y) { return (x - static_cast<int>(x / y) * y); }
#endif /* !__cplusplus */

#endif /* !_JANUS_GAMEMATH_FLOAT_H_ */
