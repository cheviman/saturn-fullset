/**
 *    Name:         calloc.c
 *    Description:  calloc over Janus's malloc: picolibc's malloc family is left out of the toolchain (#48)
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/cdefs.h>

/* picolibc's malloc family is left out (-Denable-malloc=false, #48), so its calloc went with it, and
 * picolibc's own functions call calloc. __used: malloc.c says why. no-optimize-strlen: that pass turns a
 * malloc followed by a memset of zeroes of its size into a call to calloc, and this calloc compiled to a
 * jump to itself (measured, GCC 14.3 at -O2) */
void * __weak __used __attribute__ ((__optimize__ ("no-optimize-strlen")))
calloc(size_t nmemb, size_t size)
{
	size_t n;

	if (__builtin_mul_overflow(nmemb, size, &n)) {
		errno = ENOMEM;

		return NULL;
	}

	void * const p = malloc(n);

	if (p != NULL) {
		(void)memset(p, 0x00, n);
	}

	return p;
}
