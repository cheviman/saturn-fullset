/**
 *    Name:         internal.h
 *    Description:  Stands in for Janus's internal.h when memb.c and memb-internal.c are built on the PC
 *                  (sprite_vram_test): the allocator function types memb-internal.h's request carries, and
 *                  the __malloc, __free and __memalign that memb-internal.c names, which the test defines.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SPRITE_VRAM_TEST_INTERNAL_H
#define SPRITE_VRAM_TEST_INTERNAL_H

#include <stddef.h>

// As Janus's kernel/internal.h declares them.
typedef void *(*malloc_func_t)(size_t n);
typedef void *(*memalign_func_t)(size_t align, size_t n);
typedef void (*free_func_t)(void *p);

void *__malloc(size_t n);
void *__memalign(size_t align, size_t n);
void __free(void *p);
// Janus's libc declares it and the host's stdlib.h may not; memb_memb_alloc calls it.
void *memalign(size_t alignment, size_t size);

#endif
