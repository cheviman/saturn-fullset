/**
 *    Name:         malloc.h
 *    Description:  Stands in for the host's <malloc.h> when memb.c is built on the PC (mm_test). memb.c includes it
 *                  for memalign, as picolibc declares it there, and host/internal.h declares memalign already.
 *                  macOS has no <malloc.h> (its allocator header is <malloc/malloc.h>), so without this file the
 *                  test didn't build there (#29). Linux and Windows get the same empty header, so all three
 *                  build memb.c alike.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MM_TEST_MALLOC_H
#define MM_TEST_MALLOC_H

#endif
