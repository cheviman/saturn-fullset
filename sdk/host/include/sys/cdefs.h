/**
 *    Name:         cdefs.h
 *    Description:  sys/cdefs.h for a build of a game's logic on the PC (#27): the PC's own, and the macros Janus's
 *                  headers take from Janus's sys/cdefs.h (libjanus/libc/libc/sys/cdefs.h) and from picolibc's
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef HOST_SYS_CDEFS_H
#define HOST_SYS_CDEFS_H

/* A system header, as Janus's: -pedantic would warn of #include_next. */
#pragma GCC system_header

/* glibc's and macOS's own headers read theirs; MinGW has none. */
#if !defined(_WIN32)
#include_next <sys/cdefs.h>
#endif

/* Janus's sys/cdefs.h includes it, and its headers take size_t and NULL from there. */
#include <stddef.h>

#ifndef __BEGIN_DECLS
#ifdef __cplusplus
#define __BEGIN_DECLS		extern "C" {
#define __END_DECLS		}
#else
#define __BEGIN_DECLS
#define __END_DECLS
#endif
#endif

/* Janus's says it beside `static inline`: the attribute alone, where glibc's and macOS's carry an inline of their
 * own. */
#undef __always_inline
#define __always_inline		__attribute__ ((__always_inline__))
#ifndef __noinline
#define __noinline		__attribute__ ((__noinline__))
#endif

#ifndef __aligned
#define __aligned(x)		__attribute__ ((__aligned__(x)))
#endif
#ifndef __packed
#define __packed		__attribute__ ((__packed__))
#endif
#ifndef __may_alias
#define __may_alias		__attribute__ ((__may_alias__))
#endif
#ifndef __printflike
#define __printflike(fmt_arg, first_vararg)	__attribute__ ((__format__(__printf__, fmt_arg, first_vararg)))
#endif

/* No SH-2 instruction is compiled here: each function that has them in Janus's headers has a C version for a compiler
 * that isn't the SH-2's (__sh__), so __declare_asm is left out and a new one without its C version stops the build. */
#ifndef __BEGIN_ASM
#define __BEGIN_ASM
#endif
#ifndef __END_ASM
#define __END_ASM
#endif
#ifndef __register
#define __register
#endif

#endif /* !HOST_SYS_CDEFS_H */
