/**
 *    Name:         unpack_cases.h
 *    Description:  Streams at random for libbcl's LZ and Huffman decompressors, and the hash of what each gives (#942):
 *                  the same cases, in the same order, on the PC and on the SH-2.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    - LZSA2 blocks are bytes at random behind a full window of 64 KB, so that any offset is in it: most tokens decode,
 *      and the block ends where it is cut, where the output has no more room, or at an end mark. What a damaged block
 *      gives is judged too: -1 or not, how many bytes, which, and how many times the service was called.
 *    - PRS and LZ77 streams check nothing as they are read, so theirs are written whole, from literals and matches at
 *      random.
 *    - A Huffman stream is a tree at random, of 1 to 256 leaves, and bits at random behind it: any of them decodes.
 *    The lengths and the offsets lean to what the copies choose by: short ones, multiples of 4, patterns of 1, 2 and 3
 *    bytes; the output starts at each alignment.
 */

#ifndef UNPACK_CASES_H
#define UNPACK_CASES_H

#include <stdint.h>
#include <string.h>

#define UNPACK_WINDOW		65536
#define UNPACK_OUT_MAX		4096
#define UNPACK_GUARD		32
#define UNPACK_IN_MAX		8192
// The output starts 0 to 3 bytes past a longword.
#define UNPACK_ALIGN		4
#define UNPACK_OUT_SIZE		(UNPACK_WINDOW + UNPACK_ALIGN + UNPACK_OUT_MAX + UNPACK_GUARD)
#define UNPACK_GUARD_BYTE	0xA5

#define UNPACK_FNV_BASIS	0x811C9DC5u
#define UNPACK_FNV_PRIME	0x01000193u

typedef int (*unpack_lzsa2_t)(const unsigned char *in, const int in_size, unsigned char *out, const int out_offset,
    const int out_size);
typedef int (*unpack_lzsa2_service_t)(const unsigned char *in, const int in_size, unsigned char *out,
    const int out_offset, const int out_size, void (*service)(void), const unsigned int step);
typedef void (*unpack_prs_t)(void *in, void *out);
typedef void (*unpack_lz77_t)(uint8_t *in, uint8_t *out, uint32_t in_size);
typedef void (*unpack_huffman_t)(uint8_t *in, uint8_t *out, uint32_t in_size, uint32_t out_size);

typedef struct {
	uint32_t hash;
	// The cases that decoded, the bytes they gave, and the writes past the output.
	uint32_t whole;
	uint32_t bytes;
	uint32_t past;
} unpack_result_t;

// Both are the caller's: on the SH-2 they are most of a stack.
typedef struct {
	uint32_t random;
	uint32_t services;
	uint8_t in[UNPACK_IN_MAX];
	uint8_t out[UNPACK_OUT_SIZE];
} unpack_work_t;

static unpack_work_t *_unpack_work;

static void
_unpack_service(void)
{
	_unpack_work->services++;
}

static uint32_t
_unpack_random(void)
{
	uint32_t x = _unpack_work->random;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_unpack_work->random = x;
	return x;
}

static void
_unpack_hash(unpack_result_t *result, const uint8_t *bytes, uint32_t size)
{
	uint32_t hash = result->hash;

	for (uint32_t i = 0; i < size; i++) {
		hash = (hash ^ bytes[i]) * UNPACK_FNV_PRIME;
	}
	result->hash = hash;
}

