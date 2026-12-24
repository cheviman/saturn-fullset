/**
 *    Name:         tlsf_count.h
 *    Description:  The heaps' walks counted (#605): what tlsf_count.c keeps for walks.c.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef TLSF_COUNT_H
#define TLSF_COUNT_H

#include <stdint.h>

#include <mm/tlsf.h>

// Janus has four heaps (mm/mm_stats.h's mm_stats_type_t).
#define TLSF_COUNT_POOLS	4

typedef struct tlsf_count {
	tlsf_pool_t pool;
	uint32_t walks;
	// The walker's calls, one a block.
	uint32_t blocks;
} tlsf_count_t;

// The pools walked so far, in the order of their first walk; the ones after the last have pool NULL.
extern tlsf_count_t tlsf_counts[TLSF_COUNT_POOLS];

#endif /* !TLSF_COUNT_H */
