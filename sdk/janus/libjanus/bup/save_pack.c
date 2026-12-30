/**
 *    Name:         save_pack.c
 *    Description:  The saved game packer (save_pack.h, #1226): a record's bytes told against the last record of
 *                  its size, through LZMA's binary range coder (Igor Pavlov's LZMA SDK, public domain), and a
 *                  32-bit FNV-1a of what went in (Fowler, Noll and Vo, public domain) at the end.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include "save_pack.h"

// LZMA's range coder: a chance is of 11 bits and moves 1/16 of the way to each bit seen (LZMA's own moves 1/32;
// a saved game is short, and the faster one learns it sooner). The range is made whole again, a byte at a time,
// when it falls under 24 bits.
#define CHANCE_BITS		11
#define CHANCE_WHOLE		(1U << CHANCE_BITS)
#define CHANCE_HALF		(CHANCE_WHOLE / 2)
#define CHANCE_MOVE		4
#define RANGE_WHOLE		0xFFFFFFFFU
#define RANGE_LEAST		0x01000000U
// A low end under this can't be reached by a carry any more: its top byte can go out
#define LOW_SETTLED		0xFF000000U
// The coder's low end goes out whole at the end: its 4 bytes and the one held before them
#define FLUSH_SHIFTS		5
// The decoder starts with the first 4 bytes. LZMA's coder writes a first byte that is always 0 before them;
// this one doesn't write it
#define CODE_BYTES		4

// FNV-1a, 32 bits: the offset basis and the prime (Fowler, Noll and Vo)
#define CHECK_START		0x811C9DC5U
#define CHECK_PRIME		0x01000193U

// A record with no place for its last one
#define NO_PLACE		0xFFFFFFFFU

// The trees of a byte that differs: 4 by its place in 4 bytes, times 3 by the byte before it, times 2 by the
// last one's (SAVE_PACK_TREES)
#define TREE_PLACES		4
#define TREE_BEFORE_ZERO	0
#define TREE_BEFORE_ONES	TREE_PLACES
#define TREE_BEFORE_OTHER	(2 * TREE_PLACES)
#define TREE_LAST_SET		(3 * TREE_PLACES)

static_assert(TREE_LAST_SET + TREE_BEFORE_OTHER + TREE_PLACES == SAVE_PACK_TREES, "the trees");
static_assert(SAVE_PACK_RECORD_BYTES <= UINT16_MAX, "a place is 16 bits");
static_assert(sizeof(save_pack_work_t) == 53248, "the header's size of the work memory");

// Every access to the work is of 8 or 16 bits (save_pack.h): no memset, which is free to write 32
static void _begin(save_pack_t *pack, save_pack_work_t *work, void *bytes, size_t room)
{
	*pack = (save_pack_t){
		.work = work,
		.bytes = bytes,
		.room = room,
		.range = RANGE_WHOLE,
		.check = CHECK_START
	};

	volatile uint8_t * const last = work->last;
	for (uint32_t i = 0; i < SAVE_PACK_RECORD_BYTES; i++) {
		last[i] = 0;
		work->same[i][0] = CHANCE_HALF;
		work->same[i][1] = CHANCE_HALF;
	}
	for (uint32_t i = 0; i < SAVE_PACK_TREES; i++) {
		for (uint32_t j = 0; j < SAVE_PACK_TREE_NODES; j++) {
			work->trees[i][j] = CHANCE_HALF;
		}
	}
}

// Where the last record of this size is, taking a place for a size not seen yet, or NO_PLACE
static uint32_t _place(save_pack_t *pack, size_t bytes)
{
	for (uint32_t i = 0; i < pack->size_count; i++) {
		if (pack->sizes[i] == bytes) {
			return pack->places[i];
		}
	}
	if ((pack->size_count == SAVE_PACK_SIZES) || (bytes > (size_t)(SAVE_PACK_RECORD_BYTES - pack->place_next))) {
		return NO_PLACE;
	}

	const uint32_t place = pack->place_next;

	pack->sizes[pack->size_count] = bytes;
	pack->places[pack->size_count] = place;
	pack->size_count++;
	pack->place_next += bytes;

	return place;
}

static uint32_t _tree(uint32_t i, uint8_t before, uint8_t last)
{
	const uint32_t by_before = (before == 0) ? TREE_BEFORE_ZERO :
	    ((before == 0xFF) ? TREE_BEFORE_ONES : TREE_BEFORE_OTHER);

	return (i % TREE_PLACES) + by_before + ((last != 0) ? TREE_LAST_SET : 0);
}

static void _byte_out(save_pack_t *pack, uint8_t byte)
{
	if (pack->at < pack->room) {
		pack->bytes[pack->at] = byte;
		pack->at++;
	} else {
		pack->failed = true;
	}
}

// The top byte of the low end goes out once no carry can reach it; until then it and the FFH after it are held
static void _shift(save_pack_t *pack)
{
	if ((pack->low < LOW_SETTLED) || (pack->carry != 0)) {
		if (pack->started) {
			_byte_out(pack, pack->first_held + pack->carry);
		}
		for (; pack->held != 0; pack->held--) {
			_byte_out(pack, 0xFF + pack->carry);
		}
		pack->started = true;
		pack->first_held = pack->low >> 24;
		pack->carry = 0;
	} else {
		pack->held++;
	}
	pack->low <<= 8;
}

static void _bit_put(save_pack_t *pack, uint16_t *chance, uint32_t bit)
{
	const uint32_t now = *chance;
	const uint32_t bound = (pack->range >> CHANCE_BITS) * now;

	if (bit != 0) {
		const uint32_t low = pack->low + bound;

		pack->carry |= (low < pack->low);
		pack->low = low;
		pack->range -= bound;
		*chance = now - (now >> CHANCE_MOVE);
	} else {
		pack->range = bound;
		*chance = now + ((CHANCE_WHOLE - now) >> CHANCE_MOVE);
	}
	while (pack->range < RANGE_LEAST) {
		pack->range <<= 8;
		_shift(pack);
	}
}

// Past the end the bytes are zeros, and `at` still counts them: save_unpack_end sees a cut save by it
static uint32_t _byte_in(save_pack_t *pack)
{
	const uint32_t byte = (pack->at < pack->room) ? pack->bytes[pack->at] : 0;

	pack->at++;

	return byte;
}

// Whatever the bytes hold, the range stays above 0 (a chance never gets to 0 or to the whole), so every
// loop here ends
static uint32_t _bit_get(save_pack_t *pack, uint16_t *chance)
{
	const uint32_t now = *chance;
	const uint32_t bound = (pack->range >> CHANCE_BITS) * now;
	uint32_t bit;

	if (pack->code < bound) {
		pack->range = bound;
		*chance = now + ((CHANCE_WHOLE - now) >> CHANCE_MOVE);
		bit = 0;
	} else {
		pack->code -= bound;
		pack->range -= bound;
		*chance = now - (now >> CHANCE_MOVE);
		bit = 1;
	}
	while (pack->range < RANGE_LEAST) {
		pack->range <<= 8;
		pack->code = (pack->code << 8) | _byte_in(pack);
	}

	return bit;
}

void save_pack_begin(save_pack_t *pack, save_pack_work_t *work, void *out, size_t room)
{
	// The check goes after the coder's bytes: its room is kept back
	_begin(pack, work, out, (room >= SAVE_PACK_CHECK_BYTES) ? (room - SAVE_PACK_CHECK_BYTES) : 0);
	pack->failed = (room < SAVE_PACK_CHECK_BYTES);
}

void save_pack_put(save_pack_t *pack, const void *record, size_t bytes)
{
	const uint8_t * const from = record;
	const uint32_t place = _place(pack, bytes);
	save_pack_work_t * const work = pack->work;
	uint32_t check = pack->check;
	uint32_t differed = 0;
	uint8_t before = 0;

	for (size_t i = 0; i < bytes; i++) {
		const uint32_t at = (place == NO_PLACE) ? (i % TREE_PLACES) : (place + i);
		const uint8_t byte = from[i];
		const uint8_t last = (place == NO_PLACE) ? 0 : work->last[at];
		const uint32_t differs = (byte != last);

		check = (check ^ byte) * CHECK_PRIME;
		_bit_put(pack, &work->same[at][differed], differs);
		if (differs != 0) {
			uint16_t * const tree = work->trees[_tree(i, before, last)];
			uint32_t node = 1;

			for (uint32_t mask = 0x80; mask != 0; mask >>= 1) {
				const uint32_t bit = ((byte & mask) != 0);

				_bit_put(pack, &tree[node], bit);
				node = (node << 1) | bit;
			}
			if (place != NO_PLACE) {
				work->last[at] = byte;
			}
		}
		differed = differs;
		before = byte;
	}
	pack->check = check;
}

size_t save_pack_end(save_pack_t *pack)
{
	for (uint32_t i = 0; i < FLUSH_SHIFTS; i++) {
		_shift(pack);
	}
	if (pack->failed) {
		return 0;
	}
	for (uint32_t i = 0; i < SAVE_PACK_CHECK_BYTES; i++) {
		pack->bytes[pack->at + i] = pack->check >> (8 * (SAVE_PACK_CHECK_BYTES - 1 - i));
	}

	return pack->at + SAVE_PACK_CHECK_BYTES;
}

void save_unpack_begin(save_pack_t *pack, save_pack_work_t *work, const void *in, size_t bytes)
{
	// The bytes are only read: nothing writes through the state's pointer in an unpack
	_begin(pack, work, (void *)in, (bytes >= SAVE_PACK_CHECK_BYTES) ? (bytes - SAVE_PACK_CHECK_BYTES) : 0);
	pack->failed = (bytes < SAVE_PACK_CHECK_BYTES);

	for (uint32_t i = 0; i < CODE_BYTES; i++) {
		pack->code = (pack->code << 8) | _byte_in(pack);
	}
}

void save_unpack_get(save_pack_t *pack, void *record, size_t bytes)
{
	uint8_t * const to = record;
	const uint32_t place = _place(pack, bytes);
	save_pack_work_t * const work = pack->work;
	uint32_t check = pack->check;
	uint32_t differed = 0;
	uint8_t before = 0;

	for (size_t i = 0; i < bytes; i++) {
		const uint32_t at = (place == NO_PLACE) ? (i % TREE_PLACES) : (place + i);
		const uint8_t last = (place == NO_PLACE) ? 0 : work->last[at];
		const uint32_t differs = _bit_get(pack, &work->same[at][differed]);
		uint8_t byte = last;

		if (differs != 0) {
			uint16_t * const tree = work->trees[_tree(i, before, last)];
			uint32_t node = 1;

			while (node < SAVE_PACK_TREE_NODES) {
				node = (node << 1) | _bit_get(pack, &tree[node]);
			}
			byte = node;
			if (place != NO_PLACE) {
				work->last[at] = byte;
			}
		}
		to[i] = byte;
		check = (check ^ byte) * CHECK_PRIME;
		differed = differs;
		before = byte;
	}
	pack->check = check;
}

bool save_unpack_end(save_pack_t *pack)
{
	// The decoder takes exactly the coder's bytes: fewer or more means the save was cut or isn't this one
	if (pack->failed || (pack->at != pack->room)) {
		return false;
	}

	uint32_t check = 0;

	for (uint32_t i = 0; i < SAVE_PACK_CHECK_BYTES; i++) {
		check = (check << 8) | pack->bytes[pack->room + i];
	}

	return check == pack->check;
}
