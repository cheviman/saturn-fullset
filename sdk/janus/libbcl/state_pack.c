/**
 *    Name:         state_pack.c
 *    Description:  See state_pack.h (#1259): context mixing over grids and records, and a range coder.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A byte goes as one answer, whether it is the one that came last after the same neighbours, and, when it isn't, as its
 *    eight bits. Each answer is foretold by TABLES tables, every one looking at other neighbours; their odds are weighed
 *    together by how right each has been in that piece, and a range coder takes the fewest bits those odds allow.
 *    That is how the context mixing compressors work (PAQ and those after it); the code is ours.
 *
 *    The time is the SH-2's memory's more than its arithmetic's, and that shaped it (measured on 74 states of a game,
 *    156 to 168 KB each; docs/decisions.md):
 *      - three tables. Seven for the first answer and four for the bits, as it was first written, gave the same size as
 *        these three with weights of their own for every two bits;
 *      - the entries of four bits lie together, in 32 bytes: two lines of the cache a table, not four;
 *      - an entry that is nearly certain is taken at its word, with nobody else asked: a third of the answers;
 *      - the tables of the odds' logits and back have 256 entries: 512 bytes each. 4096 gave nothing.
 *
 *    Everything is integers of a stated size, with no shift of a negative number and no long: the bytes are the same on
 *    every machine. Changing any constant here changes the format, and then STATE_PACK_MAGIC changes with it.
 */

#include <string.h>

#include "state_pack.h"

// The PC's tests build this file too, with MSVC on Windows.
#ifdef _MSC_VER
#define PACK_INLINE	static __forceinline
#define PACK_NOINLINE	static __declspec(noinline)
#else
#define PACK_INLINE	static inline __attribute__((always_inline))
#define PACK_NOINLINE	static __attribute__((noinline))
#endif

// "SP", the format's version in two digits.
#define STATE_PACK_MAGIC	0x53503031U
// The header's big-endian longs.
#define HEADER_MAGIC		0
#define HEADER_SIZE		4
#define HEADER_CRC		8	// CRC-32 of what follows it, to the last byte
#define HEADER_SUM		12	// of the state's bytes

#define TABLES			3
#define TABLE_BITS		14
#define TABLE_ENTRIES		(1U << TABLE_BITS)
#define TABLE_BYTES		(TABLE_ENTRIES * 2)
#define LAST_BITS		14
#define SEEN_BITS		11
// The pieces that have weights of their own; the next one shares the first one's.
#define PIECES			32
// Weights of the first answer inside a repeat, by how long it has gone on.
#define REPEATS			4
#define REPEAT_MOST		32
// The weights of a byte's bits: a set every two.
#define BIT_SETS		4

// An entry: the odds of a yes in its upper 12 bits, over 4096, and in the lower 4 how many times it was asked.
#define ODDS_BITS		12
#define ODDS_ONE		(1 << ODDS_BITS)
#define COUNT_MASK		15U
#define ENTRY_MOST		0xFFF0U
#define ENTRY_HALF		0x8000U
#define ENTRY_ROUND		8U
// An entry past this is sure enough of the first answer to be asked alone.
#define SURE_YES		0xFC0FU
// And this near to either end, of a bit.
#define SURE_BIT		0x100U
#define SURE_BIT_COUNT		4U

// A logit has 8 bits of fraction, from -8 to 8; in the table it is 8 times that.
#define LOGIT_LIMIT		2048
#define LOGIT_SCALE		8
#define CURVE_BITS		8
#define CURVE_ENTRIES		(1U << CURVE_BITS)
// A weight of 1 is 8192: the logits' table's 8 times and these 13 bits are the 16 that a product drops.
// They have no check of their own against 16 bits, which took 6 % of the time: in the 74 states none got past 1.6 of the 4
// there is room for. Data made to push one over (25 of 1200 streams) packs as right, up to 3 % larger.
#define WEIGHT_START		2458

#define RANGE_LOW		(1U << 24)
// 2^32 over the golden ratio.
#define HASH			0x9E3779B1U
// What tells the pieces apart in the tables, and the second half of a byte from the first.
#define PIECE_SALT		0x01000193U
#define HALF_SALT		(HASH * 3U)
#define GUESS_SALT		(HASH << 1)

