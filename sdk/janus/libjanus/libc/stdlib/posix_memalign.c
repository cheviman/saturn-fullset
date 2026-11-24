/**
 *    Name:         posix_memalign.c
 *    Description:  posix_memalign over Janus's memalign: picolibc's malloc family is left out of the toolchain (#48)
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <malloc.h>
#include <stdlib.h>
#include <sys/cdefs.h>

/* picolibc's malloc family is left out (-Denable-malloc=false, #48), its posix_memalign with it. POSIX's
 * rule for the alignment: a power of two (0 is not one) and a multiple of sizeof(void *). */
int __weak __used
posix_memalign(void **memptr, size_t alignment, size_t size)
{
	if ((alignment == 0) || ((alignment & (alignment - 1)) != 0) || ((alignment % sizeof(void *)) != 0)) {
		return EINVAL;
	}

	void * const p = memalign(alignment, size);

	if (p == NULL) {
		return ENOMEM;
	}

	*memptr = p;

	return 0;
}
