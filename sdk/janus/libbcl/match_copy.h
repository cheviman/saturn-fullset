/*
 *    Name:         match_copy.h
 *    Description:  The copy an LZ decompressor makes for a match, left to right as its format asks, by longwords
 *                  where the match lets it.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A match is len bytes from offset bytes back, where a byte copied can be the source of one that follows
 *    (offset < len), so memcpy() is not the one to make it. What a program gets is out[i] = out[i - offset], i from 0:
 *    the same bytes as a loop by bytes, and none written past out + len.
 *    - With an offset multiple of 4 the source has the destination's alignment, and a longword's source is written
 *      before it is read. In a game's data that is most of what a match copies: tiles, maps and sprites repeat at
 *      a line's or a cell's size.
 *    - A match longer than its offset repeats a pattern, which repeats too at 2 and at 4 times the offset: past
 *      the first copies, the rest is read from the pattern's start, a multiple of 4 back.
 *    - At 4 back every longword is the same one: it is read once and stored.
 *    The host tools build this too (satpack checks what it packs), so there is nothing of the SH-2 in it.
 */

#ifndef _LIBBCL_MATCH_COPY_H_
#define _LIBBCL_MATCH_COPY_H_

#include <stdint.h>

#ifdef _MSC_VER
#define MATCH_INLINE static __forceinline
typedef uint32_t match_long_t;
typedef uint16_t match_word_t;
#else
#define MATCH_INLINE static inline __attribute__((always_inline))
// The output is the program's, of any type.
typedef uint32_t __attribute__((may_alias)) match_long_t;
typedef uint16_t __attribute__((may_alias)) match_word_t;
#endif

// Under it a loop by bytes costs less than choosing.
#define MATCH_LONG_MIN 8
// What the longwords of a pattern have to copy, past its first copies, to be worth them.
#define MATCH_PATTERN_MIN 12

// A loop of n turns, n not 0, that moves a unit (b, w or l) of size bytes. GCC gives the byte's loop four instructions to
// form the source's address, 12 cycles a byte; this is 6.
#ifdef __sh__
#define MATCH_LOOP(type, unit, size, out, src, n)                              \
	do {                                                                   \
		uint32_t _value;                                               \
		                                                               \
		__asm__ volatile ("1:	mov." unit " @%[s]+, %[v]\n"            \
		                  "	dt %[c]\n"                              \
		                  "	mov." unit " %[v], @%[d]\n"             \
		                  "	bf/s 1b\n"                              \
		                  "	add #" size ", %[d]\n"                  \
		    : [d] "+r" (out), [s] "+r" (src), [c] "+r" (n), [v] "=&r" (_value) \
		    :                                                          \
		    : "t", "memory");                                          \
	} while (0)
#else
#define MATCH_LOOP(type, unit, size, out, src, n)                              \
	do {                                                                   \
		*(type *)(out) = *(const type *)(src);                         \
		(out) += sizeof(type);                                         \
		(src) += sizeof(type);                                         \
	} while (--(n) != 0)
#endif /* __sh__ */

// len bytes, one at a time: len is not 0.
MATCH_INLINE uint8_t *
match_bytes_copy(uint8_t *out, const uint8_t *src, uint32_t len)
{
	MATCH_LOOP(uint8_t, "b", "1", out, src, len);

	return out;
}

// len is MATCH_LONG_MIN or more.
MATCH_INLINE uint8_t *
match_long_copy(uint8_t *out, uint32_t offset, uint32_t len)
{
	const uint8_t *src = out - offset;
	uint32_t n;

	if ((offset & 3) != 0) {
		const uint32_t first = ((offset & 1) != 0) ? (offset * 3) : offset;

		if ((first + MATCH_PATTERN_MIN) <= len) {
			out = match_bytes_copy(out, src, first);
			offset += first;
			len -= first;
		} else if ((offset & 1) == 0) {
			if (((uintptr_t)out & 1) != 0) {
				*out++ = *src++;
				len--;
			}
			n = len >> 1;
			MATCH_LOOP(match_word_t, "w", "2", out, src, n);
			if ((len & 1) != 0) {
				*out++ = *src;
			}
			return out;
		} else {
			return match_bytes_copy(out, src, len);
		}
	}

	n = (uint32_t)(0 - (uintptr_t)out) & 3;
	if (n != 0) {
		len -= n;
		MATCH_LOOP(uint8_t, "b", "1", out, src, n);
	}

	n = len >> 2;
	if (offset == 4) {
		const uint32_t pattern = *(const match_long_t *)src;

		do {
			*(match_long_t *)out = pattern;
			out += 4;
		} while (--n != 0);
		src = out - 4;
	} else {
		MATCH_LOOP(match_long_t, "l", "4", out, src, n);
	}

	n = len & 3;
	if (n != 0) {
		MATCH_LOOP(uint8_t, "b", "1", out, src, n);
	}

	return out;
}

#endif /* !_LIBBCL_MATCH_COPY_H_ */
