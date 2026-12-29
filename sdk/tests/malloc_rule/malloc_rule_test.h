/**
 *    Name:         malloc_rule_test.h
 *    Description:  What main.c leaves of the malloc rule's test (#1202) and malloc_rule.py reads: the record's words,
 *                  one for each name of MALLOC_RULE_WORDS, in VDP2 VRAM from MALLOC_RULE_RECORD_OFFSET.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef MALLOC_RULE_TEST_H
#define MALLOC_RULE_TEST_H

// VRAM no plane of the program uses.
#define MALLOC_RULE_RECORD_OFFSET	0x7F000
// The word done: written last.
#define MALLOC_RULE_DONE		0x4D52554CUL

// The words, in order. A fill's runs are the memories its blocks landed in, one after another: a nibble each, the
// first the highest used (MM_ZONE_HWRAM 1, MM_ZONE_LWRAM 2, the cartridge 3). *_same is 7 when the walks of the three
// heaps (bit 0 high work RAM, 1 low, 2 the cartridge) give what they gave before the first block.
#define MALLOC_RULE_WORDS(X) \
	X(cart_size) X(lwram_present) \
	X(before_init_memory) \
	X(at_4095) X(at_4096) X(at_65535) X(at_65536) X(at_200000) X(memalign_big) X(edges_same) \
	X(small_runs) X(small_count) X(small_bad) X(small_full) X(small_same) \
	X(middle_runs) X(middle_count) X(middle_bad) X(middle_full) X(middle_same) \
	X(big_runs) X(big_count) X(big_bad) X(big_full) X(big_same) \
	X(only_runs) X(only_count) X(only_bad) X(only_same) \
	X(calloc_memory) X(calloc_nonzero) \
	X(cross_path) X(cross_bad) X(cross_null) X(cross_zero) X(cross_same) \
	X(own_full_from) X(own_full_to) X(own_full_bad) X(own_full_same) \
	X(full_shrink_kept) X(full_grow_null) X(full_bad) X(full_same) \
	X(direct_bad) X(direct_same) \
	X(cached_address) X(cached_moved_to_freed) X(cached_stale) X(cached_bad) X(cached_same) \
	X(list_hwram) X(list_lwram) \
	X(done)

#endif
