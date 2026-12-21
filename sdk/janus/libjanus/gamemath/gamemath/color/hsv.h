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
        /// @brief The hue component: 256 a turn (0 red, about 43 yellow, 85 green, 128 cyan, 171 blue, 213
        /// magenta), so it wraps as an angle does; 0 for a grey.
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

/// @brief Converts an RGB888 color to HSV by the hexcone model, the one Python's colorsys.rgb_to_hsv uses: the value
/// is the largest component, the saturation the spread (largest minus smallest) over the value in steps of 1/255, the
/// hue the angle on the hexcone in 256 steps a turn; each rounded to the nearest step. A grey has hue and saturation
/// 0; the cc bit is not read.
///
/// @param[in] color_888 The RGB888 color to convert.
/// @param[out] result Where the resulting HSV color is written.
///
/// ### Example
/// @code{.c}
/// rgb888_t color = RGB888(0, 255, 128, 0);
/// hsv_t result;
/// rgb888_hsv_conv(&color, &result);
/// @endcode
extern void rgb888_hsv_conv(const rgb888_t *color_888, hsv_t *result);

/// @}

#endif /* !_JANUS_GAMEMATH_COLOR_HSV_H_ */
