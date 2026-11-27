/**
 *    Name:         lwram_test.h
 *    Description:  The low work RAM allocator's test disc (#39): the blocks it asks for and where it leaves what it
 *                  saw of them. The one source for main.c and sdk/tests/lwram.py, which reads it.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef LWRAM_TEST_H
#define LWRAM_TEST_H

// The blocks, in this order, all from lwram_* (malloc's calls on the control disc):
//	nine from lwram_malloc, LWRAM_SIZE_0 to LWRAM_SIZE_8 bytes: odd sizes, a 4-byte one and 64 KB;
//	two from lwram_memalign, LWRAM_ALIGNED_SIZE_0 bytes at LWRAM_ALIGN_0 and LWRAM_ALIGNED_SIZE_1 at LWRAM_ALIGN_1;
//	one from lwram_realloc: LWRAM_REALLOC_FROM bytes from lwram_malloc, filled with its pattern, then resized to
//	LWRAM_REALLOC_TO bytes.
// Twelve blocks in all, numbered 0 to 11 in that order (the realloc'd one is 11, at its new address).
#define LWRAM_SIZE_0			1
#define LWRAM_SIZE_1			3
#define LWRAM_SIZE_2			4
#define LWRAM_SIZE_3			7
#define LWRAM_SIZE_4			100
#define LWRAM_SIZE_5			1000
#define LWRAM_SIZE_6			4096
#define LWRAM_SIZE_7			30000
#define LWRAM_SIZE_8			65536
#define LWRAM_ALIGN_0			16
#define LWRAM_ALIGNED_SIZE_0		200
#define LWRAM_ALIGN_1			4096
#define LWRAM_ALIGNED_SIZE_1		5000
#define LWRAM_REALLOC_FROM		64
#define LWRAM_REALLOC_TO		8192
#define LWRAM_MALLOC_BLOCKS		9
#define LWRAM_REALLOC_BLOCK		11
#define LWRAM_BLOCKS			12

// Each block's pattern: byte i of block k is LWRAM_PATTERN(k, i), the realloc'd block's whole LWRAM_REALLOC_TO
// bytes included (its first LWRAM_REALLOC_FROM are the ones written before the realloc).
#define LWRAM_PATTERN(k, i)		((uint8_t)(((k) * 37U + (i) * 11U + 5U) & 0xFFU))

// The fill: once the twelve are given back, 64 KB blocks are asked for until one is NULL or LWRAM_FILL_TRIES have
// been given, then all given back; twice. TLSF's pool over the whole MB holds exactly 15 (lwram.py works it out
// from tlsf.c).
#define LWRAM_FILL_SIZE			65536
#define LWRAM_FILL_TRIES		17

// The program waits this many frames between writing the patterns and reading them back, so the reads are of
// memory that has sat (#39's Done when).
#define LWRAM_WAIT_FRAMES		60

// The record, 32-bit words in VDP2 VRAM from LWRAM_RECORD_OFFSET, as tls's: VRAM the program's planes don't use,
// which the emulator dumps (framecheck.py's vdp2-vram.bin). Every address is the one the call gave, as it gave it.
//	LWRAM_W_PRESENT		lwram_heap_present(): 1 or 0 (always 1 on the control disc, which has no such call)
//	LWRAM_W_TLSF_SIZE	tlsf_size(), as the library compiled it
//	LWRAM_W_BLOCK		12 words: each block's address, 0 to 11
//	LWRAM_W_REALLOC_OLD	the realloc'd block's address before the realloc
//	LWRAM_W_REALLOC_KEPT	how many of its first LWRAM_REALLOC_FROM bytes differ from the pattern right after the
//				realloc, read through the cache-through partition
//	LWRAM_W_BAD		12 words: for each block, how many of its bytes differ from its pattern after the
//				LWRAM_WAIT_FRAMES frames, read through the cache-through partition (address | 0x20000000)
//	LWRAM_W_WALK_ENTRIES	mm_stats_walk's entries of type MM_STATS_TYPE_LWRAM, the twelve blocks still held
//	LWRAM_W_WALK_USED	those that are used
//	LWRAM_W_WALK_USED_BYTES	the used ones' sizes added up
//	LWRAM_W_WALK_FREE_BYTES	the free ones' sizes added up
//	LWRAM_W_WALK_FOUND	how many of the twelve blocks the walk lists as used at their address, with a size at
//				least the one asked for
//	LWRAM_W_FILL1_COUNT	the first fill: the blocks given before the first NULL
//	LWRAM_W_FILL1_IN	of those, how many are in low work RAM (LWRAM(0) to LWRAM(LWRAM_SIZE))
//	LWRAM_W_FILL2_COUNT	the second fill, the same
//	LWRAM_W_FILL2_IN
//	LWRAM_W_FILL2_SAME	how many of the second fill's blocks have the address the first fill's block of the
//				same number had
//	LWRAM_W_MALLOC		a malloc(LWRAM_SIZE_4) taken after the fills
//	LWRAM_W_NULLS		on the stack disc, how many of lwram_malloc(LWRAM_SIZE_4),
//				lwram_memalign(LWRAM_ALIGN_0, LWRAM_ALIGNED_SIZE_0), lwram_realloc(NULL, LWRAM_SIZE_4) and,
//				after lwram_free(NULL), lwram_malloc(LWRAM_SIZE_4) gave NULL: 4 of 4; 0 on the others
//	LWRAM_W_DONE		LWRAM_DONE, written last: a record without it is a program that never got there
#define LWRAM_RECORD_OFFSET		0x7F000
#define LWRAM_W_PRESENT			0
#define LWRAM_W_TLSF_SIZE		1
#define LWRAM_W_BLOCK			2
#define LWRAM_W_REALLOC_OLD		14
#define LWRAM_W_REALLOC_KEPT		15
#define LWRAM_W_BAD			16
#define LWRAM_W_WALK_ENTRIES		28
#define LWRAM_W_WALK_USED		29
#define LWRAM_W_WALK_USED_BYTES		30
#define LWRAM_W_WALK_FREE_BYTES		31
#define LWRAM_W_WALK_FOUND		32
#define LWRAM_W_FILL1_COUNT		33
#define LWRAM_W_FILL1_IN		34
#define LWRAM_W_FILL2_COUNT		35
#define LWRAM_W_FILL2_IN		36
#define LWRAM_W_FILL2_SAME		37
#define LWRAM_W_MALLOC			38
#define LWRAM_W_NULLS			39
#define LWRAM_W_DONE			40
#define LWRAM_RECORD_WORDS		41
#define LWRAM_DONE			0x4C57524DUL

// The discs (CMakeLists.txt, which reads the three values below from here): lwram, the test; lwram_control_malloc,
// the same program with LWRAM_CONTROL_MALLOC, where lwram_malloc, lwram_memalign, lwram_realloc and lwram_free are
// malloc's calls and lwram_heap_present is 1; lwram_below, the test with its master's stack at the top of low work
// RAM and LWRAM_BELOW_STACK_SIZE bytes, whose heap is the part below the stack's end (#218); lwram_stack, the
// program with LWRAM_STACK, its master's stack all of low work RAM (as the cJSON discs'), which only makes the four
// calls of LWRAM_W_NULLS and records PRESENT, NULLS and DONE.
#define LWRAM_STACK_TOP			0x00300000
#define LWRAM_STACK_SIZE		0x00100000
// 256 KB, a multiple of the stack guard's 256 bytes (#194), so the heap below it holds fewer 64 KB fill blocks than
// the whole MB's: a heap over the whole MB fails the fills.
#define LWRAM_BELOW_STACK_SIZE		0x00040000

#endif /* LWRAM_TEST_H */
