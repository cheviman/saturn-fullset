/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_COLOR_H_
#define _JANUS_GAMEMATH_COLOR_H_

/**
 * @file
 * @brief Declares the rgb1555_t, rgb888_t, and hsv_t color type aliases for use in the Janus game math library.
 */

#include <sys/cdefs.h>

#include <stdint.h>

/// @defgroup MATH_COLOR Color
/// @ingroup MATH

/** A color in 16 bits: the MSB and 5 bits each of blue, green and red (color/rgb1555.h). */
typedef union rgb1555 rgb1555_t;
/** An RGB color, declared as a union; no size or channel layout is given here. */
typedef union rgb888 rgb888_t;
/** A color in HSV, declared as a union; no fields are given here. */
typedef union hsv hsv_t;

#endif /* !_JANUS_GAMEMATH_COLOR_H_ */
