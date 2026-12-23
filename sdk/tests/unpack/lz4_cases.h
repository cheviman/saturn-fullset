/**
 *    Name:         lz4_cases.h
 *    Description:  LZ4 blocks, whole and damaged, given to bcl_lz4_decompress(), to bcl_lz4_decompress_service() and
 *                  to LZ4_decompress_safe() (#950): the same cases on the PC and on the SH-2.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The reference is LZ4 1.10.0's own decoder, run beside ours on each block: both must give the same count, or both
 *    a negative value, and the same bytes. Ours writes nothing outside out_size bytes, and its service is called
 *    often enough (bcl.h).
 *    - Fixed: the empty source, the empty output, no source.
 *    - A grid: a block of two sequences and its last literals, with every literal length, match length, offset,
 *      count of last literals, room in the output and cut of the input around what the decoders choose by. The
 *      reference's shortcut and its end-of-block rules meet there.
 *    - Blocks at random, whole or damaged: bytes changed, the input cut or longer, the output's room around the
 *      block's size.
 */

#ifndef LZ4_CASES_H
#define LZ4_CASES_H

#include <stdint.h>
#include <string.h>

#define LZ4_CASES_IN_MAX	8192
#define LZ4_CASES_OUT_MAX	4096
#define LZ4_CASES_GUARD		48
// The output starts 0 to 3 bytes past a longword.
#define LZ4_CASES_ALIGN		4
#define LZ4_CASES_OUT_SIZE	(LZ4_CASES_GUARD + LZ4_CASES_ALIGN + LZ4_CASES_OUT_MAX + LZ4_CASES_GUARD)
#define LZ4_CASES_GUARD_BYTE	0xA5

// The grid's first sequence, so that an offset up to this is inside the output.
#define LZ4_GRID_LEAD		40

typedef int32_t (*lz4_cases_unpack_t)(const void *in, void *out, uint32_t in_size, uint32_t out_size);
typedef int32_t (*lz4_cases_service_t)(const void *in, void *out, uint32_t in_size, uint32_t out_size,
    void (*service)(void), uint32_t step);

typedef struct {
	uint32_t cases;
	uint32_t decoded;
	uint32_t refused;
	uint32_t differ;
	uint32_t past;
	uint32_t unserviced;
	// The first case that differs, 1 for the first one.
	uint32_t first;
} lz4_cases_result_t;

// The caller's: on the SH-2 it is most of a stack.
typedef struct {
	uint32_t random;
	uint32_t services;
	// Set by the control: the byte of ours that is changed at that case.
	uint32_t control_case;
	uint8_t in[LZ4_CASES_IN_MAX];
	uint8_t reference[LZ4_CASES_OUT_SIZE];
	uint8_t out[LZ4_CASES_OUT_SIZE];
} lz4_cases_work_t;

typedef struct {
	lz4_cases_work_t *work;
	lz4_cases_result_t *result;
	lz4_cases_unpack_t reference;
	lz4_cases_unpack_t ours;
	lz4_cases_service_t ours_service;
	// Where the input goes to the decoders: the PC's test gives each case its own allocation of in_size bytes.
	const void *(*input)(const uint8_t *in, uint32_t in_size);
} lz4_cases_t;

static lz4_cases_work_t *_lz4_work;

static void
_lz4_service(void)
{
	_lz4_work->services++;
}

static uint32_t
_lz4_random(void)
{
	uint32_t x = _lz4_work->random;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	_lz4_work->random = x;
	return x;
}

// Whether all of area but the room bytes at base is as it was filled.
static int
_lz4_guarded(const uint8_t *area, uint32_t base, uint32_t room)
{
	for (uint32_t i = 0; i < base; i++) {
		if (area[i] != LZ4_CASES_GUARD_BYTE) {
			return 0;
		}
	}
	for (uint32_t i = base + room; i < (base + room + LZ4_CASES_GUARD); i++) {
		if (area[i] != LZ4_CASES_GUARD_BYTE) {
			return 0;
		}
	}
	return 1;
}

