/**
 *    Name:         bcl_lz4_pack.c
 *    Description:  bcl_lz4_compress: memory into an LZ4 block (lz4_Block_format.md, no frame), on the console (#1259).
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A greedy search with one table of places, as the format's fast compressors do. It is ours and not LZ4 1.10.0's
 *    LZ4_compress_fast(), because that one hashes the bytes in the machine's own order, and 5 of them where a register
 *    has 64 bits: the console and a PC would give different blocks for the same data.
 */

#include <stddef.h>
#include <string.h>

#include "bcl.h"

// lz4_Block_format.md: the shortest match, the lengths a token holds, and the two rules of a block's end.
#define LZ4_MINMATCH		4
#define LZ4_RUN_MASK		15
#define LZ4_RUN_MORE		255
#define LZ4_LAST_LITERALS	5
#define LZ4_MATCH_END_MARGIN	12
#define LZ4_OFFSET_MASK		0xFFFFU

#define PLACES_BITS		12
typedef char _work_size_check[((sizeof(uint16_t) << PLACES_BITS) == BCL_LZ4_COMPRESS_WORK_SIZE) ? 1 : -1];
// 2^32 over the golden ratio.
#define HASH			0x9E3779B1U
// After this many places with no match, a power of two, the search goes a byte more at a time.
#define SKIP_BITS		5

#define PLACE_GET(places, four) (&(places)[((four) * HASH) >> (32 - PLACES_BITS)])

static uint32_t
_four_get(const uint8_t *from)
{
	return ((uint32_t)from[0] << 24) | ((uint32_t)from[1] << 16) | ((uint32_t)from[2] << 8) | from[3];
}

// The bytes a length takes after its token.
static uint32_t
_length_bytes(uint32_t length)
{
	return (length < LZ4_RUN_MASK) ? 0 : (((length - LZ4_RUN_MASK) / LZ4_RUN_MORE) + 1);
}

static uint8_t *
_length_put(uint8_t *op, uint32_t length)
{
	if (length >= LZ4_RUN_MASK) {
		length -= LZ4_RUN_MASK;
		while (length >= LZ4_RUN_MORE) {
			*op++ = LZ4_RUN_MORE;
			length -= LZ4_RUN_MORE;
		}
		*op++ = (uint8_t)length;
	}
	return op;
}

// A sequence: count literals and, unless length is 0, a match. NULL when it doesn't fit.
static uint8_t *
_sequence_put(uint8_t *op, const uint8_t *oend, const uint8_t *literals, uint32_t count, uint32_t offset, uint32_t length)
{
	const uint32_t rest = (length != 0) ? (length - LZ4_MINMATCH) : 0;
	const uint32_t bytes = 1 + _length_bytes(count) + count + ((length != 0) ? (2 + _length_bytes(rest)) : 0);

	if (bytes > (uint32_t)(oend - op)) {
		return NULL;
	}
	*op++ = (uint8_t)((((count < LZ4_RUN_MASK) ? count : LZ4_RUN_MASK) << 4) |
	    ((rest < LZ4_RUN_MASK) ? rest : LZ4_RUN_MASK));
	op = _length_put(op, count);
	(void)memcpy(op, literals, count);
	op += count;
	if (length != 0) {
		*op++ = (uint8_t)offset;
		*op++ = (uint8_t)(offset >> 8);
		op = _length_put(op, rest);
	}
	return op;
}

int32_t
bcl_lz4_compress(const void *in, void *out, uint32_t in_size, uint32_t out_size, void *work)
{
	const uint8_t * const from = in;
	uint16_t * const places = work;
	uint8_t *op = out;
	const uint8_t * const oend = op + out_size;
	uint32_t literals = 0;

	if ((in == NULL && in_size != 0) || out == NULL || work == NULL || in_size > INT32_MAX || out_size > INT32_MAX) {
		return -1;
	}

	if (in_size > LZ4_MATCH_END_MARGIN) {
		// A match starts before the first and ends by the second.
		const uint32_t start_limit = in_size - LZ4_MATCH_END_MARGIN;
		const uint32_t end_limit = in_size - LZ4_LAST_LITERALS;
		uint32_t at = 0;
		uint32_t misses = 0;

		(void)memset(places, 0, BCL_LZ4_COMPRESS_WORK_SIZE);
		while (at <= start_limit) {
			const uint32_t four = _four_get(&from[at]);
			uint16_t * const place = PLACE_GET(places, four);
			// The lower 16 bits of a place say how far back it is: 0 is 64 KB, or this very one, and is no match.
			uint32_t offset = (at - *place) & LZ4_OFFSET_MASK;

			*place = (uint16_t)at;
			if (offset == 0 || offset > at || _four_get(&from[at - offset]) != four) {
				at += 1 + (misses >> SKIP_BITS);
				misses++;
				continue;
			}

			uint32_t length = LZ4_MINMATCH;

			while ((at + length) < end_limit && from[at + length] == from[at + length - offset]) {
				length++;
			}
			while (at > literals && at > offset && from[at - 1] == from[at - 1 - offset]) {
				at--;
				length++;
			}
			op = _sequence_put(op, oend, &from[literals], at - literals, offset, length);
			if (op == NULL) {
				return -1;
			}
			at += length;
			literals = at;
			misses = 0;
			// A place inside the match, for what looks like its end.
			*PLACE_GET(places, _four_get(&from[at - 2])) = (uint16_t)(at - 2);
		}
	}

	op = _sequence_put(op, oend, &from[literals], in_size - literals, 0, 0);
	return (op == NULL) ? -1 : (int32_t)(op - (uint8_t *)out);
}
