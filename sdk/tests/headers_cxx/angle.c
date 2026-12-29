/**
 *    Name:         angle.c
 *    Description:  DEG2ANGLE() and RAD2ANGLE() of a half turn or more in C (#1159): the turn's 16 bits, as in C++
 *                  (use.cpp), in static initializers and with no overflow. Compiling is the check.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <gamemath.h>

/* C doesn't count arithmetic on doubles as an integer constant expression, which _Static_assert asks for: GCC works it
 * out and -pedantic says so. A static initializer, below, asks for less, and stays under -pedantic */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
_Static_assert(DEG2ANGLE(90.0) == 0x4000, "DEG2ANGLE");
_Static_assert(DEG2ANGLE(-45.0) == -0x2000, "DEG2ANGLE of a negative");
_Static_assert(DEG2ANGLE(-180.0) == -0x8000, "DEG2ANGLE of a half turn back");
_Static_assert(DEG2ANGLE(180.0) == -0x8000, "DEG2ANGLE of a half turn");
_Static_assert(DEG2ANGLE(270.0) == -0x4000, "DEG2ANGLE past a half turn");
_Static_assert(DEG2ANGLE(360.0) == 0, "DEG2ANGLE of a turn");
_Static_assert(DEG2ANGLE(-270.0) == 0x4000, "DEG2ANGLE past a half turn back");
_Static_assert(RAD2ANGLE(M_PI) == -0x8000, "RAD2ANGLE of a half turn");
_Static_assert(RAD2ANGLE(1.5 * M_PI) == -0x4000, "RAD2ANGLE past a half turn");
#pragma GCC diagnostic pop

/* Written out: what -Werror=overflow checks */
const angle_t headers_c_angles[] = { DEG2ANGLE(270.0), DEG2ANGLE(540.0f), RAD2ANGLE(2.0 * M_PI), DEG2ANGLE(360) };
