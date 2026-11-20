/**
 *    Name:         internal.h
 *    Description:  Stands in for Janus's internal.h when memb.c is built on the PC (mm_test): all memb.c
 *                  takes from it is memalign, which Janus's libc declares and the host's stdlib.h may not,
 *                  and the allocator function types memb-internal.h's request carries.
 *    Version:      0.1.0
 *    Created:      19-11-2026
 *    Modified:     19-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MM_TEST_INTERNAL_H
#define MM_TEST_INTERNAL_H

#include <stddef.h>

// As Janus's kernel/internal.h declares them: memb-internal.h's memb_request_t holds one of each.
typedef void *(*malloc_func_t)(size_t n);
typedef void *(*memalign_func_t)(size_t align, size_t n);
typedef void (*free_func_t)(void *p);

// mm_test.c defines it: memb_memb_alloc calls it, and the test never does.
void *memalign(size_t alignment, size_t size);

#endif