#define SUM_START		1U
#define SUM_FACTOR		31U

struct state_pack {
	// The coder. Packing uses low, and unpacking code.
	uint32_t low;
	uint32_t range;
	uint32_t code;
	uint8_t *to;
	const uint8_t *from;
	const uint8_t *end;
	uint8_t *data;		// the first byte after the header, when it packs
	uint8_t *header;	// when it packs
	uint32_t size;		// when it unpacks: the header's
	uint32_t sum_wanted;
	uint32_t sum;
	uint32_t piece;
	uint32_t salt;
	bool packs;
	bool failed;
	int16_t logits[CURVE_ENTRIES];
	uint16_t curve[CURVE_ENTRIES];
	int16_t weights_first[PIECES + REPEATS][TABLES + 1];	// the last isn't used: a shift finds the set
	int16_t weights_bits[PIECES][BIT_SETS][TABLES + 1];
	uint16_t seen[1 << SEEN_BITS];
	uint8_t last[1 << LAST_BITS];
	uint16_t first[TABLES][TABLE_ENTRIES];
	uint16_t bits[TABLES][TABLE_ENTRIES];
};

// The work memory is taken from its first multiple of a cache line on: 32 bytes of entries are two lines, not three.
#define WORK_ALIGN		16U
typedef char _work_size_check[(sizeof(state_pack_t) + WORK_ALIGN <= STATE_PACK_WORK_SIZE) ? 1 : -1];

// 4096 / (1 + e^-x), x from -8 to 8 by halves.
#define CURVE_STEP		(LOGIT_LIMIT / 16)
static const uint16_t _curve_points[] = {
	1, 2, 4, 6, 10, 17, 27, 45, 74, 120, 194, 311, 488, 747, 1102, 1546, 2048, 2550, 2994, 3349, 3608, 3785, 3902, 3976,
	4022, 4051, 4069, 4079, 4086, 4090, 4092, 4094, 4095
};

// How much of the way to the answer an entry goes, over 65536, by how many times it was asked: 1 / (n + 1.5), and the
// last one stays.
static const uint16_t _shares[COUNT_MASK + 1] = {
	43690, 26214, 18724, 14564, 11916, 10082, 8738, 7710, 6898, 6242, 5698, 5242, 4854, 4520, 4228, 4228
};

// CRC-32 (IEEE 802.3, reflected) by half bytes.
static const uint32_t _crc_table[16] = {
	0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU, 0x76DC4190U, 0x6B6B51F4U, 0x4DB26158U, 0x5005713CU,
	0xEDB88320U, 0xF00F9344U, 0xD6D6A3E8U, 0xCB61B38CU, 0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U, 0xBDBDF21CU
};

static uint32_t
_crc_get(const uint8_t *bytes, uint32_t size)
{
	uint32_t crc = 0xFFFFFFFFU;

	for (uint32_t i = 0; i < size; i++) {
		crc ^= bytes[i];
		crc = (crc >> 4) ^ _crc_table[crc & 15];
		crc = (crc >> 4) ^ _crc_table[crc & 15];
	}
	return ~crc;
}

static void
_long_put(uint8_t *to, uint32_t value)
{
	to[0] = (uint8_t)(value >> 24);
	to[1] = (uint8_t)(value >> 16);
	to[2] = (uint8_t)(value >> 8);
	to[3] = (uint8_t)value;
}

static uint32_t
_long_get(const uint8_t *from)
{
	return ((uint32_t)from[0] << 24) | ((uint32_t)from[1] << 16) | ((uint32_t)from[2] << 8) | from[3];
}

// The odds of a logit from -LOGIT_LIMIT to LOGIT_LIMIT - 1, between the two points beside it.
static int32_t
_curve_get(int32_t logit)
{
	const uint32_t at = (uint32_t)(logit + LOGIT_LIMIT);
	const uint32_t point = at / CURVE_STEP;
	const uint32_t part = at % CURVE_STEP;

	return (int32_t)(((_curve_points[point] * (CURVE_STEP - part)) + (_curve_points[point + 1] * part)) / CURVE_STEP);
}

