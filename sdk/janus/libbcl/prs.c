/* Archive of the original code from fuzziqer. No license was provided with the
 * released files, although fuzziqer stated using the source freely was fine as
 * long as he's credited for the compression and decompression code. */

/* Altered for saturn-fullset (#34): the copy's source was a uint32_t made from dst_ptr, which holds a pointer only
 * where pointers are 32 bits; it is a pointer now, so the host tool satpack can run this decoder too and check every
 * stream it writes.
 * And (Sebastian Toyos, 21-12-2026, #942): the loop is written again over the same format. A flag is a bit shifted
 * out into T, where it was a test and a shift; a match is copied by match_copy.h, by longwords where it can be. The
 * output is the same. */

#include <stdint.h>

#include "match_copy.h"

// The next flag, 0 or 1: the low bit of the byte in bits, which the stream gives the next of every 8. left counts from 9,
// so that it is 0 when a byte is needed.
#ifdef __sh__
#define FLAG_READ(flag, src, bits, left)                                       \
	__asm__ ("	dt %[l]\n"                                             \
	         "	bf 1f\n"                                               \
	         "	mov.b @%[s]+, %[b]\n"                                  \
	         "	mov #8, %[l]\n"                                        \
	         "1:	shlr %[b]\n"                                           \
	         "	movt %[f]\n"                                           \
	    : [f] "=r" (flag), [s] "+r" (src), [b] "+r" (bits), [l] "+r" (left) \
	    : "m" (*(const uint8_t (*)[])(src))                                \
	    : "t")
#else
#define FLAG_READ(flag, src, bits, left)                                       \
	do {                                                                   \
		if (--(left) == 0) {                                           \
			(bits) = *(src)++;                                     \
			(left) = 8;                                            \
		}                                                              \
		(flag) = (bits) & 1;                                           \
		(bits) >>= 1;                                                  \
	} while (0)
#endif /* __sh__ */

void
bcl_prs_decompress(void *in, void *out)
{
	const uint8_t *src = in;
	uint8_t *dst = out;
	uint32_t bits = *src++;
	uint32_t left = 9;

	while (1) {
		uint32_t flag;
		uint32_t offset;
		uint32_t len;

		// 1: a byte as it is.
		FLAG_READ(flag, src, bits, left);
		if (flag != 0) {
			*dst++ = *src++;
			continue;
		}

		FLAG_READ(flag, src, bits, left);
		if (flag != 0) {
			// 01: 13 bits of offset and 3 of length, or a byte of length after them. Two zeros end the stream.
			const uint32_t low = src[0];
			const uint32_t pair = low | ((uint32_t)src[1] << 8);

			src += 2;
			if (pair == 0) {
				return;
			}

			offset = 0x2000 - (pair >> 3);
			len = low & 7;
			if (len == 0) {
				len = (uint32_t)*src++ + 1;
			} else {
				len += 2;
			}
		} else {
			// 00: two flags of length, and a byte of offset.
			FLAG_READ(flag, src, bits, left);
			len = flag << 1;
			FLAG_READ(flag, src, bits, left);
			len += flag + 2;
			offset = 0x100 - (uint32_t)*src++;
		}

		if (len >= MATCH_LONG_MIN) {
			dst = match_long_copy(dst, offset, len);
		} else {
			dst = match_bytes_copy(dst, dst - offset, len);
		}
	}
}
