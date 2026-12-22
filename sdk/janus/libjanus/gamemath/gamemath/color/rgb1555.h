/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_COLOR_RGB1555_H_
#define _JANUS_GAMEMATH_COLOR_RGB1555_H_

/**
 * @file
 * @brief Declares the 16-bit RGB1555 color type, its initializer and conversion macros, and a function converting
 * RGB888 colors to RGB1555.
 */

#include <gamemath/color.h>

/// @addtogroup MATH_COLOR
/// @defgroup MATH_COLOR_RGB1555 RGB1555
/// @ingroup MATH_COLOR
/// @{

/// @brief A 16-bit color: the MSB, then 5 bits each of blue, green and red, from the top bit down.
union rgb1555 {
    struct {
#if defined(__sh__)
        /// @brief The MSB, bit 15, above the three channels.
        unsigned int msb:1;
        /// @brief The blue component, 5 bits.
        unsigned int b:5;
        /// @brief The green component, 5 bits.
        unsigned int g:5;
        /// @brief The red component, 5 bits.
        unsigned int r:5;
#else
        /* A game's logic built for the PC (sdk/host, #27): a little-endian compiler gives the first field the low
         * bits, so the same word takes them the other way round. */
        unsigned int r:5;
        unsigned int g:5;
        unsigned int b:5;
        unsigned int msb:1;
#endif /* __sh__ */
    } __packed;

    /// @brief The raw 16-bit value of the color.
    uint16_t raw;
} __aligned(2);

/// @brief Initializes a compound literal of type rgb1555_t from separate component values.
///
/// @param _msb The MSB, bit 15, 0 or 1.
/// @param _r The red component, 5 bits.
/// @param _g The green component, 5 bits.
/// @param _b The blue component, 5 bits.
#if defined(__sh__)
#define RGB1555_INITIALIZER(_msb, _r, _g, _b)                                  \
{                                                                              \
    {                                                                          \
        _msb,                                                                  \
        _b,                                                                    \
        _g,                                                                    \
        _r                                                                     \
    }                                                                          \
}
#else
#define RGB1555_INITIALIZER(_msb, _r, _g, _b)   { { _r, _g, _b, _msb } }
#endif /* __sh__ */

/// @brief Creates a cast rgb1555_t value from separate component values.
///
/// @param _msb The MSB, bit 15, 0 or 1.
/// @param _r The red component, 5 bits.
/// @param _g The green component, 5 bits.
/// @param _b The blue component, 5 bits.
#define RGB1555(_msb, _r, _g, _b)                                              \
    ((rgb1555_t)RGB1555_INITIALIZER(_msb, _r, _g, _b))

/// @brief Initializes a compound literal of type rgb1555_t from 8-bit color values, dropping the low 3 bits of each
/// channel.
///
/// @param _msb The MSB, bit 15, 0 or 1.
/// @param _r The red component, 8 bits.
/// @param _g The green component, 8 bits.
/// @param _b The blue component, 8 bits.
#define RGB888_RGB1555_INITIALIZER(_msb, _r, _g, _b)                           \
    RGB1555_INITIALIZER(_msb, (_r) >> 3, (_g) >> 3, (_b) >> 3)

/// @brief Creates a cast rgb1555_t value from 8-bit color values, dropping the low 3 bits of each channel.
///
/// @param _msb The MSB, bit 15, 0 or 1.
/// @param _r The red component, 8 bits.
/// @param _g The green component, 8 bits.
/// @param _b The blue component, 8 bits.
#define RGB888_RGB1555(_msb, _r, _g, _b)                                       \
    ((rgb1555_t)RGB888_RGB1555_INITIALIZER(_msb, _r, _g, _b))

/// @brief Converts an RGB888 color to RGB1555 by dropping the low 3 bits of each channel; the MSB is set.
///
/// @param[in] color_888 The source color in 8-bit per channel format.
/// @param[out] result The converted color.
///
/// ### Example
/// @code{.c}
/// rgb888_t color = RGB888(1, 255, 128, 64);
/// rgb1555_t out;
/// rgb888_rgb1555_conv(&color, &out);
/// @endcode
extern void rgb888_rgb1555_conv(const rgb888_t *color_888, rgb1555_t *result);

/// @}

#endif /* !_JANUS_GAMEMATH_COLOR_RGB1555_H_ */
