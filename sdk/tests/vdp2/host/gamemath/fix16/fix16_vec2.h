/**
 *    Name:         fix16_vec2.h
 *    Description:  Stands in for Janus's gamemath/fix16/fix16_vec2.h in vdp2_test: vdp2/map.h and
 *                  vdp2/scrn_funcs.h only name fix16_vec2_t, and the real header's functions are SH-2
 *                  assembly (clrmac, mac.l). The structure is Janus's own.
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_GAMEMATH_FIX16_VEC2_H
#define VDP2_TEST_GAMEMATH_FIX16_VEC2_H

#include <gamemath/fix16.h>

typedef struct fix16_vec2 {
	fix16_t x;
	fix16_t y;
} fix16_vec2_t;

#endif
