/**
 *    Name:         bcl_lz4.c
 *    Description:  bcl_lz4_decompress: an LZ4 block (lz4_Block_format.md, no frame) into memory, with a decoder of ours
 *                  (#950) whose copies are match_copy.h's; and bcl_lz4_decompress_service, the same with a call every
 *                  few kilobytes (#34).
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     22-12-2026 (0.3.0: a decoder of ours in place of LZ4's, #950); 21-12-2026 (0.2.0:
 *                  bcl_lz4_decompress_service, for fs_load(), #34)
 *    Author:       Sebastian Toyos
 *
 *    What a block gives is what LZ4 1.10.0's LZ4_decompress_safe() gives (lz4/lz4.c, built as for the SH-2, without
 *    its fast loop), the blocks it takes and the ones it refuses: the same bytes and the same count, or -1 where it
 *    returns a negative value. It reads no byte past in_size and writes none past out_size, so a damaged file gives
 *    -1 instead of a write over the program (#34's flipped byte control). sdk/tests/unpack holds the two side by side.
 *    Three of the reference's ways with blocks the format forbids are part of that, and each says where:
 *      - a match with offset 0 gives zeros;
 *      - after a short sequence far enough from both ends, the last literals may be fewer than 5 and the last match
 *        may start under 12 bytes from the end;
 *      - and after such a sequence the input may end sooner after the literals than the next offset and token need.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bcl.h"
#include "match_copy.h"

// lz4_Block_format.md: a token holds the literals' length in its high nibble and the match's, less 4, in its low one;
// 15 in either says that bytes follow, added until one isn't 255.
#define LZ4_MINMATCH		4
#define LZ4_RUN_MASK		15
#define LZ4_RUN_MORE		255
// Its parsing restrictions: the last 5 bytes are literals, and the last match starts 12 bytes or more before the end.
#define LZ4_LAST_LITERALS	5
#define LZ4_MATCH_END_MARGIN	12
// The input after a literal run that a match follows: its offset, the next token and the last literals (the
// reference's 2 + 1 + LASTLITERALS).
#define LZ4_LITERAL_END_MARGIN	(2 + 1 + LZ4_LAST_LITERALS)
// The input the reference wants left after each byte of a length: after a literals' one, an offset, a token and the
// last literals less one (its iend - RUN_MASK); after a match's one, the last literals less one.
#define LZ4_LITERAL_LENGTH_MARGIN	LZ4_RUN_MASK
#define LZ4_MATCH_LENGTH_MARGIN		(LZ4_LAST_LITERALS - 1)
// The reference's shortcut, that decodes a sequence without the end-of-block checks: neither length goes on, more than
// 16 bytes of input are left after the token (14 literals and an offset) and 32 of output or more (14 literals and a
// match of 18), and the match's offset is 8 or more.
#define LZ4_SHORT_IN_LEFT	16
#define LZ4_SHORT_OUT_LEFT	32
#define LZ4_SHORT_OFFSET_MIN	8
// From this many literals on, a call costs less than the loop by bytes.
#define LZ4_LITERALS_CALL_MIN	16
// The service's step is a multiple of this, and no less: each piece of a long match is one match_long_copy() takes.
#define LZ4_STEP_UNIT		MATCH_LONG_MIN

// satpack builds this file too, with MSVC on Windows.
#ifdef _MSC_VER
#define LZ4_NOINLINE	static __declspec(noinline)
#define LZ4_RARE(x)	(x)
#else
#define LZ4_NOINLINE	static __attribute__((noinline))
#define LZ4_RARE(x)	__builtin_expect((x), 0)
#endif

// The rest of a length of 15, from *ip: false when fewer than margin bytes of input follow one of its bytes, or when it
// passes INT32_MAX.
MATCH_INLINE int
_length_add(const uint8_t **ip, const uint8_t *iend, uint32_t margin, uint32_t *length)
{
	const uint8_t *p = *ip;
	uint32_t byte;
	uint32_t sum = *length;

	do {
		byte = *p++;
		sum += byte;
		if (p > (iend - margin) || (int32_t)sum < 0) {
			return 0;
		}
	} while (byte == LZ4_RUN_MORE);

	*ip = p;
	*length = sum;
	return 1;
}

// len bytes from offset back, len LZ4_MINMATCH or more; an offset of 0 gives zeros.
MATCH_INLINE uint8_t *
_match_copy(uint8_t *op, uint32_t offset, uint32_t len)
{
	if (len >= MATCH_LONG_MIN) {
		return match_long_copy(op, offset, len);
	}
	return match_bytes_copy(op, op - offset, len);
}

// A piece of a long match, out of the decoder's loop; an offset of 0 gives zeros.
LZ4_NOINLINE uint8_t *
_match_piece(uint8_t *op, uint32_t offset, uint32_t len)
{
	if (offset == 0) {
		(void)memset(op, 0, len);
		return op + len;
	}
	return _match_copy(op, offset, len);
}

// The block's sequences, out_size and in_size not 0. With a service it is called before a sequence once step bytes or
// more were written since its last call, and every step bytes inside a longer copy: LZ4 sets no limit to a match's or
// a literal run's length, and a file of zeros is one match.
MATCH_INLINE int32_t
_sequences(const uint8_t *ip, uint8_t *out, uint32_t in_size, uint32_t out_size, bcl_service_t service, uint32_t step)
{
	const uint8_t * const iend = ip + in_size;
	uint8_t * const oend = out + out_size;
	// len is under 2^31 and the Saturn's addresses under 2^31: no sum below wraps.
	const uint8_t * const literals_limit = iend - LZ4_LITERAL_END_MARGIN;
	uint8_t * const literals_olimit = oend - LZ4_MATCH_END_MARGIN;
	uint8_t * const match_olimit = oend - LZ4_LAST_LITERALS;
	uint8_t *op = out;
	// The output the next service is due at.
	uint8_t *next = out + step;

	for (;;) {
		if (service != NULL && LZ4_RARE(op >= next)) {
			service();
			next = op + step;
		}

		// A sequence's token is inside the input: what comes before it leaves a byte or more.
		const uint32_t token = *ip++;
		uint32_t len = token >> 4;

		if (len == LZ4_RUN_MASK) {
			if (ip >= (iend - LZ4_LITERAL_LENGTH_MARGIN) ||
			    !_length_add(&ip, iend, LZ4_LITERAL_LENGTH_MARGIN, &len)) {
				return -1;
			}
		}

		// Close to either end these are the block's last literals, and the input ends with them; unless the
		// reference's shortcut takes the sequence, which only the input's margin can be short of by then.
		if (LZ4_RARE((op + len) > literals_olimit || (ip + len) > literals_limit)) {
			if (len >= LZ4_RUN_MASK || (iend - ip) <= LZ4_SHORT_IN_LEFT || (oend - op) < LZ4_SHORT_OUT_LEFT) {
				if (len != (uint32_t)(iend - ip) || len > (uint32_t)(oend - op)) {
					return -1;
				}
				if (service != NULL) {
					// A file that doesn't compress is this one run.
					while (len > step) {
						(void)memmove(op, ip, step);
						ip += step;
						op += step;
						len -= step;
						service();
					}
				}
				// memmove: the input may be in the output's buffer, past what is written (LZ4's in-place).
				(void)memmove(op, ip, len);
				return (int32_t)((op + len) - out);
			}
		}

		if (service != NULL) {
			while (LZ4_RARE(len > step)) {
				(void)memmove(op, ip, step);
				ip += step;
				op += step;
				len -= step;
				service();
				next = op + step;
			}
		}
		if (len != 0) {
			if (len < LZ4_LITERALS_CALL_MIN) {
				op = match_bytes_copy(op, ip, len);
			} else {
				(void)memmove(op, ip, len);
				op += len;
			}
			ip += len;
		}

		const uint32_t offset = ip[0] | ((uint32_t)ip[1] << 8);

		ip += 2;
		len = token & LZ4_RUN_MASK;
		if (len == LZ4_RUN_MASK && !_length_add(&ip, iend, LZ4_MATCH_LENGTH_MARGIN, &len)) {
			return -1;
		}
		len += LZ4_MINMATCH;

		// The match ends 5 bytes before the output's end or more; unless the reference's shortcut took the whole
		// sequence, whose literals the token says.
		if (LZ4_RARE((op + len) > match_olimit)) {
			const uint32_t literals = token >> 4;

			if (literals == LZ4_RUN_MASK || (token & LZ4_RUN_MASK) == LZ4_RUN_MASK || offset < LZ4_SHORT_OFFSET_MIN ||
			    (iend - (ip - 2 - literals)) <= LZ4_SHORT_IN_LEFT ||
			    (oend - (op - literals)) < LZ4_SHORT_OUT_LEFT) {
				return -1;
			}
		}

		// One comparison for both: an offset past what is written, which refuses the block, and 0, which the format
		// forbids and the reference takes as zeros.
		const int zeros = LZ4_RARE((offset - 1) >= (uint32_t)(op - out));

		if (zeros && offset != 0) {
			return -1;
		}
		if (service != NULL) {
			while (LZ4_RARE(len > step)) {
				op = _match_piece(op, offset, step);
				len -= step;
				service();
				next = op + step;
			}
		}
		// A piece's last may be under LZ4_MINMATCH: _match_copy() takes it, by bytes.
		if (zeros) {
			// Not _match_piece(): a program that never streams would carry it for this alone.
			(void)memset(op, 0, len);
			op += len;
		} else {
			op = _match_copy(op, offset, len);
		}
	}
}

// What the reference gives before it reads a sequence: true when that is the answer, in *size.
static int
_nothing_to_decode(const void *in, uint32_t in_size, uint32_t out_size, int32_t *size)
{
	if (in == NULL || (int32_t)in_size < 0 || (int32_t)out_size < 0) {
		*size = -1;
	} else if (out_size == 0) {
		// The empty block, one token of 0.
		*size = (in_size == 1 && *(const uint8_t *)in == 0) ? 0 : -1;
	} else if (in_size == 0) {
		*size = -1;
	} else {
		return 0;
	}
	return 1;
}

int32_t
bcl_lz4_decompress(const void *in, void *out, uint32_t in_size, uint32_t out_size)
{
	int32_t size;

	if (_nothing_to_decode(in, in_size, out_size, &size)) {
		return size;
	}
	return _sequences(in, out, in_size, out_size, NULL, 0);
}

int32_t
bcl_lz4_decompress_service(const void *in, void *out, uint32_t in_size, uint32_t out_size, bcl_service_t service,
    uint32_t step)
{
	int32_t size;

	if (service == NULL || step == 0) {
		return -1;
	}
	if (_nothing_to_decode(in, in_size, out_size, &size)) {
		return size;
	}
	// So that the output a step ahead is still an address after it.
	if (step > INT32_MAX) {
		step = INT32_MAX;
	}
	step &= ~(uint32_t)(LZ4_STEP_UNIT - 1);
	if (step == 0) {
		step = LZ4_STEP_UNIT;
	}
	return _sequences(in, out, in_size, out_size, service, step);
}
