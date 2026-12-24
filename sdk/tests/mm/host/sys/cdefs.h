/**
 *    Name:         cdefs.h
 *    Description:  The few of Janus's sys/cdefs.h macros that arena.c, memb.c and their headers use, for
 *                  building them on the PC (mm_test, and smpc_test for the SMPC parser): Janus's own
 *                  cdefs.h is written for GCC on the SH-2, and MSVC knows none of its attributes.
 *    Version:      0.2.5
 *    Created:      19-11-2026
 *    Modified:     24-12-2026 (0.2.5: __noinline, smpc_peripheral.c, #1001), 22-12-2026 (0.2.4: __weak, smpc_peripheral.c's config, #919), 16-12-2026 (0.2.3: macOS measured, as glibc; 0.2.2: a system header for GCC and clang,
 *                  so MinGW's -pedantic passes its #include_next, #606), 30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MM_TEST_SYS_CDEFS_H
#define MM_TEST_SYS_CDEFS_H

// This file stands first on the include path, so the host's own headers find it too: glibc's stdio.h
// and string.h need glibc's sys/cdefs.h (__THROW, __nonnull...), and without it they don't parse. Where
// the host has one (glibc, macOS), it comes first and only Janus's missing macros are added on top.
// MSVC has none.
// #include_next is a GCC extension, and -pedantic flags it wherever the program's own source is the first to
// include this file (#606, measured 16-12-2026: gcc 13.3 and clang 18 on Linux, sh2eb-elf gcc 14.3 and MinGW gcc
// 16.2 all flag a direct #include <sys/cdefs.h>). On glibc the tests' first #include <stdio.h> already brings this
// file in from glibc's own headers, and there none of them flags it, so the tests passed on Linux; MinGW's stdio.h
// doesn't include sys/cdefs.h, so there the first include is the test's and gcc stopped. The pragma makes this file
// a system header for GCC and clang, as the host's own sys/cdefs.h is, so the directive passes however it is
// reached; the tests' own sources keep -pedantic -Werror.
// macOS does as glibc (#606, measured 16-12-2026, Apple clang 14): mm_test and smpc_test built before the pragma
// too, so its stdio.h brings sys/cdefs.h in first; dram_cart_test stopped there only on its missing newline.
#if defined(__GNUC__)
#pragma GCC system_header
#endif
#if defined(__GNUC__) && defined(__has_include_next)
#if __has_include_next(<sys/cdefs.h>)
#include_next <sys/cdefs.h>
#endif
#endif

#ifndef __BEGIN_DECLS
#ifdef __cplusplus
#define __BEGIN_DECLS	extern "C" {
#define __END_DECLS	}
#else
#define __BEGIN_DECLS
#define __END_DECLS
#endif
#endif

#ifndef __CONCAT1
#define __CONCAT1(x, y)	x ## y
#endif
#ifndef __CONCAT
#define __CONCAT(x, y)	__CONCAT1(x, y)
#endif

// Attributes that change nothing the tests measure: memb_ref_t is one uint16_t, so packing it is a
// no-op, and mm_test builds its pools itself (MEMB, the only user of __aligned, is not used).
// smpc_test reads the parser's smpc_peripheral_t byte by byte, never through smpc/peripheral.h's packed
// and may_alias button structures, and its MEMB pool's alignment only matters to the SH-2.
#if defined(__GNUC__)
#ifndef __packed
#define __packed	__attribute__((__packed__))
#endif
#ifndef __aligned
#define __aligned(x)	__attribute__((__aligned__(x)))
#endif
#ifndef __may_alias
#define __may_alias	__attribute__((__may_alias__))
#endif
#ifndef __unused
#define __unused	__attribute__((__unused__))
#endif
// smpc_peripheral.c's storage config, which only a program's own replaces (#919); the test builds none.
#ifndef __weak
#define __weak		__attribute__((__weak__))
#endif
// smpc/smc.h's smpc_smc_sysres_call, which smpc_test never calls.
#ifndef __noreturn
#define __noreturn	__attribute__((__noreturn__))
#endif
// smpc_peripheral.c's step apart from the V-blank-in's common one (#1001).
#ifndef __noinline
#define __noinline	__attribute__((__noinline__))
#endif
// dbgio/dbgio.h's dbgio_printf, which plane_banks_test never calls (#345). macOS has its own.
#ifndef __printflike
#define __printflike(fmt, args)	__attribute__((__format__(__printf__, fmt, args)))
#endif
// Janus writes it after the declarator (memb.c's _block_index_wrap), where glibc's form, which starts
// with __inline, is a syntax error. glibc's C headers use it only in their _FORTIFY_SOURCE wrappers,
// which the test's CMakeLists.txt turns off.
#undef __always_inline
#define __always_inline	__attribute__((__always_inline__))
#else
#define __packed
#define __aligned(x)
#define __may_alias
#define __unused
#define __weak
#define __noreturn
#define __noinline
#define __printflike(fmt, args)
// Inlining is a hint the host compiler may take or not.
#define __always_inline
#endif

#endif