static state_pack_t *
_work_start(void *work)
{
	const uint32_t past = (uint32_t)((uintptr_t)work % WORK_ALIGN);
	state_pack_t * const pack = (state_pack_t *)((uint8_t *)work + ((WORK_ALIGN - past) % WORK_ALIGN));
	uint32_t next = 0;

	(void)memset(pack, 0, offsetof(state_pack_t, first));
	for (uint32_t t = 0; t < TABLES; t++) {
		for (uint32_t i = 0; i < TABLE_ENTRIES; i++) {
			pack->first[t][i] = ENTRY_HALF;
			pack->bits[t][i] = ENTRY_HALF;
		}
	}

	// The logit of the odds each entry begins at: the first whose odds get there.
	for (int32_t logit = 1 - LOGIT_LIMIT; logit < LOGIT_LIMIT; logit++) {
		const uint32_t odds = (uint32_t)_curve_get(logit);

		while ((next << (ODDS_BITS - CURVE_BITS)) <= odds) {
			pack->logits[next++] = (int16_t)(logit * LOGIT_SCALE);
		}
	}
	for (uint32_t i = 0; i < CURVE_ENTRIES; i++) {
		const int32_t step = (2 * LOGIT_LIMIT) / (int32_t)CURVE_ENTRIES;

		pack->curve[i] = (uint16_t)_curve_get(((int32_t)i * step) - LOGIT_LIMIT + (step / 2));
	}

	for (uint32_t t = 0; t < TABLES; t++) {
		for (uint32_t i = 0; i < (PIECES + REPEATS); i++) {
			pack->weights_first[i][t] = WEIGHT_START;
		}
		for (uint32_t i = 0; i < PIECES; i++) {
			for (uint32_t set = 0; set < BIT_SETS; set++) {
				pack->weights_bits[i][set][t] = WEIGHT_START;
			}
		}
	}
	pack->range = 0xFFFFFFFFU;
	pack->sum = SUM_START;
	return pack;
}

// Adds one to the packed number, when its part still in low has gone past 32 bits. It never reaches the header: the
// whole number is under 1.
static void
_carry_add(state_pack_t *pack)
{
	uint8_t *at = pack->to;

	while (at != pack->data) {
		at--;
		*at = (uint8_t)(*at + 1);
		if (*at != 0) {
			break;
		}
	}
}

PACK_NOINLINE void
_bytes_put(state_pack_t *pack)
{
	do {
		if (pack->to == pack->end) {
			pack->failed = true;
		} else {
			*pack->to++ = (uint8_t)(pack->low >> 24);
		}
		pack->low <<= 8;
		pack->range <<= 8;
	} while (pack->range < RANGE_LOW);
}

// The packed number goes on with zeros past its end.
PACK_INLINE void
_byte_take(state_pack_t *pack)
{
	pack->code <<= 8;
	if (pack->from != pack->end) {
		pack->code |= *pack->from++;
	}
}

PACK_NOINLINE void
_bytes_take(state_pack_t *pack)
{
	do {
		_byte_take(pack);
		pack->range <<= 8;
	} while (pack->range < RANGE_LOW);
}

// An answer through the coder, odds of a yes from 1 to 4095. When it packs, bit is the answer; either way it is returned.
PACK_INLINE uint32_t
_answer_code(state_pack_t *pack, bool packs, uint32_t odds, uint32_t bit)
{
	const uint32_t bound = (pack->range >> ODDS_BITS) * odds;

	if (packs) {
		if (bit != 0) {
			pack->range = bound;
		} else {
			const uint32_t low = pack->low + bound;

			if (low < bound) {
				_carry_add(pack);
			}
			pack->low = low;
			pack->range -= bound;
		}
		if (pack->range < RANGE_LOW) {
			_bytes_put(pack);
		}
	} else {
		if (pack->code < bound) {
			pack->range = bound;
			bit = 1;
		} else {
			pack->code -= bound;
			pack->range -= bound;
			bit = 0;
		}
		if (pack->range < RANGE_LOW) {
			_bytes_take(pack);
		}
	}
	return bit;
}

// The upper half of a long, with its sign: one instruction in the SH-2, that shifts right by 1 where a sign matters.
PACK_INLINE int32_t
_half_get(int32_t value)
{
	return (int16_t)((uint32_t)value >> 16);
}

