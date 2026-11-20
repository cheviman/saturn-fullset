/**
 *    Name:         fix16.h
 *    Description:  Stands in for Janus's gamemath/fix16.h in vdp2_test: the VDP2 headers name fix16_t (the
 *                  scroll and reduction registers' arguments, vdp2_ioregs_t's sc0/zm0 views) and
 *                  FIX16(), and the real header's functions are SH-2 assembly (dmuls.l, MACL) the PC
 *                  can't build. The type and the macro are Janus's own.
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_GAMEMATH_FIX16_H
#define VDP2_TEST_GAMEMATH_FIX16_H

#include <stdint.h>

// 16.16 fixed point, as gamemath/fix16.h defines it for C.
typedef int32_t fix16_t;

// gamemath/fix16.h's conversion of a constant; scrn_funcs.h's reduction limits use it.
#define FIX16(x)	((fix16_t)(((x) >= 0) ? ((x) * 65536.0f + 0.5f) : ((x) * 65536.0f - 0.5f)))

#endif
