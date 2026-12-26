/**
 *    Name:         dram_cart_heap_saroo.c
 *    Description:  The RAM cartridge's allocator with the SAROO's 8 MB in it (#1062), for a program that asks; see
 *                  mm/dram_cart_heap.h.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <dram-cart.h>
#include <saroo.h>

#include <mm/dram_cart_heap.h>

#include "dram_cart_heap-internal.h"

bool
dram_cart_heap_saroo_add(void)
{
	// Before looking for the SAROO, so a call that comes late stops on any console and not only beside one.
	assert(!__dram_cart_heap_made() || !"dram_cart_heap_saroo_add: the cartridge's heap is already made");

	if (__dram_cart_heap_made() || !saroo_ram_init()) {
		return false;
	}

	uint8_t * const more = saroo_ram_area_get();
	uint8_t * const cart = dram_cart_area_get();
	const size_t cart_size = dram_cart_size_get();

	// The 4 MB cartridge ends where the SAROO's RAM starts, so both are one range and a block may be larger than
	// either. A 1 MB one ends before it (dram-cart.h's map): the heap is the 8 MB alone.
	if ((cart_size != 0) && ((cart + cart_size) == more)) {
		__dram_cart_heap_make(cart, cart_size + saroo_ram_size_get());
	} else {
		__dram_cart_heap_make(more, saroo_ram_size_get());
	}

	return true;
}