// What an entry is after an answer. Its odds go to an end by the same steps for a yes and for a no, and never past 16 and
// 65520, so that no odds are 0 (the test walks every entry there can be).
PACK_INLINE uint16_t
_entry_learn(uint32_t entry, uint32_t bit)
{
	const uint32_t count = entry & COUNT_MASK;
	const uint32_t share = _shares[count];
	const uint32_t next = (count < COUNT_MASK) ? (count + 1) : count;
	uint32_t left = (bit != 0) ? (ENTRY_MOST - (entry - count)) : (entry - count);

	// 16 by 16 bits, without sign: MULU.W.
	left -= ((uint32_t)(uint16_t)left * (uint16_t)share) >> 16;
	left = (left + ENTRY_ROUND) & ~COUNT_MASK;
	return (uint16_t)(((bit != 0) ? (ENTRY_MOST - left) : left) + next);
}

// The wrap of a weight past 16 bits is the same on every compiler this is built with: GCC, Clang and MSVC.
PACK_INLINE int16_t
_weight_learn(int32_t weight, int32_t logit, int32_t error)
{
	weight += _half_get((logit * error) + 0x8000);
	return (int16_t)weight;
}

// An answer with the three tables asked.
PACK_INLINE uint32_t
_mixed_code(state_pack_t *pack, bool packs, uint16_t *entry0, uint16_t *entry1, uint16_t *entry2, int16_t *weights,
    uint32_t bit)
{
	const uint32_t value0 = *entry0;
	const uint32_t value1 = *entry1;
	const uint32_t value2 = *entry2;
	const int32_t logit0 = pack->logits[value0 >> (16 - CURVE_BITS)];
	const int32_t logit1 = pack->logits[value1 >> (16 - CURVE_BITS)];
	const int32_t logit2 = pack->logits[value2 >> (16 - CURVE_BITS)];
	int32_t logit = _half_get((weights[0] * logit0) + (weights[1] * logit1) + (weights[2] * logit2));

	if (logit >= LOGIT_LIMIT) {
		logit = LOGIT_LIMIT - 1;
	} else if (logit < -LOGIT_LIMIT) {
		logit = -LOGIT_LIMIT;
	}

	const int32_t odds = pack->curve[(uint32_t)(logit + LOGIT_LIMIT) / ((2 * LOGIT_LIMIT) / CURVE_ENTRIES)];

	bit = _answer_code(pack, packs, (uint32_t)odds, bit);

	const int32_t error = ((bit != 0) ? ODDS_ONE : 0) - odds;

	weights[0] = _weight_learn(weights[0], logit0, error);
	weights[1] = _weight_learn(weights[1], logit1, error);
	weights[2] = _weight_learn(weights[2], logit2, error);
	*entry0 = _entry_learn(value0, bit);
	*entry1 = _entry_learn(value1, bit);
	*entry2 = _entry_learn(value2, bit);
	return bit;
}

// The entry of a hash in a table, and the first of the 16 that four bits have: node 1 to 15, 0 isn't used.
PACK_INLINE uint16_t *
_entry_get(uint16_t *table, uint32_t hash)
{
	return (uint16_t *)((uint8_t *)table + ((hash >> 16) & (TABLE_BYTES - 2U)));
}

PACK_INLINE uint16_t *
_nodes_get(uint16_t *table, uint32_t hash)
{
	return (uint16_t *)((uint8_t *)table + ((hash >> 16) & (TABLE_BYTES - 32U)));
}

