/*-
 * Copyright (c) 1991, 1993
 * The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Berkeley Software Design, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/**
 *    Name:         cdefs.h
 *    Description:  Janus's sys/cdefs.h: picolibc's, and the macros of libyaul's that Janus's sources use
 *                  and picolibc's lacks or defines otherwise (#48), and the POSIX options Janus has (#565)
 *    Version:      0.4.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *                  13-12-2026 (0.2.0: _POSIX_MONOTONIC_CLOCK, #565)
 *                  13-12-2026 (0.3.0: __compiler_membar, #741)
 *                  29-12-2026 (0.4.0: a refusal's text goes with the asserts' words, #1149)
 *    Author:       Sebastian Toyos
 */

#ifndef _LIB_SYS_CDEFS_H_
#define _LIB_SYS_CDEFS_H_

/// @file
/// @brief Janus's sys/cdefs.h: picolibc's, and the macros of libyaul's that Janus's sources use
/// and picolibc's lacks or defines otherwise (#48)

/* A system header, as picolibc's is: -pedantic would warn of #include_next, a GCC extension, in every
 * file that includes this one */
#pragma GCC system_header

/* picolibc's, found after this folder in the include path */
#include_next <sys/cdefs.h>

/* The Monotonic Clock option (#565): clock_gettime and clock_getres take CLOCK_MONOTONIC, the FRT of the CPU that asks
 * (libc/sys/time.c, #498). POSIX.1-2017 gives the option's macro -1, 0 or 200809L (XBD <unistd.h>, "Constants for
 * Options and Option Groups"), and picolibc's time.h shows CLOCK_MONOTONIC only with it or to a GNU program; its
 * sys/features.h defines it for RTEMS alone. Here, because every header that reads it (time.h, sys/unistd.h through
 * sys/features.h) includes sys/cdefs.h first. _POSIX_TIMERS is not defined: the Timers option also promises
 * clock_settime, nanosleep and the timer_ functions, and Janus has none of them. */
#ifndef _POSIX_MONOTONIC_CLOCK
#define _POSIX_MONOTONIC_CLOCK 200809L
#endif /* !_POSIX_MONOTONIC_CLOCK */

/* libyaul's cdefs.h included it, and Janus's headers take size_t and NULL from there */
#include <stddef.h>

/* picolibc's __always_inline carries its own __inline, so Janus's `static inline void f(void)
 * __always_inline` would say inline twice, and its `static inline bool f(int16_t x) __always_inline;`,
 * after the declarator, doesn't compile. libyaul's is the attribute alone. picolibc's headers use theirs
 * only through __elidable_inline, which is `static __inline` under C99's inline (__GNUC_STDC_INLINE__),
 * as both C11 and C++ compile. */
#undef __always_inline
#define __always_inline __attribute__ ((__always_inline__))

#ifdef __cplusplus
#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS extern "C" {
#endif
#ifndef __END_DECLS
#define __END_DECLS   }
#endif
#else
#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS
#endif
#ifndef __END_DECLS
#define __END_DECLS
#endif
#endif /* __cplusplus */

#if !defined(__STDC_VERSION__) || (__STDC_VERSION__ >= 199901)
#ifndef __PRAGMA
#define __PRAGMA(x) _Pragma(#x)
#endif
#else
#ifndef __PRAGMA
#define __PRAGMA(x)
#endif
#endif

#ifndef __BEGIN_ASM
#define __BEGIN_ASM
#endif

#ifndef __END_ASM
#define __END_ASM
#endif

#ifndef __declare_asm
#define __declare_asm(...) __asm__ volatile (__VA_ARGS__)
#endif /* __declare_asm */

/* A compiler barrier, no instruction: GCC may not move a load or a store across it, keep a value read before it, or
 * drop a store before it as dead. For memory an interrupt handler reads, which the compiler never sees called: the
 * setters of the handlers' callbacks end with it (#741). The name is FreeBSD's sys/cdefs.h's. */
#ifndef __compiler_membar
#define __compiler_membar() __asm__ volatile ("" : : : "memory")
#endif /* !__compiler_membar */

/*
 * The identifier __func__ is implicitly declared by the translator as if,
 * immediately following the opening brace of each function definition, the
 * declaration:
 *
 *   static const char __func__[] = "function-name";
 *
 * appeared, where function-name is the name of the lexically-enclosing
 * function. This name is the unadorned name of the function. As an extension,
 * at file (or, in C++, namespace scope), __func__ evaluates to the empty
 * string.
 *
 * It is not a macro, so it is not defined here: a fallback behind #ifndef __func__ always defined it,
 * as a null pointer, and a failed assert in C never named its function (#76; libyaul PR 112). */
#ifndef __function_name
/* Use g++'s demangled names in C++ */
#if defined(__cplusplus) && defined(__GNUC__)
#define __function_name __PRETTY_FUNCTION__
/* C99 requires the use of __func__ */
#elif __STDC_VERSION__ >= 199901L
#define __function_name __func__
/* Failed to detect __func__ support */
#else
#define __function_name ((const char *)0)
#endif
#endif /* !__function_name */

#ifndef __hidden
#define __hidden            __attribute__ ((__visibility__ ("hidden")))
#endif

#ifndef __interrupt_handler
#define __interrupt_handler __attribute__ ((interrupt_handler))
#endif

#ifndef __may_alias
#define __may_alias         __attribute__ ((__may_alias__))
#endif

#ifndef __no_reorder
#define __no_reorder        __attribute__ ((no_reorder))
#endif

#ifndef __printflike
#define __printflike(fmt_arg, first_vararg) \
    __attribute__ ((__format__(__printf__, fmt_arg, first_vararg)))
#endif

/*
 * Prior to C++17 the register storage class specifier was deprecated; in C++17
 * it has been removed. */
#if (__cplusplus - 0) >= 201703L
#ifndef __register
#define __register
#endif
#else
#ifndef __register
#define __register register
#endif
#endif

/* A library's refusal that calls what assert calls with a text of its own. A program linked without the words of the
 * asserts (saturn_add_disc's ASSERTS, #1149) has it stop with none, as assert() does there: __ASSERT_QUIET is
 * picolibc's own switch, NDEBUG the standard's. Each keeps the line it is on, so the default build doesn't move.
 *
 * __janus_assert_fail: the refusal. It needs <assert.h> where it is used, as assert does.
 * __janus_assert_words: a statement that only makes its text. */
#if defined(NDEBUG) || defined(__ASSERT_QUIET)
#define __janus_assert_fail(func, why) ((void)(func), (void)(why), __assert_no_args())
#define __janus_assert_words(...)
#else
#define __janus_assert_fail(func, why) __assert_func(__FILE__, __LINE__, func, why)
#define __janus_assert_words(...)      __VA_ARGS__
#endif

#endif /* !_LIB_SYS_CDEFS_H_ */
