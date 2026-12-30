/**
 *    Name:         malloc.h
 *    Description:  Janus's <malloc.h>: memalign, and the C library's allocator through <stdlib.h>; only what
 *                  Janus's libc defines (#334)
 *    Version:      0.1.2
 *    Created:      29-11-2026
 *    Modified:     30-12-2026 (0.1.2: errno ENOMEM, #1231),
 *                  18-12-2026 (0.1.1: examples under ### Example, which clangd's hover shows as a title, #867);
 *                  29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Where memalign is declared (#334). It is neither ISO C's nor POSIX's: newlib, picolibc and glibc declare it in
 *    <malloc.h>, and libjanus's own sources already include <malloc.h> for it (kernel/mm/memb.c,
 *    kernel/sys/dma-queue.c, scu/bus/b/vdp/vdp1_cmdt.c, common/c++-runtime.cxx, libc/stdlib/posix_memalign.c). An
 *    overlay of <stdlib.h> was the other way, and it is not taken: it would put a name that isn't C's in C's own
 *    header, and stand in front of the header every program includes, where libstdc++'s <stdlib.h> already
 *    \#include_next's picolibc's.
 *
 *    This one and not picolibc's, which the toolchain installs and which also declares memalign: picolibc's malloc
 *    family is left out of the toolchain (-Denable-malloc=false, #48), and its <malloc.h> declares nine functions no
 *    Janus link defines (mallinfo, malloc_stats, mallopt, malloc_usable_size, pvalloc, malloc_trim, cfree,
 *    __malloc_lock and __malloc_unlock) with struct mallinfo and mallopt's M_ options. A program that called one
 *    compiled and failed only at the link; with this header it fails at the compile, naming the function. It is
 *    installed in include/janus, where a program finds it first (-I), as Janus's sys/cdefs.h is; an install into
 *    the toolchain's own folder then leaves picolibc's include/malloc.h as it is.
 *
 *    aligned_alloc (C11 7.22.3.1) is declared by picolibc's <stdlib.h> under C11 (__ISO_C_VISIBLE >= 2011, which
 *    -std=c11 and -std=c++17 give), and libc/stdlib/aligned_alloc.c defines it (#334).
 */

#ifndef _LIB_MALLOC_H_
#define _LIB_MALLOC_H_

/// @file
/// @brief Declares memalign, the aligned allocator Janus's libc provides.
/// @details This header replaces picolibc's <malloc.h>, whose malloc family is disabled in the
/// toolchain.

#include <sys/cdefs.h>

/* malloc, calloc, realloc and free are C's, declared once in C's own header, which also gives size_t; free comes
 * before memalign, whose __malloc_like names it. */
#include <stdlib.h>

__BEGIN_DECLS

/* A block of __size bytes whose address is a multiple of __alignment, from malloc's heap (TLSF's tlsf_memalign,
 * through kernel/mm/internal.c); free gives it back, and NULL says no such block is free, with errno ENOMEM, as
 * malloc's, calloc's and realloc's NULLs do (#1231; a request of 0 bytes gives NULL and leaves errno). __alignment must be a
 * power of two: for any other value but 0 TLSF's align_up asserts (libjanus keeps its asserts in Release,
 * -DDEBUG), and with NDEBUG its arithmetic is wrong. aligned_alloc checks its alignment and gives NULL for one
 * that isn't a power of two. The attributes are picolibc's for its own memalign (__alloc_size(2): the block's
 * size). No __alloc_align(1): GCC would take the result as aligned to __alignment, which a value TLSF doesn't
 * take doesn't give. */
//? __alignment 0 (read in tlsf.c, not measured): align_ptr(p, 0) is 0, the gap that leaves is larger than any
//  block and isn't trimmed, so the block would come back as tlsf_malloc's, aligned only to ALIGN_SIZE (4).
/// @brief Allocates __size bytes whose address is a multiple of __alignment.
/// @details __alignment must be a power of two; any other value but 0 fails an assert in TLSF.
/// @param __alignment Alignment in bytes; must be a power of two.
/// @param __size Number of bytes to allocate.
/// @return Pointer to the allocated block, or NULL if no block of that size and alignment is free (errno ENOMEM).
///
/// ### Example
/// @code{.c}
/// void *p = memalign(16, 256);
/// if (p != NULL) {
///     free(p);
/// }
/// @endcode
void *memalign(size_t __alignment, size_t __size) __malloc_like __warn_unused_result __alloc_size(2) __nothrow;

__END_DECLS

#endif /* !_LIB_MALLOC_H_ */