// One byte. The neighbours are what each table looks at; the first one also says which byte is to be expected.
PACK_INLINE uint32_t
_byte_code(state_pack_t *pack, bool packs, uint32_t near0, uint32_t near1, uint32_t near2, int16_t *weights,
    uint32_t byte)
{
	const uint32_t salt = pack->salt;
	uint32_t hash0 = (near0 + salt) * HASH;
	uint8_t * const last = &pack->last[hash0 >> (32 - LAST_BITS)];
	const uint32_t guess = *last;
	const uint32_t guess_hash = (guess + 1) * GUESS_SALT;
	uint16_t * const entry = _entry_get(pack->first[0], hash0 + guess_hash);
	uint32_t hash1;
	uint32_t hash2;
	uint32_t same;

	if (*entry >= SURE_YES) {
		same = _answer_code(pack, packs, (uint32_t)*entry >> (16 - ODDS_BITS), byte == guess);
		*entry = _entry_learn(*entry, same);
		if (same != 0) {
			return guess;
		}
		hash1 = (near1 + salt) * HASH;
		hash2 = (near2 + salt) * HASH;
	} else {
		hash1 = (near1 + salt) * HASH;
		hash2 = (near2 + salt) * HASH;
		same = _mixed_code(pack, packs, entry, _entry_get(pack->first[1], hash1 + guess_hash),
		    _entry_get(pack->first[2], hash2 + guess_hash), weights, byte == guess);
		if (same != 0) {
			return guess;
		}
	}

	int16_t *weights_bits = pack->weights_bits[pack->piece][0];
	uint32_t upper = 0;

	// The bits come off the top.
	byte <<= 24;
	for (uint32_t half = 0;; half++) {
		uint16_t * const nodes0 = _nodes_get(pack->bits[0], hash0);
		uint16_t * const nodes1 = _nodes_get(pack->bits[1], hash1);
		uint16_t * const nodes2 = _nodes_get(pack->bits[2], hash2);
		uint32_t node = 1;

		for (uint32_t k = 0; k < 4; k++) {
			const uint32_t value = nodes1[node];
			uint32_t bit = byte >> 31;

			// One comparison for both ends.
			if ((value - SURE_BIT) >= (ENTRY_MOST - (2 * SURE_BIT)) && (value & COUNT_MASK) >= SURE_BIT_COUNT) {
				bit = _answer_code(pack, packs, value >> (16 - ODDS_BITS), bit);
				nodes1[node] = _entry_learn(value, bit);
			} else {
				bit = _mixed_code(pack, packs, &nodes0[node], &nodes1[node], &nodes2[node], weights_bits, bit);
			}
			byte <<= 1;
			node = (node << 1) | bit;
			weights_bits += (k & 1) * (TABLES + 1);
		}
		if (half != 0) {
			byte = ((upper & 15) << 4) | (node & 15);
			break;
		}
		upper = node;
		hash0 = (hash0 + (node * HALF_SALT)) * HASH;
		hash1 = (hash1 + (node * HALF_SALT)) * HASH;
		hash2 = (hash2 + (node * HALF_SALT)) * HASH;
	}
	*last = (uint8_t)byte;
	return byte;
}

static void
_piece_end(state_pack_t *pack, uint32_t sum)
{
	pack->sum = sum;
	pack->piece = (pack->piece + 1) % PIECES;
	pack->salt += PIECE_SALT;
}

PACK_INLINE uint32_t
_cell_step_get(const state_pack_grid_t *grid)
{
	return (grid->cell_step != 0) ? grid->cell_step : 1;
}

PACK_INLINE uint32_t
_row_step_get(const state_pack_grid_t *grid)
{
	return (grid->row_step != 0) ? grid->row_step : (grid->width * _cell_step_get(grid));
}

static bool
_grid_valid(const state_pack_grid_t *grid)
{
	return grid != NULL && grid->cells != NULL && grid->width != 0 && grid->height != 0;
}

// The other grids of one: how many, or -1 if one of them can't be.
static int32_t
_others_count(const state_pack_grid_t *grid)
{
	int32_t count = 0;

	while (count < STATE_PACK_OTHERS_MAX && grid->others[count] != NULL) {
		const state_pack_grid_t * const other = grid->others[count];

		if (!_grid_valid(other) || (other->width % grid->width) != 0 || (other->height % grid->height) != 0) {
			return -1;
		}
		count++;
	}
	return count;
}

