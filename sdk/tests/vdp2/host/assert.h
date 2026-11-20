/**
 *    Name:         assert.h
 *    Description:  Stands in for the C library's assert.h in vdp2_test. Janus's VDP2 headers check their
 *                  structures' Saturn sizes with static_assert, and on the PC those sizes differ:
 *                  vdp2_vram_t and vdp2_cram_t are uintptr_t (8 bytes on a 64-bit PC, 4 on the SH-2),
 *                  and MSVC can't pack an enum to a byte (__packed after the closing brace). The test
 *                  reaches every field by name, never by its offset, so the size checks are left out.
 *    Version:      0.1.0
 *    Created:      20-11-2026
 *    Modified:     20-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP2_TEST_ASSERT_H
#define VDP2_TEST_ASSERT_H

// gamemath/int16.h names size_t and vdp2_scrn_bitmap.c names NULL without including <stddef.h>, and
// every VDP2 header includes this file before them. //? In the Saturn build something earlier on their
// include chain gives both; which one is not looked at here.
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define assert(e)	\
	((e) ? (void)0 : (fprintf(stderr, "%s:%d: assert failed: %s\n", __FILE__, __LINE__, #e), abort()))

// A declaration, so the ';' after each static_assert(...) at file scope still closes one.
#define static_assert(...)	extern int vdp2_test_static_assert_skipped

#endif
