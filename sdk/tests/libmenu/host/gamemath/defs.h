// Name:         defs.h
// Description:  gamemath's min, max and clamp for menu_test on the PC: gamemath/defs.h is written for GCC on the SH-2.
// Version:      0.1.0
// Created:      29-12-2026
// Author:       Sebastian Toyos

#ifndef MENU_TEST_GAMEMATH_DEFS_H
#define MENU_TEST_GAMEMATH_DEFS_H

#define min(a, b)		(((a) < (b)) ? (a) : (b))
#define max(a, b)		(((a) > (b)) ? (a) : (b))
#define clamp(x, low, high)	min(max((x), (low)), (high))

#endif
