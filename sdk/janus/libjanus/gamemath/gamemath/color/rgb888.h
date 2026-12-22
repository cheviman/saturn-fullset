/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_COLOR_RGB888_H_
#define _JANUS_GAMEMATH_COLOR_RGB888_H_

/**
 * @file
 * @brief Declares the RGB888 color type and macros for constructing, converting, and manipulating 24-bit RGB color
 * values.
 */

#include <gamemath/color.h>

/// @addtogroup MATH_COLOR
/// @defgroup MATH_COLOR_RGB888 RGB888
/// @ingroup MATH_COLOR
/// @{

/// @brief A 24-bit color in a 32-bit word: the cc bit on top (bit 31), then a byte each of blue, green and red.
union rgb888 {
    struct {
#if defined(__sh__)
        /// @brief The cc bit, the word's bit 31.
        unsigned int cc:1;
        unsigned int :7;
        /// @brief The blue component, 0 to 255.
        unsigned int b:8;
        /// @brief The green component, 0 to 255.
        unsigned int g:8;
        /// @brief The red component, 0 to 255.
        unsigned int r:8;
#else
        /* A game's logic built for the PC (sdk/host, #27): the fields the other way round, as rgb1555_t's. */
        unsigned int r:8;
        unsigned int g:8;
        unsigned int b:8;
        unsigned int :7;
        unsigned int cc:1;
#endif /* __sh__ */
    } __packed;

#if defined(__sh__)
    /// @brief The word's first three bytes: comp[0] holds the cc bit, comp[1] is blue, comp[2] green; red is not in it.
    uint8_t comp[3];
#endif /* __sh__: the word's first bytes are its last ones on a little-endian PC, so comp isn't there */
    /// @brief The color as a single 32-bit word.
    uint32_t raw;
} __aligned(4);

/// @brief Builds an rgb888 initializer from the cc bit and 8-bit red, green, blue values.
///
/// @param _cc The cc bit, 0 or 1.
/// @param _r The red component, 0 to 255.
/// @param _g The green component, 0 to 255.
/// @param _b The blue component, 0 to 255.
#if defined(__sh__)
#define RGB888_INITIALIZER(_cc, _r, _g, _b)                                    \
{                                                                              \
    {                                                                          \
        _cc,                                                                   \
        _b,                                                                    \
        _g,                                                                    \
        _r                                                                     \
    }                                                                          \
}
#else
#define RGB888_INITIALIZER(_cc, _r, _g, _b)     { { _r, _g, _b, _cc } }
#endif /* __sh__ */

/// @brief Builds an rgb888 value from the cc bit and 8-bit red, green, blue values.
///
/// @param _cc The cc bit, 0 or 1.
/// @param _r The red component, 0 to 255.
/// @param _g The green component, 0 to 255.
/// @param _b The blue component, 0 to 255.
#define RGB888(_cc, _r, _g, _b)                                                \
    ((rgb888_t)RGB888_INITIALIZER(_cc, _r, _g, _b))

/// @brief Builds an rgb888 initializer from 5-bit red, green, blue values: each shifted left 3, with its own top 3 bits
/// under it (x << 3 | x >> 2), so 0 gives 0, 1 gives 8, 16 gives 132 and 31 gives 255, the 32 values spread evenly
/// over 0 to 255 (tested on every value of each channel by sdk/tests/rgb1555_rgb888.py).
///
/// @param _msb The most significant bit of the 1555 color, unused by the scaling.
/// @param _r The red component, 0 to 31.
/// @param _g The green component, 0 to 31.
/// @param _b The blue component, 0 to 31.
/// @param _cc The cc bit, 0 or 1.
#define RGB1555_RGB888_INITIALIZER(_msb, _r, _g, _b, _cc)                      \
    RGB888_INITIALIZER(_cc, ((_r) << 3) | ((_r) >> 2),                         \
                            ((_g) << 3) | ((_g) >> 2),                         \
                            ((_b) << 3) | ((_b) >> 2))

/// @brief Builds an rgb888 value from 5-bit red, green, blue values, each widened as RGB1555_RGB888_INITIALIZER does.
///
/// @param _msb The most significant bit of the 1555 color, unused by the scaling.
/// @param _r The red component, 0 to 31.
/// @param _g The green component, 0 to 31.
/// @param _b The blue component, 0 to 31.
/// @param _cc The cc bit, 0 or 1.
#define RGB1555_RGB888(_msb, _r, _g, _b, _cc)                                  \
    ((rgb888_t)RGB1555_RGB888_INITIALIZER(_msb, _r, _g, _b, _cc))

/// @brief Converts a 1555 color to 888, each channel widened as RGB1555_RGB888_INITIALIZER does; cc is 0.
///
/// @param[in] color_1555 The source 1555 color.
/// @param[out] result The converted 888 color.
///
/// ### Example
/// @code{.c}
/// rgb1555_t c1555 = RGB1555(1, 31, 16, 0);
/// rgb888_t c888;
/// rgb1555_rgb888_conv(&c1555, &c888);
/// @endcode
extern void rgb1555_rgb888_conv(const rgb1555_t *color_1555, rgb888_t *result);

/// @}

#endif /* !_JANUS_GAMEMATH_COLOR_RGB888_H_ */
