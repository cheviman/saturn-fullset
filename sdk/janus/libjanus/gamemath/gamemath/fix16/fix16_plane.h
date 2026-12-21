/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes <abra185@gmail.com>
 */

#ifndef _JANUS_GAMEMATH_FIX16_PLANE_H_
#define _JANUS_GAMEMATH_FIX16_PLANE_H_

/**
 * @file
 * @brief Declares the fixed-point 16-bit plane type, its initializer macro, and a function to format a plane as a
 * string.
 */

#include <gamemath/fix16/fix16_vec3.h>

__BEGIN_DECLS

/// @addtogroup MATH_FIX16_PLANES
/// @{

/// @brief Initializes a fix16_plane_t from six integer values.
///
/// @param nx The plane normal's x component.
/// @param ny The plane normal's y component.
/// @param nz The plane normal's z component.
/// @param dx The plane d vector's x component.
/// @param dy The plane d vector's y component.
/// @param dz The plane d vector's z component.
#define FIX16_PLANE_INITIALIZER(nx, ny, nz, dx, dy, dz)                        \
{                                                                              \
    .normal = {                                                                \
        FIX16(nx),                                                             \
        FIX16(ny),                                                             \
        FIX16(nz)                                                              \
    },                                                                         \
    .d = {                                                                     \
        FIX16(dx),                                                             \
        FIX16(dy),                                                             \
        FIX16(dz)                                                              \
    }                                                                          \
}

/// @brief A plane defined by a normal vector and a d vector, both in fixed point.
typedef struct fix16_plane {
    /// @brief The plane's normal vector.
    fix16_vec3_t normal;
    /// @brief The plane's d vector.
    fix16_vec3_t d;
} fix16_plane_t;

/// @brief Formats a plane as a string, writing the normal vector, a comma, and the d vector into a buffer.
///
/// @param plane The plane to format.
/// @param[out] buffer Where to write the string.
/// @param decimals How many fractional digits to show.
///
/// @return The string length, not counting the NUL character.
///
/// ### Example
/// @code{.c}
/// fix16_plane_t p = FIX16_PLANE_INITIALIZER(0.0, 1.0, 0.0, 0.0, 2.0, 0.0);
/// char buf[64];
/// fix16_plane_str(&p, buf, 4);
/// @endcode
extern size_t fix16_plane_str(const fix16_plane_t *plane, char *buffer, int32_t decimals);

/// @}

__END_DECLS

#endif /* !_JANUS_GAMEMATH_FIX16_PLANE_H_ */