static void
_unpack_hash_value(unpack_result_t *result, uint32_t value)
{
	const uint8_t bytes[4] = { (uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value };

	_unpack_hash(result, bytes, sizeof(bytes));
}

// The window at random once, so that a wrong offset gives other bytes.
static void
_unpack_begin(unpack_work_t *work, unpack_result_t *result, uint32_t seed)
{
	_unpack_work = work;
	work->random = seed;
	for (uint32_t i = 0; i < (UNPACK_WINDOW + UNPACK_ALIGN); i++) {
		work->out[i] = (uint8_t)(_unpack_random() >> 24);
	}
	(void)memset(result, 0, sizeof(*result));
	result->hash = UNPACK_FNV_BASIS;
}

// The output's memory before a case, and the bytes up to it: they are in the window of the next case, and a case that
// starts further back leaves there what its decoder wrote past what it gives.
static void
_unpack_clear(unpack_work_t *work, uint32_t start, uint32_t room)
{
	(void)memset(&work->out[UNPACK_WINDOW], UNPACK_GUARD_BYTE, (start - UNPACK_WINDOW) + room + UNPACK_GUARD);
}

// What was written: size bytes of out, and nothing from room on.
static void
_unpack_end(unpack_result_t *result, const uint8_t *out, uint32_t size, uint32_t room)
{
	_unpack_hash(result, out, size);
	result->whole += (size != 0);
	result->bytes += size;
	for (uint32_t i = room; i < (room + UNPACK_GUARD); i++) {
		if (out[i] != UNPACK_GUARD_BYTE) {
			result->past++;
			break;
		}
	}
}

static void
unpack_lzsa2_cases(unpack_work_t *work, unpack_result_t *result, uint32_t seed, uint32_t cases, unpack_lzsa2_t unpack,
    unpack_lzsa2_service_t unpack_service)
{
	_unpack_begin(work, result, seed);
	for (uint32_t n = 0; n < cases; n++) {
		const uint32_t r = _unpack_random();
		const uint32_t in_size = 1 + ((r >> 8) % 400);
		const uint32_t start = UNPACK_WINDOW + (r & 3);
		const uint32_t room = ((r & 0x30) == 0) ? ((r >> 20) % 64) : (1 + ((r >> 20) % UNPACK_OUT_MAX));
		int size;

		for (uint32_t i = 0; i < in_size; i++) {
			const uint32_t v = _unpack_random();

			// A low nibble of 15, a long run, one time in 8 more than chance gives.
			work->in[i] = (uint8_t)(((v & 7) == 0) ? (v >> 24) | 0x0F : v >> 24);
		}
		// The reference decoder reads the low byte of a 13-bit offset without a check: in a block cut there, this.
		work->in[in_size] = 0;
		// The first token doesn't repeat the last match's offset: there is none, it is 0, and the match would be
		// what the output's memory held. The reference decoder doesn't refuse it.
		if ((work->in[0] & 0xE0) == 0xE0) {
			work->in[0] ^= 0x80;
		}
		_unpack_clear(work, start, room);

		work->services = 0;
		if ((r & 0x40) != 0) {
			size = unpack_service(work->in, (int)in_size, work->out, (int)start, (int)room, _unpack_service,
			    1 + (_unpack_random() % 600));
		} else {
			size = unpack(work->in, (int)in_size, work->out, (int)start, (int)room);
		}

		_unpack_hash_value(result, (uint32_t)size);
		_unpack_hash_value(result, work->services);
		_unpack_end(result, &work->out[start], (size < 0) ? 0 : (uint32_t)size, room);
	}
}

// A match's length and offset, with behind bytes to take it from: 0 when it doesn't fit in room.
static uint32_t
_unpack_match(uint32_t behind, uint32_t room, uint32_t len_min, uint32_t len_max, uint32_t offset_max, uint32_t *offset)
{
	const uint32_t r = _unpack_random();
	const uint32_t v = r >> 8;
	uint32_t len = ((r & 3) == 0) ? (len_min + (v % 300)) : (len_min + (v % 24));

	if (len > len_max) {
		len = len_max;
	}
	if (behind == 0) {
		return 0;
	}
	if (offset_max > behind) {
		offset_max = behind;
	}
	switch ((r >> 2) & 3) {
	case 0:
		*offset = 1 + ((r >> 16) % 8);
		break;
	case 1:
		*offset = 4 * (1 + ((r >> 16) % 64));
		break;
	default:
		*offset = 1 + (_unpack_random() % offset_max);
		break;
	}
	if (*offset > offset_max) {
		*offset = offset_max;
	}

	return (len <= room) ? len : 0;
}

// The flags' byte is where the first of its 8 is needed, before what that flag's token has after it.
typedef struct {
	uint32_t at;
	uint32_t flags_at;
	uint32_t left;
} unpack_prs_writer_t;

static void
_unpack_prs_flag(unpack_prs_writer_t *writer, uint32_t flag)
{
	if (writer->left == 0) {
		writer->flags_at = writer->at++;
		_unpack_work->in[writer->flags_at] = 0;
		writer->left = 8;
	}
	_unpack_work->in[writer->flags_at] |= (uint8_t)(flag << (8 - writer->left));
	writer->left--;
}

static void
unpack_prs_cases(unpack_work_t *work, unpack_result_t *result, uint32_t seed, uint32_t cases, unpack_prs_t unpack)
{
	_unpack_begin(work, result, seed);
	for (uint32_t n = 0; n < cases; n++) {
		unpack_prs_writer_t writer = { 0, 0, 0 };
		const uint32_t start = UNPACK_WINDOW + (_unpack_random() & 3);
		uint8_t * const in = work->in;
		uint32_t size = 0;

		while (size < (UNPACK_OUT_MAX - 1) && writer.at < (UNPACK_IN_MAX - 16)) {
			const uint32_t r = _unpack_random();
			uint32_t offset = 0;
			uint32_t len = 0;

			if ((r & 0xFFF) == 0) {
				break;
			}
			if ((r & 0x3000) != 0) {
				len = _unpack_match(UNPACK_WINDOW + size, UNPACK_OUT_MAX - size, 1, 256, 8192, &offset);
			}
			if (len == 0) {
				_unpack_prs_flag(&writer, 1);
				in[writer.at++] = (uint8_t)(r >> 24);
				size++;
			} else if (len >= 2 && len <= 5 && offset <= 256) {
				_unpack_prs_flag(&writer, 0);
				_unpack_prs_flag(&writer, 0);
				_unpack_prs_flag(&writer, (len - 2) >> 1);
				_unpack_prs_flag(&writer, (len - 2) & 1);
				in[writer.at++] = (uint8_t)(256 - offset);
				size += len;
			} else {
				const uint32_t back = 8192 - offset;
				const int is_short = (len >= 3 && len <= 9);

				// 8192 back with no length is the end mark.
				if (back == 0 && !is_short) {
					continue;
				}
				_unpack_prs_flag(&writer, 0);
				_unpack_prs_flag(&writer, 1);
				in[writer.at++] = (uint8_t)((back << 3) | (is_short ? (len - 2) : 0));
				in[writer.at++] = (uint8_t)(back >> 5);
				if (!is_short) {
					in[writer.at++] = (uint8_t)(len - 1);
				}
				size += len;
			}
		}
		_unpack_prs_flag(&writer, 0);
		_unpack_prs_flag(&writer, 1);
		in[writer.at++] = 0;
		in[writer.at++] = 0;

		_unpack_clear(work, start, size);
		unpack(in, &work->out[start]);
		_unpack_end(result, &work->out[start], size, size);
	}
}

// 7 bits a byte, the high ones first, bit 7 on all but the last.
static uint32_t
_unpack_lz77_value(uint8_t *in, uint32_t value)
{
	uint32_t count = 0;

	for (int shift = 28; shift > 0; shift -= 7) {
		if ((value >> shift) != 0) {
			in[count++] = (uint8_t)(0x80 | ((value >> shift) & 0x7F));
		}
	}
	in[count++] = (uint8_t)(value & 0x7F);
	return count;
}

static void
unpack_lz77_cases(unpack_work_t *work, unpack_result_t *result, uint32_t seed, uint32_t cases, unpack_lz77_t unpack)
{
	_unpack_begin(work, result, seed);
	for (uint32_t n = 0; n < cases; n++) {
		const uint32_t first = _unpack_random();
		const uint32_t start = UNPACK_WINDOW + (first & 3);
		uint8_t * const in = work->in;
		uint32_t at = 0;
		uint32_t size = 0;

		in[at++] = (uint8_t)(first >> 24);
		do {
			const uint32_t r = _unpack_random();
			uint32_t offset = 0;
			uint32_t len = 0;

			// No further back than the output's first byte: the decompressor's index is 32 bits.
			if ((r & 0x3000) != 0) {
				len = _unpack_match(size, UNPACK_OUT_MAX - size, 1, 1000, UNPACK_OUT_MAX, &offset);
			}
			if (len == 0) {
				in[at++] = (uint8_t)(r >> 24);
				if (in[at - 1] == in[0]) {
					in[at++] = 0;
				}
				size++;
			} else {
				in[at++] = in[0];
				at += _unpack_lz77_value(&in[at], len);
				at += _unpack_lz77_value(&in[at], offset);
				size += len;
			}
			if ((r & 0xFFF) == 0) {
				break;
			}
		} while (size < UNPACK_OUT_MAX && at < (UNPACK_IN_MAX - 16));

		_unpack_clear(work, start, size);
		unpack(in, &work->out[start], at);
		_unpack_end(result, &work->out[start], size, size);
	}
}

// The deepest leaf: with it a byte takes 12 bits at most, and UNPACK_OUT_MAX of them and the tree fit in the input.
#define UNPACK_TREE_DEPTH	12
#define UNPACK_TREE_LEAVES	256

// Writes the low count bits of value at bit at of the input, the high one first, and gives the bit after them.
static uint32_t
_unpack_bits(uint32_t at, uint32_t value, uint32_t count)
{
	while (count-- != 0) {
		const uint8_t mask = (uint8_t)(0x80 >> (at & 7));
		uint8_t * const byte = &_unpack_work->in[at >> 3];

		*byte = (uint8_t)((((value >> count) & 1) != 0) ? (*byte | mask) : (*byte & ~mask));
		at++;
	}
	return at;
}

// A tree of that many leaves, none deeper than depth: a 1 and the symbol for a leaf, a 0 and its two branches for a node.
static uint32_t
_unpack_tree(uint32_t at, uint32_t depth, uint32_t leaves)
{
	if (leaves == 1) {
		return _unpack_bits(_unpack_bits(at, 1, 1), _unpack_random() >> 24, 8);
	}

	const uint32_t most = 1u << (depth - 1);
	const uint32_t low = (leaves > most) ? (leaves - most) : 1;
	const uint32_t high = ((leaves - 1) < most) ? (leaves - 1) : most;
	const uint32_t first = low + (_unpack_random() % (high - low + 1));

	at = _unpack_tree(_unpack_bits(at, 0, 1), depth - 1, first);
	return _unpack_tree(at, depth - 1, leaves - first);
}

static void
unpack_huffman_cases(unpack_work_t *work, unpack_result_t *result, uint32_t seed, uint32_t cases,
    unpack_huffman_t unpack)
{
	_unpack_begin(work, result, seed);
	for (uint32_t n = 0; n < cases; n++) {
		const uint32_t r = _unpack_random();
		const uint32_t start = UNPACK_WINDOW + (r & 3);
		const uint32_t size = (r >> 4) % UNPACK_OUT_MAX;

		for (uint32_t i = 0; i < UNPACK_IN_MAX; i++) {
			work->in[i] = (uint8_t)(_unpack_random() >> 24);
		}
		(void)_unpack_tree(0, UNPACK_TREE_DEPTH, 1 + (_unpack_random() % UNPACK_TREE_LEAVES));

		_unpack_clear(work, start, size);
		unpack(work->in, &work->out[start], UNPACK_IN_MAX, size);
		_unpack_end(result, &work->out[start], size, size);
	}
}

#endif /* !UNPACK_CASES_H */
