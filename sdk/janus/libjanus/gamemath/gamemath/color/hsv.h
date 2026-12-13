/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_COLOR_HSV_H_
#define _JANUS_GAMEMATH_COLOR_HSV_H_

/**
 * @file
 * @brief Declares the HSV color type, initializer macros, and a function to convert RGB888 colors to HSV.
 */

#include <gamemath/color.h>

/// @addtogroup MATH_COLOR
/// @defgroup MATH_COLOR_HSV HSV
/// @ingroup MATH_COLOR
/// @{

/// @brief A color in HSV (hue, saturation, value), packed as three bytes.
union hsv {
    struct {
        /// @brief The value component.
        uint8_t v;
        /// @brief The saturation component.
        uint8_t s;
        /* XXX: Hue is in the range of [0..255] instead of [0..360] */
        /// @brief The hue component, in the range [0..255] instead of [0..360].
        uint8_t h;
    };

    /// @brief The three components as a byte array.
    uint8_t comp[3];
} __aligned(4);

/// @brief Initializes an hsv_t from hue, saturation, and value.
///
/// @param _h The hue component.
/// @param _s The saturation component.
/// @param _v The value component.
#define HSV_INITIALIZER(_h, _s, _v)                                            \
{                                                                              \
    {                                                                          \
        _v,                                                                    \
        _s,                                                                    \
        _h                                                                     \
    }                                                                          \
}

/// @brief Creates an hsv_t from hue, saturation, and value.
///
/// @param _h The hue component.
/// @param _s The saturation component.
/// @param _v The value component.
#define HSV(_h, _s, _v)                                                        \
    ((hsv_t)HSV_INITIALIZER(_h, _s, _v))

/// @brief Meant to convert an RGB888 color to HSV, but its body is empty: it writes nothing to result.
///
/// @param[in] color_888 The RGB888 color to convert.
/// @param[out] result Where the resulting HSV color is written.
///
/// @par Example
/// @code{.c}
/// rgb888_hsv_conv(&color, &result);
/// @endcode
extern void rgb888_hsv_conv(const rgb888_t *color_888, hsv_t *result);

/// @}

#endif /* !_JANUS_GAMEMATH_COLOR_HSV_H_ */
