/**
 *    Name:         malloc_rule.h
 *    Description:  A rule of the program's for where malloc's blocks go (#1202): from what size on a block goes to
 *                  which memory, and in what order the memories are tried.
 *    Version:      0.1.1
 *    Created:      29-12-2026
 *    Modified:     30-12-2026 (0.1.1: errno ENOMEM, #1231), 29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_KERNEL_MM_MALLOC_RULE_H_
#define _JANUS_KERNEL_MM_MALLOC_RULE_H_

/// @file
/// @brief A rule for malloc, calloc, realloc and free over high work RAM, low work RAM and the RAM cartridge.

#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup MM_MALLOC_RULE malloc over several memories
/// @{

// Without a call to mm_malloc_rule_set, malloc is what it is: high work RAM's heap, and nothing of this file is linked.
// With it the program's link takes malloc, free and realloc from here (they replace the weak ones; calloc calls
// malloc), with low work RAM's heap (mm/lwram.h) and the cartridge's (mm/dram_cart_heap.h). Which memory a block is in
// matters to its speed (a line read from low work RAM or over the A-bus costs far more than one from high work RAM), so
// the rule is the program's and isn't guessed.
//
// memalign, posix_memalign and aligned_alloc don't follow the rule: their blocks are in high work RAM, which the SCU's
// DMA reaches and low work RAM it doesn't (#110). A buffer that a DMA reads or writes comes from memalign, or the rule
// keeps its size in high work RAM. free and realloc take a block of any of the three memories, whoever gave it:
// lwram_malloc's and dram_cart_malloc's too.
//
// A memory that isn't there is passed over: a cartridge dram_cart_init hasn't found (this doesn't call it), low work
// RAM when a stack there leaves no room (mm/lwram.h), high work RAM with no pool. The heaps of the memories the rule
// names are made by their first block, so a program that names low work RAM places nothing there by address. Like
// malloc's, the rule has no lock: one CPU calls it at a time.

/// @brief A memory of a rule. MM_ZONE_END ends a list shorter than MM_MALLOC_ZONES_MAX.
typedef enum mm_zone {
	/// @brief No memory: the list ends here.
	MM_ZONE_END,
	/// @brief High work RAM: malloc's own heap.
	MM_ZONE_HWRAM,
	/// @brief Low work RAM: lwram_malloc's heap.
	MM_ZONE_LWRAM,
	/// @brief The RAM cartridge, its blocks at the cache-through address, as dram_cart_malloc gives them: both CPUs
	/// and a DMA see the same memory and nothing is purged.
	MM_ZONE_DRAM_CART,
	/// @brief The RAM cartridge, its blocks at the cached address: reads come from the SH-2's cache, so what the other
	/// CPU or a DMA wrote is seen after a purge, as in high work RAM. A block realloc gives back is purged here.
	MM_ZONE_DRAM_CART_CACHED
} mm_zone_t;

/// @brief The memories a rule's list holds: one of each.
#define MM_MALLOC_ZONES_MAX		3

/// @brief The sizes a program can tell apart.
#define MM_MALLOC_RULES_MAX		4

/// @brief From @p from bytes on, a block is asked of each memory of @p zones in turn.
typedef struct mm_malloc_rule {
	/// @brief The smallest block this rule is for.
	size_t from;
	/// @brief The memories to try, in order (mm_zone_t); MM_ZONE_END ends the list early.
	uint8_t zones[MM_MALLOC_ZONES_MAX];
} mm_malloc_rule_t;

/// @brief Sets the rule malloc, calloc and realloc follow from now on; blocks already given stay where they are.
/// @details A block of n bytes follows the rule with the largest @c from that is not over n. A size no rule covers is
/// high work RAM's alone, and a memory a list leaves out isn't tried for that size: NULL when the listed ones are full.
/// realloc keeps a block in its memory while that is the first of the new size's list with room, and else moves it, its
/// bytes kept; when every listed memory is full a block that doesn't grow is resized where it is. The rules are copied.
/// errno is ENOMEM after a NULL; a call that found room in a memory after a full one may leave it ENOMEM too.
/// @param rules The rules, in any order; no two with the same @c from.
/// @param count How many, up to MM_MALLOC_RULES_MAX; 0 leaves every size to high work RAM.
///
/// ### Example
/// @code{.c}
/// static const mm_malloc_rule_t rules[] = {
/// 	{ 0, { MM_ZONE_HWRAM, MM_ZONE_LWRAM, MM_ZONE_DRAM_CART } },
/// 	{ 4096, { MM_ZONE_LWRAM, MM_ZONE_HWRAM, MM_ZONE_DRAM_CART } },
/// };
///
/// dram_cart_init();
/// mm_malloc_rule_set(rules, 2);
/// @endcode
extern void mm_malloc_rule_set(const mm_malloc_rule_t *rules, uint32_t count);

/// @}

__END_DECLS

#endif /* _JANUS_KERNEL_MM_MALLOC_RULE_H_ */
