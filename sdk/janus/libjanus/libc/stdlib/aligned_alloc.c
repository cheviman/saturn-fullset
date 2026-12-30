/**
 *    Name:         aligned_alloc.c
 *    Description:  C11's aligned_alloc over Janus's memalign: picolibc's malloc family is left out of the toolchain
 *                  (#48), and nothing defined it (#334)
 *    Version:      0.1.1
 *    Created:      29-11-2026
 *    Modified:     30-12-2026 (0.1.1: its comment, #1231), 29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <malloc.h>
#include <stdlib.h>
#include <sys/cdefs.h>

/* picolibc's <stdlib.h> declares aligned_alloc under C11, but picolibc's malloc family is left out
 * (-Denable-malloc=false, #48), aligned_alloc with it, and no library defined it: a call compiled and failed at
 * the link (#334).
 *
 * C11's rules for the two arguments (7.22.3.1p2): alignment shall be a valid alignment the implementation
 * supports, and size an integral multiple of alignment; a "shall" outside a constraint, broken, is undefined
 * behaviour (4p2). DR 460 corrected that text, and C17 took the correction in: the multiple is gone, and an
 * alignment the implementation doesn't support makes the call fail with a null pointer. The two disagree and DR
 * 460 is chosen: it is the committee's correction of C11 itself, the standard the SDK compiles (-std=c11), and
 * memalign serves any size (TLSF rounds it up to its own granule). A valid alignment is a power of two (6.2.8p4),
 * so 0 isn't one; Janus supports every power of two, and memalign's NULL says the heap has no such block, with
 * errno ENOMEM (#1231). C names no errno for a bad alignment, and that one leaves errno as it was. __used: malloc.c
 * says why, and aligned_alloc is one of GCC's builtins too. */
void * __weak __used
aligned_alloc(size_t alignment, size_t size)
{
	if ((alignment == 0) || ((alignment & (alignment - 1)) != 0)) {
		return NULL;
	}

	return memalign(alignment, size);
}
