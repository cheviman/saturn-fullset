/**
 *    Name:         dram_cart_heap-internal.h
 *    Description:  What dram_cart_heap.c gives dram_cart_heap_saroo.c (#1062): the heap made over the area it is given.
 *                  Two files, so a program that never asks for the SAROO's RAM links nothing of it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _KERNEL_MM_DRAM_CART_HEAP_INTERNAL_H_
#define _KERNEL_MM_DRAM_CART_HEAP_INTERNAL_H_

#include <stdbool.h>
#include <stddef.h>

// Whether the heap is made: it is once, and stays as it was made.
extern bool __dram_cart_heap_made(void);

// Makes the heap over size bytes at area. Called once, with the heap not made.
extern void __dram_cart_heap_make(void *area, size_t size);

#endif /* !_KERNEL_MM_DRAM_CART_HEAP_INTERNAL_H_ */