PACK_INLINE void
_grid_code(state_pack_t *pack, bool packs, const state_pack_grid_t *grid, bool amounts, uint32_t count)
{
	const uint32_t cell_step = _cell_step_get(grid);
	const uint32_t row_step = _row_step_get(grid);
	int16_t * const weights = pack->weights_first[pack->piece];
	uint32_t sum = pack->sum;

	for (uint32_t row = 0; row < grid->height; row++) {
		uint8_t *at = grid->cells + (row * row_step);
		// Not read in the first row.
		const uint8_t *above = (row != 0) ? (at - row_step) : at;
		const uint8_t *there[STATE_PACK_OTHERS_MAX] = { NULL, NULL, NULL };
		uint32_t there_step[STATE_PACK_OTHERS_MAX] = { 0, 0, 0 };
		uint32_t left = 0;
		uint32_t corner = 0;

		for (uint32_t i = 0; i < count; i++) {
			const state_pack_grid_t * const other = grid->others[i];

			there[i] = other->cells + (row * (other->height / grid->height) * _row_step_get(other));
			there_step[i] = (uint32_t)(other->width / grid->width) * _cell_step_get(other);
		}
		for (uint32_t column = 0; column < grid->width; column++) {
			const uint32_t up = (row != 0) ? *above : 0;
			uint32_t near0;
			uint32_t near1;
			uint32_t near2 = 0;

			if (count > 0) {
				near2 = *there[0];
				there[0] += there_step[0];
			}
			if (amounts) {
				// Where the slope of the three goes, their level, and the other grid.
				const int32_t slope = (int32_t)(left + up) - (int32_t)corner;

				near0 = (slope < 0) ? 0 : ((slope > 255) ? 255 : (uint32_t)slope);
				near1 = (left + up + 1) >> 2;
			} else {
				near0 = left | (up << 8) | (corner << 16);
				near1 = near2;
				if (count > 1) {
					near1 |= (uint32_t)*there[1] << 8;
					there[1] += there_step[1];
				}
				if (count > 2) {
					near1 |= (uint32_t)*there[2] << 16;
					there[2] += there_step[2];
				}
				near2 |= up << 8;
			}

			const uint32_t byte = _byte_code(pack, packs, near0, near1, near2, weights, *at);

			if (!packs) {
				*at = (uint8_t)byte;
			}
			sum = (sum * SUM_FACTOR) + byte;
			corner = up;
			left = byte;
			at += cell_step;
			above += cell_step;
		}
	}
	_piece_end(pack, sum);
}

PACK_INLINE void
_records_code(state_pack_t *pack, bool packs, uint8_t *records, uint32_t size, uint32_t record_size, uint32_t flip)
{
	int16_t * const weights_piece = pack->weights_first[pack->piece];
	uint32_t sum = pack->sum;
	uint32_t column = 0;
	uint32_t one = 0;	// the byte before, and the two before it
	uint32_t two = 0;
	uint32_t three = 0;
	uint32_t match = 0;	// where the same three bytes came before; 0 for nowhere
	uint32_t length = 0;	// for how long they have been the same

	(void)memset(pack->seen, 0, sizeof pack->seen);
	// records[i ^ flip] is the table's byte i as the console has it.
	for (uint32_t i = 0; i < size; i++) {
		const uint32_t up = (i >= record_size) ? records[(i - record_size) ^ flip] : 0;
		int16_t *weights = weights_piece;
		uint32_t near0;

		if (i > 2) {
			uint16_t * const seen =
			    &pack->seen[((one | (two << 8) | (three << 16)) * HASH) >> (32 - SEEN_BITS)];

			if (match == 0 || records[(match - 1) ^ flip] != one) {
				// Its lower 16 bits: past 64 KB it is a place before this one all the same, and what is there is
				// compared.
				match = *seen;
				length = 0;
				while (length < REPEAT_MOST && match > length &&
				    records[(match - 1 - length) ^ flip] == records[(i - 1 - length) ^ flip]) {
					length++;
				}
				if (length == 0) {
					match = 0;
				}
			}
			*seen = (uint16_t)i;
		}
		if (match != 0) {
			near0 = records[match ^ flip] | (1U << 17);
			weights = pack->weights_first[PIECES + ((length < 4) ? 0 : ((length < 8) ? 1 : ((length < 16) ? 2 : 3)))];
		} else {
			near0 = one | (two << 8) | (1U << 16);
		}

		const uint32_t byte = _byte_code(pack, packs, near0, up | (one << 8), column, weights, records[i ^ flip]);

		if (!packs) {
			records[i ^ flip] = (uint8_t)byte;
		}
		sum = (sum * SUM_FACTOR) + byte;
		three = two;
		two = one;
		one = byte;
		column++;
		if (column == record_size) {
			column = 0;
		}
		if (match != 0) {
			match++;
			length++;
		}
	}
	_piece_end(pack, sum);
}