// One block: in_size bytes of work->in into room bytes, at an output aligned align past a longword. step is the
// service's, 0 for no service.
static void
_lz4_case(const lz4_cases_t *t, uint32_t in_size, uint32_t room, uint32_t align, uint32_t step)
{
	lz4_cases_work_t * const work = t->work;
	lz4_cases_result_t * const result = t->result;
	const uint32_t base = LZ4_CASES_GUARD + align;
	const void * const in = t->input(work->in, in_size);
	uint8_t * const reference = work->reference + base;
	uint8_t * const out = work->out + base;
	int32_t wanted;
	int32_t got;

	result->cases++;
	(void)memset(work->reference, LZ4_CASES_GUARD_BYTE, base + room + LZ4_CASES_GUARD);
	(void)memset(work->out, LZ4_CASES_GUARD_BYTE, base + room + LZ4_CASES_GUARD);
	wanted = t->reference(in, reference, in_size, room);
	work->services = 0;
	if (step == 0) {
		got = t->ours(in, out, in_size, room);
	} else {
		got = t->ours_service(in, out, in_size, room, _lz4_service, step);
	}
	if (result->cases == work->control_case) {
		if (got > 0) {
			out[got / 2] ^= 1;
		} else {
			got = 0;
		}
	}

	if (wanted < 0) {
		result->refused++;
	} else {
		result->decoded++;
	}
	if ((wanted < 0) ? (got != -1) : (got != wanted || memcmp(out, reference, (size_t)wanted) != 0)) {
		result->differ++;
		if (result->first == 0) {
			result->first = result->cases;
		}
	}
	if (!_lz4_guarded(work->out, base, room)) {
		result->past++;
	}
	// Two calls are three steps and a few bytes apart at the most (bcl.h): the steps the output takes say how
	// many calls there were at least.
	if (step != 0 && got > 0) {
		const uint32_t rounded = (step < 8) ? 8 : (step & ~(uint32_t)7);
		const uint32_t gap = (3 * rounded) + 64;

		if (((work->services + 1) * gap) < (uint32_t)got) {
			result->unserviced++;
		}
	}
}

// The bytes after a nibble of 15, rest being the length less 15.
static uint32_t
_lz4_length(uint8_t *in, uint32_t at, uint32_t rest)
{
	while (rest >= 255) {
		in[at++] = 255;
		rest -= 255;
	}
	in[at++] = (uint8_t)rest;
	return at;
}

// A sequence at in + at: literals bytes at random and a match of match bytes (4 or more) from offset back, or, with
// match 0, the block's last literals. Returns the input's size after it.
static uint32_t
_lz4_sequence(uint8_t *in, uint32_t at, uint32_t literals, uint32_t match, uint32_t offset)
{
	const uint32_t high = (literals < 15) ? literals : 15;
	const uint32_t low = (match == 0) ? 0 : (((match - 4) < 15) ? (match - 4) : 15);

	in[at++] = (uint8_t)((high << 4) | low);
	if (high == 15) {
		at = _lz4_length(in, at, literals - 15);
	}
	for (uint32_t i = 0; i < literals; i++) {
		in[at++] = (uint8_t)(_lz4_random() >> 24);
	}
	if (match != 0) {
		in[at++] = (uint8_t)offset;
		in[at++] = (uint8_t)(offset >> 8);
		if (low == 15) {
			at = _lz4_length(in, at, match - 4 - 15);
		}
	}
	return at;
}

static void
lz4_cases_fixed(const lz4_cases_t *t)
{
	static const uint8_t bytes[] = { 0x00, 0x01, 0x10, 0xF0 };

	for (uint32_t b = 0; b < sizeof(bytes); b++) {
		for (uint32_t in_size = 0; in_size <= 2; in_size++) {
			for (uint32_t room = 0; room <= 2; room++) {
				t->work->in[0] = bytes[b];
				t->work->in[1] = 0;
				_lz4_case(t, in_size, room, 0, 0);
				_lz4_case(t, in_size, room, 0, 8);
			}
		}
	}
}

