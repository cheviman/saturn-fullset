/**
 *    Name:         malloc_rule.c
 *    Description:  malloc, free and realloc by the program's rule (#1202, mm/malloc_rule.h), in place of the weak ones
 *                  of malloc.c, free.c and realloc.c.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     30-12-2026 (0.1.1: errno ENOMEM when no memory gives the block, #1231), 29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <sys/cdefs.h>

#include <cpu/cache.h>
#include <scu/map.h>

#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <mm/malloc_rule.h>
#include <mm/tlsf.h>

// A31-A29, the partition (SH7604 hardware manual, table 8.2, p. 216): masked off, an address is the same memory in any.
#define RULE_PARTITION_MASK		0xE0000000UL

// Here and not in a header of the heap's: high work RAM's calls are kernel/mm/internal.c's.
extern void *__user_malloc(size_t n);
extern void *__user_realloc(void *old, size_t n);
extern void __user_free(void *addr);

// This object is linked only for a program that calls mm_malloc_rule_set: nothing else of it is referenced, and
// build-files.mk lists it after malloc.c, free.c and realloc.c, so the archive's index answers a plain malloc, free or
// realloc with those, never with these.
static mm_malloc_rule_t _rules[MM_MALLOC_RULES_MAX];
static uint32_t _rule_count;

// What a size no rule covers gets: malloc as it is without one.
static const uint8_t _default_zones[MM_MALLOC_ZONES_MAX] = { MM_ZONE_HWRAM };

static const uint8_t *
_zones_of(size_t n)
{
	const mm_malloc_rule_t *found = NULL;

	for (uint32_t i = 0; i < _rule_count; i++) {
		if ((_rules[i].from <= n) && ((found == NULL) || (_rules[i].from > found->from))) {
			found = &_rules[i];
		}
	}

	return (found != NULL) ? found->zones : _default_zones;
}

// The memory an address is in. The three are apart in the map: low work RAM at 00200000, the cartridge in the A-bus
// from 02000000, high work RAM from 06000000 (scu/map.h).
static mm_zone_t
_memory_of(const void *block)
{
	const uintptr_t address = (uintptr_t)block & ~RULE_PARTITION_MASK;

	if (address >= HWRAM(0)) {
		return MM_ZONE_HWRAM;
	}

	return (address >= (CS0(0) & ~RULE_PARTITION_MASK)) ? MM_ZONE_DRAM_CART : MM_ZONE_LWRAM;
}

// The cartridge's heap knows its blocks by their cache-through address.
static void *
_cart_uncached(const void *block)
{
	return (void *)((uintptr_t)block | CPU_CACHE_THROUGH);
}

static void *
_cart_cached(void *block)
{
	return (block != NULL) ? (void *)((uintptr_t)block & ~CPU_CACHE_THROUGH) : NULL;
}

static void *
_zone_malloc(mm_zone_t zone, size_t n)
{
	switch (zone) {
	case MM_ZONE_HWRAM:
		return __user_malloc(n);
	case MM_ZONE_LWRAM:
		return lwram_malloc(n);
	case MM_ZONE_DRAM_CART:
		return dram_cart_malloc(n);
	case MM_ZONE_DRAM_CART_CACHED:
		return _cart_cached(dram_cart_malloc(n));
	default:
		return NULL;
	}
}

// The block resized in its own memory; zone says at which of the cartridge's two addresses it is given back.
static void *
_zone_realloc(mm_zone_t zone, void *old, size_t n)
{
	switch (zone) {
	case MM_ZONE_HWRAM:
		return __user_realloc(old, n);
	case MM_ZONE_LWRAM:
		return lwram_realloc(old, n);
	case MM_ZONE_DRAM_CART:
		return dram_cart_realloc(_cart_uncached(old), n);
	case MM_ZONE_DRAM_CART_CACHED: {
		void * const block = _cart_cached(dram_cart_realloc(_cart_uncached(old), n));

		// The heap copies a block it moves through the cache-through addresses, and this CPU's cache may still hold
		// what was at the new place (write-through, SH7604 hardware manual, p. 219): its lines are purged.
		if (block != NULL) {
			cpu_cache_area_purge(block, n);
		}

		return block;
	}
	default:
		return NULL;
	}
}

void
mm_malloc_rule_set(const mm_malloc_rule_t *rules, uint32_t count)
{
	assert(count <= MM_MALLOC_RULES_MAX);
	assert((rules != NULL) || (count == 0));

	_rule_count = (count < MM_MALLOC_RULES_MAX) ? count : MM_MALLOC_RULES_MAX;

	for (uint32_t i = 0; i < _rule_count; i++) {
		_rules[i] = rules[i];
	}
}

// __used: malloc.c says why.
void * __used
malloc(size_t n)
{
	const uint8_t * const zones = _zones_of(n);

	for (uint32_t i = 0; (i < MM_MALLOC_ZONES_MAX) && (zones[i] != MM_ZONE_END); i++) {
		void * const block = _zone_malloc((mm_zone_t)zones[i], n);

		if (block != NULL) {
			return block;
		}
	}

	// A list that ends before any memory has no heap to say ENOMEM (#1231).
	return tlsf_no_memory(n);
}

void __used
free(void *addr)
{
	// Before asking whose it is: lwram_free makes low work RAM's heap even for NULL.
	if (addr == NULL) {
		return;
	}

	switch (_memory_of(addr)) {
	case MM_ZONE_LWRAM:
		lwram_free(addr);
		break;
	case MM_ZONE_DRAM_CART:
		dram_cart_free(_cart_uncached(addr));
		break;
	default:
		__user_free(addr);
		break;
	}
}

void * __used
realloc(void *old, size_t n)
{
	if (old == NULL) {
		return malloc(n);
	}

	if (n == 0) {
		free(old);

		return NULL;
	}

	const mm_zone_t memory = _memory_of(old);
	// A cartridge's block is read through the cache-through address: always what is in the memory.
	void * const bytes = (memory == MM_ZONE_DRAM_CART) ? _cart_uncached(old) : old;
	// TLSF's block, at least the size the program asked for.
	const size_t held = tlsf_block_size(bytes);
	const uint8_t * const zones = _zones_of(n);
	mm_zone_t stay = memory;

	for (uint32_t i = 0; (i < MM_MALLOC_ZONES_MAX) && (zones[i] != MM_ZONE_END); i++) {
		const mm_zone_t zone = (mm_zone_t)zones[i];
		const mm_zone_t to = (zone == MM_ZONE_DRAM_CART_CACHED) ? MM_ZONE_DRAM_CART : zone;

		if (to == memory) {
			stay = zone;

			void * const block = _zone_realloc(zone, old, n);

			if (block != NULL) {
				return block;
			}
		} else {
			void * const block = _zone_malloc(zone, n);

			if (block != NULL) {
				(void)memcpy(block, bytes, (held < n) ? held : n);
				free(old);

				return block;
			}
		}
	}

	// Every listed memory is full, or the block's own isn't listed: one that doesn't grow still fits where it is.
	return (n <= held) ? _zone_realloc(stay, old, n) : tlsf_no_memory(n);
}
