/**
 *    Name:         memalign_test.h
 *    Description:  The cases of the memalign and aligned_alloc test (#334): which function, the alignment and the
 *                  size each asks for. main.c expands the list, and memalign.py reads it back from this file.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    One MEMALIGN_CASE per line, its alignment and size as plain numbers, so memalign.py can read them. What each
 *    must give is memalign.py's, from outside the program: a block at a multiple of its alignment in high work
 *    RAM when the alignment is a power of two (C11 6.2.8p4) and the RAM holds such a block; NULL otherwise
 *    (aligned_alloc.c: DR 460's rule).
 */

#ifndef MEMALIGN_TEST_H
#define MEMALIGN_TEST_H

// memalign takes only powers of two (malloc.h): its cases are all valid ones, up to 64 KB.
// aligned_alloc's: 1, a size that isn't a multiple of its alignment (C11 asked for one, DR 460 doesn't), a 32 KB
// block of 32 KB, three values that aren't alignments (0 and two that aren't powers of two), and 2^30, a power
// of two that no address in high work RAM (0x06000000-0x060FFFFF) is a multiple of.
#define MEMALIGN_CASES \
	MEMALIGN_CASE(memalign, 4, 13) \
	MEMALIGN_CASE(memalign, 16, 100) \
	MEMALIGN_CASE(memalign, 256, 1000) \
	MEMALIGN_CASE(memalign, 4096, 64) \
	MEMALIGN_CASE(memalign, 65536, 16) \
	MEMALIGN_CASE(aligned_alloc, 1, 7) \
	MEMALIGN_CASE(aligned_alloc, 8, 24) \
	MEMALIGN_CASE(aligned_alloc, 512, 512) \
	MEMALIGN_CASE(aligned_alloc, 2048, 100) \
	MEMALIGN_CASE(aligned_alloc, 32768, 32768) \
	MEMALIGN_CASE(aligned_alloc, 0, 16) \
	MEMALIGN_CASE(aligned_alloc, 3, 9) \
	MEMALIGN_CASE(aligned_alloc, 24, 48) \
	MEMALIGN_CASE(aligned_alloc, 1073741824, 16)

#endif /* !MEMALIGN_TEST_H */
