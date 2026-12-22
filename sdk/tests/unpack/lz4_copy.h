/*
 *    Name:         lz4_copy.h
 *    Description:  LZ4_memcpy for the SH-2: the copies of a constant 2 to 16 bytes LZ4's decoder is made of, by the
 *                  widest unit both addresses are aligned to. The reference decoder of main.c's measurement is built
 *                  with it.
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     22-12-2026 (0.2.0: the test's alone, libbcl's decoder is ours, #950)
 *    Author:       Sebastian Toyos
 *
 *    lz4/lz4.c takes LZ4_memcpy from outside (its -include, CMakeLists.txt), and counts on a memcpy of a constant size
 *    being a load and a store. The SH-2 has no unaligned access, so GCC calls memcpy for each, 34 bytes in three calls
 *    for the shortest token. What each option gave, in cycles a byte of output over 9 files of a game's data (native
 *    emulator, 21-12-2026, #942):
 *      as it was                                  18.7
 *      LZ4_FORCE_MEMORY_ACCESS=1                  18.7 (the decoder reads its 16 bits by bytes on a big-endian CPU)
 *      LZ4_FAST_DEC_LOOP=1                        17.0
 *      LZ4_memcpy a loop of the unit              17.0 (16.9 with LZ4_FAST_DEC_LOOP=1)
 *      LZ4_memcpy the units one after the other   15.6 (this file)
 */

#ifndef UNPACK_LZ4_COPY_H
#define UNPACK_LZ4_COPY_H

#include <stdint.h>
#include <string.h>

#include "match_copy.h"

#define LZ4_COPY_MAX 16

// The units of size bytes, size a constant: what isn't there is compiled out.
#define LZ4_COPY_UNITS(type, out, in, size)                                    \
	do {                                                                   \
		_Pragma("GCC unroll 8")                                        \
		for (uint32_t _i = 0; _i < ((size) / sizeof(type)); _i++) {    \
			((type *)(out))[_i] = ((const type *)(in))[_i];        \
		}                                                              \
	} while (0)

static inline __attribute__((always_inline)) void
lz4_copy(void *dst, const void *src, size_t size)
{
	const uintptr_t align = (uintptr_t)dst | (uintptr_t)src;

	if (!__builtin_constant_p(size) || size > LZ4_COPY_MAX || (size & 1) != 0) {
		(void)memcpy(dst, src, size);
	} else if ((size & 3) == 0 && (align & 3) == 0) {
		LZ4_COPY_UNITS(match_long_t, dst, src, size);
	} else if ((align & 1) == 0) {
		LZ4_COPY_UNITS(match_word_t, dst, src, size);
	} else {
		(void)match_bytes_copy(dst, src, size);
	}
}

#define LZ4_memcpy lz4_copy

#endif /* !UNPACK_LZ4_COPY_H */
