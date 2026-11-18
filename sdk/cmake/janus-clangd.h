/**
 *    Name:         janus-clangd.h
 *    Description:  What clangd needs to parse Janus's C as the sh2eb-elf GCC compiles it: the macros where
 *                  its stand-in target, i386 with a 64-bit long double, differs from GCC's SH-2.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

// clangd parses, it never compiles: LLVM has no SuperH target, so a project's .clangd gives it
// --target=i386-unknown-elf -mlong-double-64 and includes this file first. The measurement behind both
// (docs/decisions.md, #32), against sh2eb-elf-gcc 14.3.0 with janus.specs: of the 32-bit clang targets,
// only i386 aligns long long and double to 4 as the SH-2 does, so it alone gives every struct its real
// size; with -mlong-double-64 every basic type has GCC's size and alignment. What is left is below: the
// byte order, the <stdint.h> types GCC makes long, and the SH-2's own macros. Never included by a build.

#ifndef JANUS_CLANGD_H
#define JANUS_CLANGD_H

#if defined(__clang__)

// The SH-2 is big-endian (-mb).
#undef __BYTE_ORDER__
#define __BYTE_ORDER__ __ORDER_BIG_ENDIAN__
#undef __FLOAT_WORD_ORDER__
#define __FLOAT_WORD_ORDER__ __ORDER_BIG_ENDIAN__
#undef __BIGGEST_ALIGNMENT__
#define __BIGGEST_ALIGNMENT__ 4

// GCC's SH makes the 32-bit types long, not int: int32_t is long, and so are their constants.
#undef __INT32_TYPE__
#define __INT32_TYPE__ long int
#undef __UINT32_TYPE__
#define __UINT32_TYPE__ long unsigned int
#undef __INT_LEAST32_TYPE__
#define __INT_LEAST32_TYPE__ long int
#undef __UINT_LEAST32_TYPE__
#define __UINT_LEAST32_TYPE__ long unsigned int
#undef __INT32_C_SUFFIX__
#define __INT32_C_SUFFIX__ L
#undef __UINT32_C_SUFFIX__
#define __UINT32_C_SUFFIX__ UL

// The fast 8- and 16-bit types are int on the SH-2: it has no narrower arithmetic.
#undef __INT_FAST8_TYPE__
#define __INT_FAST8_TYPE__ int
#undef __INT_FAST8_MAX__
#define __INT_FAST8_MAX__ 0x7fffffff
#undef __INT_FAST8_WIDTH__
#define __INT_FAST8_WIDTH__ 32
#undef __UINT_FAST8_TYPE__
#define __UINT_FAST8_TYPE__ unsigned int
#undef __UINT_FAST8_MAX__
#define __UINT_FAST8_MAX__ 0xffffffffU
#undef __INT_FAST16_TYPE__
#define __INT_FAST16_TYPE__ int
#undef __INT_FAST16_MAX__
#define __INT_FAST16_MAX__ 0x7fffffff
#undef __INT_FAST16_WIDTH__
#define __INT_FAST16_WIDTH__ 32
#undef __UINT_FAST16_TYPE__
#define __UINT_FAST16_TYPE__ unsigned int
#undef __UINT_FAST16_MAX__
#define __UINT_FAST16_MAX__ 0xffffffffU

// clang's own <stdint.h> makes each fast type its least type (int_fast8_t is int8_t) and never reads
// __INT_FAST*_TYPE__ (lib/clang/23/include/stdint.h:261-281), so the macros above can't reach the
// typedefs: once its typedefs are in, the fast types are named over with GCC's, as macros. Janus's own
// code uses none of them; a program may.
#include <stdint.h>
#define int_fast8_t int
#define uint_fast8_t unsigned int
#define int_fast16_t int
#define uint_fast16_t unsigned int
#undef INT_FAST8_MIN
#define INT_FAST8_MIN (-__INT_FAST8_MAX__ - 1)
#undef INT_FAST8_MAX
#define INT_FAST8_MAX __INT_FAST8_MAX__
#undef UINT_FAST8_MAX
#define UINT_FAST8_MAX __UINT_FAST8_MAX__
#undef INT_FAST8_WIDTH
#define INT_FAST8_WIDTH __INT_FAST8_WIDTH__
#undef UINT_FAST8_WIDTH
#define UINT_FAST8_WIDTH __INT_FAST8_WIDTH__
#undef INT_FAST16_MIN
#define INT_FAST16_MIN (-__INT_FAST16_MAX__ - 1)
#undef INT_FAST16_MAX
#define INT_FAST16_MAX __INT_FAST16_MAX__
#undef UINT_FAST16_MAX
#define UINT_FAST16_MAX __UINT_FAST16_MAX__
#undef INT_FAST16_WIDTH
#define INT_FAST16_WIDTH __INT_FAST16_WIDTH__
#undef UINT_FAST16_WIDTH
#define UINT_FAST16_WIDTH __INT_FAST16_WIDTH__

#undef __WINT_TYPE__
#define __WINT_TYPE__ unsigned int
#undef __WINT_MAX__
#define __WINT_MAX__ 0xffffffffU
#undef __WINT_MIN__
#define __WINT_MIN__ 0U

//? wchar_t and char32_t are long on GCC's SH and stay int here: clang gives L"" and U"" literals its own
//? int type, and a wchar_t of another type would make every wide string a pointer mismatch. Same size.

// The SH-2's own macros (-m2 -mb), and none of i386's.
#define __sh__ 1
#define __sh2__ 1
#define __SH2__ 1
#define __BIG_ENDIAN__ 1
#define __SH_ATOMIC_MODEL_NONE__ 1
#undef __i386
#undef __i386__
#undef __i686
#undef __i686__
#undef __ILP32__
#undef __code_model_small__
#undef __tune_i686__
#undef __tune_pentiumpro__

#endif // __clang__

#endif // JANUS_CLANGD_H
