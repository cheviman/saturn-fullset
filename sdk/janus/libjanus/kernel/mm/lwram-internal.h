/**
 *    Name:         lwram-internal.h
 *    Description:  What the PC link needs of low work RAM's heap (#1076)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _KERNEL_MM_LWRAM_INTERNAL_H_
#define _KERNEL_MM_LWRAM_INTERNAL_H_

#include <sys/cdefs.h>

#include <stdint.h>

// lwram_malloc's heap, once an allocation has made it; both 0 until then. Weak: a program that allocates nothing there
// links no heap for it, and its address is then NULL.
extern void __lwram_heap_range_get(uint32_t *start, uint32_t *end) __weak;

// The other way: where gdb's stub starts, at the end of low work RAM, or 0 with none (kernel/link/pc_link_gdb.c, #91). NULL
// in a program that doesn't start one.
extern uint32_t __lwram_top_taken_get(void) __weak;

#endif /* !_KERNEL_MM_LWRAM_INTERNAL_H_ */