// One case in stride of the grid, stride 1 for all of it.
static void
lz4_cases_grid(const lz4_cases_t *t, uint32_t stride)
{
	static const uint16_t matches[] = { 4, 5, 7, 8, 11, 12, 16, 17, 18, 19, 20, 40, 274 };
	static const uint16_t offsets[] = { 0, 1, 2, 3, 4, 7, 8, 9, LZ4_GRID_LEAD, LZ4_GRID_LEAD + 9, 1000 };
	static const int8_t deltas[] = { -20, -6, -5, -4, -2, -1, 0, 1, 2, 4, 5, 6, 8, 11, 12, 13, 16, 30, 40 };
	static const int8_t cuts[] = { 0, -1, -2, -5, -9, 1, 3 };
	const uint32_t literals_count = 17;
	const uint32_t tails_count = 15;
	const uint32_t match_count = sizeof(matches) / sizeof(matches[0]);
	const uint32_t offset_count = sizeof(offsets) / sizeof(offsets[0]);
	const uint32_t delta_count = sizeof(deltas) / sizeof(deltas[0]);
	const uint32_t cut_count = sizeof(cuts) / sizeof(cuts[0]);
	const uint32_t total = literals_count * match_count * tails_count * offset_count * delta_count * cut_count;

	for (uint32_t n = 0; n < total; n += stride) {
		uint32_t i = n;
		const uint32_t literals = i % literals_count;
		i /= literals_count;
		const uint32_t match = matches[i % match_count];
		i /= match_count;
		const uint32_t tail = i % tails_count;
		i /= tails_count;
		const uint32_t offset = offsets[i % offset_count];
		i /= offset_count;
		const int delta = deltas[i % delta_count];
		i /= delta_count;
		const int cut = cuts[i % cut_count];
		uint32_t at = 0;

		at = _lz4_sequence(t->work->in, at, LZ4_GRID_LEAD, 4, 1);
		at = _lz4_sequence(t->work->in, at, literals, match, offset);
		at = _lz4_sequence(t->work->in, at, tail, 0, 0);
		t->work->in[at] = 0x10;
		t->work->in[at + 1] = 0x55;
		t->work->in[at + 2] = 0;

		const int room = (int)(LZ4_GRID_LEAD + 4 + literals + match + tail) + delta;

		_lz4_case(t, (uint32_t)((int)at + cut), (room < 0) ? 0 : (uint32_t)room, n & 3,
		    ((n % 5) == 0) ? (1 + (n % 37)) : 0);
	}
}