state_pack_t *
state_pack_write_start(void *work, void *to, size_t room)
{
	if (work == NULL || to == NULL || room < STATE_PACK_HEADER_SIZE) {
		return NULL;
	}

	state_pack_t * const pack = _work_start(work);

	pack->packs = true;
	pack->header = to;
	pack->data = pack->header + STATE_PACK_HEADER_SIZE;
	pack->to = pack->data;
	pack->end = pack->header + room;
	return pack;
}

state_pack_t *
state_pack_read_start(void *work, const void *from, size_t size)
{
	const uint8_t * const header = from;

	if (work == NULL || from == NULL || size < STATE_PACK_HEADER_SIZE ||
	    _long_get(header + HEADER_MAGIC) != STATE_PACK_MAGIC) {
		return NULL;
	}

	const uint32_t packed = _long_get(header + HEADER_SIZE);

	if (packed < STATE_PACK_HEADER_SIZE || packed > size ||
	    _crc_get(header + HEADER_SUM, packed - HEADER_SUM) != _long_get(header + HEADER_CRC)) {
		return NULL;
	}

	state_pack_t * const pack = _work_start(work);

	pack->from = header + STATE_PACK_HEADER_SIZE;
	pack->end = header + packed;
	pack->size = packed;
	pack->sum_wanted = _long_get(header + HEADER_SUM);
	for (uint32_t i = 0; i < 4; i++) {
		_byte_take(pack);
	}
	return pack;
}

void
state_pack_grid_code(state_pack_t *pack, const state_pack_grid_t *grid)
{
	if (pack == NULL || pack->failed) {
		return;
	}

	const int32_t count = _grid_valid(grid) ? _others_count(grid) : -1;

	if (count < 0) {
		pack->failed = true;
		return;
	}

	const bool amounts = (grid->type == STATE_PACK_CELLS_AMOUNTS);

	// A loop for each: what doesn't change from a byte to the next isn't asked again.
	if (pack->packs) {
		if (amounts) {
			_grid_code(pack, true, grid, true, (uint32_t)count);
		} else {
			_grid_code(pack, true, grid, false, (uint32_t)count);
		}
	} else {
		if (amounts) {
			_grid_code(pack, false, grid, true, (uint32_t)count);
		} else {
			_grid_code(pack, false, grid, false, (uint32_t)count);
		}
	}
}

void
state_pack_records_code(state_pack_t *pack, void *records, size_t size, uint32_t record_size, uint32_t value_size)
{
	if (pack == NULL || pack->failed || size == 0) {
		return;
	}
	if (records == NULL || record_size == 0 || (value_size != 1 && value_size != 2 && value_size != 4) ||
	    (size % value_size) != 0) {
		pack->failed = true;
		return;
	}

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
	const uint32_t flip = 0;
#else
	const uint32_t flip = value_size - 1;
#endif

	if (pack->packs) {
		_records_code(pack, true, records, (uint32_t)size, record_size, flip);
	} else {
		_records_code(pack, false, records, (uint32_t)size, record_size, flip);
	}
}

size_t
state_pack_end(state_pack_t *pack)
{
	if (pack == NULL) {
		return 0;
	}
	if (!pack->packs) {
		return (pack->failed || pack->sum != pack->sum_wanted) ? 0 : pack->size;
	}

	// Any number from low up to range more is the state: the one whose lower three bytes are 0, that aren't written.
	const uint32_t last = pack->low + (RANGE_LOW - 1);

	if (last < pack->low) {
		_carry_add(pack);
	}
	if (pack->to == pack->end) {
		pack->failed = true;
	}
	if (pack->failed) {
		return 0;
	}
	*pack->to++ = (uint8_t)(last >> 24);

	const uint32_t size = (uint32_t)(pack->to - pack->header);

	_long_put(pack->header + HEADER_MAGIC, STATE_PACK_MAGIC);
	_long_put(pack->header + HEADER_SIZE, size);
	_long_put(pack->header + HEADER_SUM, pack->sum);
	_long_put(pack->header + HEADER_CRC, _crc_get(pack->header + HEADER_SUM, size - HEADER_SUM));
	return size;
}