static void
lz4_cases_random(const lz4_cases_t *t, uint32_t cases)
{
	uint8_t * const in = t->work->in;

	for (uint32_t n = 0; n < cases; n++) {
		const uint32_t first = _lz4_random();
		// Few sequences as often as many: the block's ends are what differs.
		const uint32_t sequences = ((first & 1) != 0) ? ((first >> 8) % 4) : ((first >> 8) % 200);
		uint32_t at = 0;
		uint32_t size = 0;

		for (uint32_t s = 0; s < sequences && size < (LZ4_CASES_OUT_MAX - 700) && at < (LZ4_CASES_IN_MAX - 1400); s++) {
			const uint32_t r = _lz4_random();
			uint32_t literals = (r >> 4) % 15;
			uint32_t match = 4 + ((r >> 12) % 15);
			uint32_t offset;

			switch (r & 15) {
			case 0:
				literals = 15 + ((r >> 16) % 40);
				break;
			case 1:
				literals = 250 + ((r >> 16) % 300);
				break;
			case 2:
				literals = 0;
				break;
			case 3:
				// The reference's shortcut at its longest.
				literals = 9 + ((r >> 16) % 6);
				match = 13 + ((r >> 24) % 6);
				break;
			default:
				break;
			}
			switch ((r >> 20) & 7) {
			case 0:
				match = 19 + ((r >> 24) % 40);
				break;
			case 1:
				match = ((r >> 24) == 0) ? 600 : (19 + (r >> 24));
				break;
			default:
				break;
			}
			const uint32_t produced = size + literals;
			const uint32_t v = _lz4_random();

			switch (v & 7) {
			case 0:
				offset = 1 + ((v >> 8) % 8);
				break;
			case 1:
				offset = 4 * (1 + ((v >> 8) % 64));
				break;
			default:
				offset = (produced == 0) ? 1 : (1 + ((v >> 8) % produced));
				break;
			}
			// Mostly inside what is written; now and then not, and now and then 0.
			if (offset > produced && ((v >> 3) & 15) != 0) {
				offset = produced;
			}
			if (((v >> 7) & 255) == 0) {
				offset = 0;
			} else if (offset == 0) {
				offset = 1;
			}
			at = _lz4_sequence(in, at, literals, match, offset);
			size += literals + match;
		}

		const uint32_t r = _lz4_random();
		const uint32_t tail = ((r & 7) == 0) ? ((r >> 8) % 300) : ((r >> 8) % 20);

		at = _lz4_sequence(in, at, tail, 0, 0);
		size += tail;

		uint32_t in_size = at;
		int room = (int)size;
		const uint32_t damage = _lz4_random();

		switch ((r >> 20) & 7) {
		case 0:
			room -= (int)(1 + ((r >> 24) % 24));
			break;
		case 1:
			room += (int)(1 + ((r >> 24) % 48));
			break;
		case 2:
			room = (int)((r >> 24) % 64);
			break;
		default:
			break;
		}
		switch (damage & 7) {
		case 0:
			// Bytes changed, tokens and lengths among them.
			for (uint32_t i = 0; i <= ((damage >> 8) & 3); i++) {
				in[_lz4_random() % at] ^= (uint8_t)(1u << (_lz4_random() & 7));
			}
			break;
		case 1:
			in[_lz4_random() % at] = (uint8_t)(damage >> 24);
			break;
		case 2:
			in_size = ((damage >> 8) & 1) != 0 ? (_lz4_random() % at) : (at - (1 + ((damage >> 9) % 12)));
			break;
		case 3:
			in[at] = (uint8_t)(damage >> 8);
			in[at + 1] = (uint8_t)(damage >> 16);
			in[at + 2] = (uint8_t)(damage >> 24);
			in_size = at + 1 + ((damage >> 4) % 3);
			break;
		case 4:
			if (((damage >> 4) & 7) == 0) {
				in_size = _lz4_random() % 600;
				for (uint32_t i = 0; i < in_size; i++) {
					const uint32_t v = _lz4_random();

					in[i] = (uint8_t)(((v & 7) == 0) ? ((v >> 24) | 0x0F) : (v >> 24));
				}
			}
			break;
		default:
			break;
		}
		if ((int32_t)in_size < 0) {
			in_size = 0;
		}
		if (room < 0) {
			room = 0;
		} else if (room > LZ4_CASES_OUT_MAX) {
			room = LZ4_CASES_OUT_MAX;
		}
		_lz4_case(t, in_size, (uint32_t)room, (damage >> 12) & 3,
		    (((damage >> 16) & 3) == 0) ? (1 + ((damage >> 18) % 600)) : 0);
	}
}

// All of them. Returns through t->result.
static void
lz4_cases_run(const lz4_cases_t *t, uint32_t seed, uint32_t grid_stride, uint32_t random_cases)
{
	_lz4_work = t->work;
	t->work->random = seed;
	(void)memset(t->result, 0, sizeof(*t->result));
	lz4_cases_fixed(t);
	lz4_cases_grid(t, grid_stride);
	lz4_cases_random(t, random_cases);
}

#endif /* !LZ4_CASES_H */
