/**
 *    Name:         state_pack_test.c
 *    Description:  libbcl's packers on the PC (#1259): the state packer over pieces of every shape, damaged and cut
 *                  inputs, rooms too small and descriptions that aren't the packer's; and bcl_lz4_compress()'s blocks through
 *                  bcl_lz4_decompress() and LZ4_decompress_safe().
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    state_pack_test [--control]: the control changes one byte of what was unpacked, and the test must fail.
 *    state_pack_test --write <folder>: state_make.h's state packed whole (whole.bin), its map alone (map.bin) and the
 *    map as an LZ4 block (map.lz4), which state_pack.py holds to the console's, byte by byte.
 *    state_pack_test --read <whole> <map> <lz4>: unpacks what the console packed, and compares it with the state.
 *
 *    Each input is an allocation of its own size, so that a build with a sanitizer (-fsanitize=address) sees a read past
 *    it. state_pack.c is compiled in here, for its table of entries and its CRC.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bcl.h"
#include "lz4/lz4.h"
#include "state_pack.c"
#include "state_make.h"

#define SEED			1259
#define SHAPES			400
#define STREAMS			300
#define LZ4_CASES		20000
#define GUARD			64
#define GUARD_BYTE		0xA5

// What state_make.h's state gives, on every machine: another number is another format, that can't read the saves of the
// one before. It changes with STATE_PACK_MAGIC, never alone.
#define WHOLE_CRC		0xD7985F77U
#define MAP_LZ4_CRC		0x8B96B86AU

static uint32_t _work[(STATE_PACK_WORK_SIZE / 4) + 4];
static uint16_t _lz4_work[BCL_LZ4_COMPRESS_WORK_SIZE / 2];
static uint8_t _packed[BCL_LZ4_COMPRESS_BOUND(sizeof(state_t))];
static state_t _state;
static state_t _back;
static int _failed;
static int _control;

static void
_check(int ok, const char *what)
{
	if (!ok) {
		_failed++;
		printf("FAIL: %s\n", what);
	}
}

// A copy with nothing after it.
static uint8_t *
_exact(const uint8_t *bytes, size_t size)
{
	uint8_t * const copy = malloc((size != 0) ? size : 1);

	if (copy == NULL) {
		abort();
	}
	(void)memcpy(copy, bytes, size);
	return copy;
}

static size_t
_state_pack(state_t *state, bool whole, uint8_t *to, size_t room)
{
	state_pack_t * const pack = state_pack_write_start(_work, to, room);

	state_code(pack, state, whole);
	return state_pack_end(pack);
}

static size_t
_state_unpack(const uint8_t *from, size_t size, bool whole, state_t *state)
{
	state_pack_t * const pack = state_pack_read_start(_work, from, size);

	state_code(pack, state, whole);
	return state_pack_end(pack);
}

// Every entry there can be, from the first one on: its odds must be some the coder takes.
static void
_entries_check(void)
{
	static uint8_t known[65536];
	static uint16_t queue[65536];
	uint32_t first = 0;
	uint32_t count = 1;
	int ok = 1;

	queue[0] = ENTRY_HALF;
	known[ENTRY_HALF] = 1;
	while (first < count) {
		const uint32_t entry = queue[first++];

		ok &= (entry >> (16 - ODDS_BITS)) >= 1 && (entry >> (16 - ODDS_BITS)) < ODDS_ONE;
		for (uint32_t bit = 0; bit < 2; bit++) {
			const uint16_t next = _entry_learn(entry, bit);

			if (!known[next]) {
				known[next] = 1;
				queue[count++] = next;
			}
		}
	}
	_check(ok, "an entry's odds are 0 or 1");
	(void)_work_start(_work);
	for (uint32_t i = 0; i < CURVE_ENTRIES; i++) {
		const uint32_t odds = ((state_pack_t *)(((uintptr_t)_work + 15) & ~(uintptr_t)15))->curve[i];

		ok &= odds >= 1 && odds < ODDS_ONE;
	}
	_check(ok, "the curve's odds are 0 or 1");
	printf("entries: %u reached\n", count);
}

static void
_whole_check(void)
{
	state_t * const before = malloc(sizeof *before);
	const size_t size = _state_pack(&_state, true, _packed, sizeof _packed);
	uint8_t *input;

	if (before == NULL) {
		abort();
	}
	state_make(before, SEED);
	_check(size != 0, "the state doesn't pack");
	_check(memcmp(before, &_state, sizeof _state) == 0, "packing changes the state");
	free(before);

	input = _exact(_packed, size);
	_check(_state_unpack(input, size, true, &_back) == size, "the state doesn't unpack");
	if (_control) {
		_back.zone[1000] ^= 1;
	}
	_check(memcmp(&_back, &_state, sizeof _state) == 0, "the state unpacks to another");
	free(input);

	// The work at any address, and more bytes than the packed ones.
	_packed[size] = 0x55;
	state_pack_t * const pack = state_pack_read_start((uint8_t *)_work + 5, _packed, size + 1);

	(void)memset(&_back, 0, sizeof _back);
	state_code(pack, &_back, true);
	_check(state_pack_end(pack) == size && memcmp(&_back, &_state, sizeof _state) == 0,
	    "with the work out of line the state unpacks to another");

	const uint32_t crc = _crc_get(_packed, (uint32_t)size);

	_check(crc == WHOLE_CRC, "the format has changed (WHOLE_CRC)");
	printf("whole: %u bytes of %u, CRC-32 %08x\n", (unsigned)size, (unsigned)sizeof _state, (unsigned)crc);
}

// A small state for what is tried thousands of times.
typedef struct {
	uint8_t grid[24 * 16];
	uint8_t fine[48 * 32];
	uint8_t bytes[96];
} small_t;

static void
_small_code(state_pack_t *pack, small_t *small)
{
	const state_pack_grid_t fine = { .cells = small->fine, .width = 48, .height = 32 };
	const state_pack_grid_t grid = { .cells = small->grid, .width = 24, .height = 16, .others = { &fine } };

	state_pack_grid_code(pack, &fine);
	state_pack_grid_code(pack, &grid);
	state_pack_records_code(pack, small->bytes, sizeof small->bytes, 8, 4);
}

static void
_small_make(small_t *small)
{
	for (uint32_t i = 0; i < sizeof small->fine; i++) {
		small->fine[i] = (uint8_t)((_make_random(6) == 0) ? _make_random(5) : ((i > 0) ? small->fine[i - 1] : 0));
	}
	for (uint32_t i = 0; i < sizeof small->grid; i++) {
		small->grid[i] = (uint8_t)(small->fine[((i / 24) * 96) + ((i % 24) * 2)] + (_make_random(9) == 0));
	}
	for (uint32_t i = 0; i < sizeof small->bytes; i++) {
		small->bytes[i] = (uint8_t)((i % 8) * 3 + _make_random(2));
	}
}

static void
_damage_check(void)
{
	static small_t small;
	static small_t back;
	static small_t zero;
	static uint8_t room[4096 + GUARD];
	uint32_t taken = 0;
	uint32_t written = 0;
	uint32_t past = 0;
	uint32_t fitted = 0;

	_small_make(&small);

	state_pack_t *pack = state_pack_write_start(_work, room, 4096);

	_small_code(pack, &small);

	const size_t size = state_pack_end(pack);
	uint8_t * const input = _exact(room, size);

	_check(size != 0, "the small state doesn't pack");

	// Each bit changed, and each cut: refused with nothing written.
	for (uint32_t i = 0; i < (size * 8); i++) {
		input[i / 8] ^= (uint8_t)(1U << (i % 8));
		pack = state_pack_read_start(_work, input, size);
		_small_code(pack, &back);
		taken += state_pack_end(pack) != 0;
		input[i / 8] ^= (uint8_t)(1U << (i % 8));
	}
	for (uint32_t cut = 0; cut < size; cut++) {
		uint8_t * const part = _exact(room, cut);

		pack = state_pack_read_start(_work, part, cut);
		_small_code(pack, &back);
		taken += state_pack_end(pack) != 0;
		free(part);
	}
	written = (uint32_t)memcmp(&back, &zero, sizeof back);
	_check(taken == 0, "a damaged state is taken");
	_check(written == 0, "a damaged state is written before it is refused");

	// Bytes at random with a CRC that says they are right: they must end, inside the state and the input.
	taken = 0;
	for (uint32_t n = 0; n < STREAMS; n++) {
		const uint32_t bytes = STATE_PACK_HEADER_SIZE + _make_random(300);
		uint8_t * const stream = malloc(bytes);

		if (stream == NULL) {
			abort();
		}
		for (uint32_t i = 0; i < bytes; i++) {
			stream[i] = (uint8_t)_make_random(256);
		}
		_long_put(stream, STATE_PACK_MAGIC);
		_long_put(stream + HEADER_SIZE, bytes);
		_long_put(stream + HEADER_CRC, _crc_get(stream + HEADER_SUM, bytes - HEADER_SUM));
		pack = state_pack_read_start(_work, stream, bytes);
		_check(pack != NULL, "the CRC of the bytes at random isn't the one they say");
		_small_code(pack, &back);
		taken += state_pack_end(pack) != 0;
		free(stream);
	}
	_check(taken == 0, "bytes at random are taken for a state");

	// Every room: the whole state or 0, and nothing past it.
	for (uint32_t bytes = 0; bytes <= (size + 8); bytes++) {
		(void)memset(room, GUARD_BYTE, sizeof room);
		pack = state_pack_write_start(_work, room, bytes);
		_small_code(pack, &small);

		const size_t got = state_pack_end(pack);

		for (uint32_t i = 0; i < GUARD; i++) {
			past += room[bytes + i] != GUARD_BYTE;
		}
		_check(got == 0 || (got == size && memcmp(room, input, size) == 0), "a room gives another packed state");
		fitted += got != 0;
	}
	_check(past == 0, "packing writes past its room");
	_check(fitted == 9, "a room that is enough isn't, or the other way");

	// Read as other pieces than the ones packed.
	const state_pack_grid_t other = { .cells = back.fine, .width = 32, .height = 48 };

	pack = state_pack_read_start(_work, input, size);
	state_pack_grid_code(pack, &other);
	_check(state_pack_end(pack) == 0, "a state is taken as another one's");

	// Descriptions that can't be.
	const state_pack_grid_t half = { .cells = small.grid, .width = 24, .height = 16 };
	const state_pack_grid_t wrong[] = {
		{ .cells = NULL, .width = 4, .height = 4 },
		{ .cells = small.fine, .width = 0, .height = 4 },
		{ .cells = small.fine, .width = 48, .height = 32, .others = { &half } }
	};

	for (uint32_t i = 0; i < 3; i++) {
		pack = state_pack_write_start(_work, room, 4096);
		state_pack_grid_code(pack, &wrong[i]);
		_check(state_pack_end(pack) == 0, "a grid that can't be is packed");
	}
	pack = state_pack_write_start(_work, room, 4096);
	state_pack_records_code(pack, small.bytes, 95, 8, 4);
	_check(state_pack_end(pack) == 0, "records that can't be are packed");
	_check(state_pack_end(NULL) == 0, "no state at all ends well");
	free(input);
	printf("damage: %u bytes, every bit, cut and room; %u streams at random\n", (unsigned)size, STREAMS);
}

// Grids and records of any shape, steps between cells and rows, and noise.
static void
_shapes_check(void)
{
	static uint8_t first[64 * 1024];
	static uint8_t second[64 * 1024];
	static uint8_t first_back[64 * 1024];
	static uint8_t second_back[64 * 1024];
	uint32_t bad = 0;

	for (uint32_t n = 0; n < SHAPES; n++) {
		const uint32_t noise = 1 + _make_random(256);
		state_pack_grid_t grid = {
			.cells = first, .width = (uint16_t)(1 + _make_random(40)), .height = (uint16_t)(1 + _make_random(40)),
			.cell_step = _make_random(3), .type = (state_pack_cells_t)_make_random(2)
		};
		state_pack_grid_t finer = {
			.cells = second, .width = (uint16_t)(grid.width * (1 + _make_random(3))),
			.height = (uint16_t)(grid.height * (1 + _make_random(3)))
		};
		const uint32_t value = 1U << _make_random(3);
		const uint32_t record = 1 + _make_random(40);
		const uint32_t bytes = _make_random(600) * value;
		const uint32_t others = _make_random(4);

		if (_make_random(2) != 0) {
			grid.row_step = (grid.width * 2U) + _make_random(9);
		}
		for (uint32_t i = 0; i < others; i++) {
			grid.others[i] = &finer;
		}
		for (uint32_t i = 0; i < sizeof first; i++) {
			first[i] = (uint8_t)_make_random(noise);
			second[i] = (uint8_t)_make_random(noise);
		}
		(void)memcpy(first_back, first, sizeof first);
		(void)memcpy(second_back, second, sizeof second);

		state_pack_t *pack = state_pack_write_start(_work, _packed, sizeof _packed);

		state_pack_grid_code(pack, &finer);
		state_pack_grid_code(pack, &grid);
		state_pack_records_code(pack, second + (32 * 1024), bytes, record, value);

		const size_t size = state_pack_end(pack);
		uint8_t * const input = _exact(_packed, size);

		bad += size == 0;
		// What is between the cells isn't the grid's: it stays, so only the cells are cleared.
		for (uint32_t row = 0; row < grid.height; row++) {
			for (uint32_t column = 0; column < grid.width; column++) {
				first[(row * _row_step_get(&grid)) + (column * _cell_step_get(&grid))] ^= 0xFF;
			}
		}
		(void)memset(second, 0, (size_t)finer.width * finer.height);
		(void)memset(second + (32 * 1024), 0, bytes);
		pack = state_pack_read_start(_work, input, size);
		state_pack_grid_code(pack, &finer);
		state_pack_grid_code(pack, &grid);
		state_pack_records_code(pack, second + (32 * 1024), bytes, record, value);
		bad += state_pack_end(pack) != size;
		bad += memcmp(first, first_back, sizeof first) != 0 || memcmp(second, second_back, sizeof second) != 0;
		free(input);
	}
	_check(bad == 0, "a shape unpacks to another");

	// Past 64 KB of records, where a repeat's place is kept by its lower 16 bits.
	state_pack_t *pack = state_pack_write_start(_work, _packed, sizeof _packed);

	state_pack_records_code(pack, &_state, sizeof _state, 128, 1);

	const size_t size = state_pack_end(pack);

	(void)memset(&_back, 0, sizeof _back);
	pack = state_pack_read_start(_work, _packed, size);
	state_pack_records_code(pack, &_back, sizeof _back, 128, 1);
	_check(size != 0 && state_pack_end(pack) == size && memcmp(&_back, &_state, sizeof _state) == 0,
	    "a table past 64 KB unpacks to another");

	// Numbers of 2 and 4 bytes pack as the console's bytes do.
	uint32_t values[64];
	uint8_t bytes[sizeof values];
	uint8_t other[1024];

	for (uint32_t i = 0; i < 64; i++) {
		values[i] = (_make_random(65536) << 16) | _make_random(65536);
		_long_put(&bytes[i * 4], values[i]);
	}
	pack = state_pack_write_start(_work, _packed, sizeof _packed);
	state_pack_records_code(pack, values, sizeof values, 8, 4);

	const size_t values_size = state_pack_end(pack);

	pack = state_pack_write_start(_work, other, sizeof other);
	state_pack_records_code(pack, bytes, sizeof bytes, 8, 1);
	_check(state_pack_end(pack) == values_size && values_size != 0 && memcmp(_packed, other, values_size) == 0,
	    "the byte order changes what is packed");
	printf("shapes: %u, and tables\n", SHAPES);
}

static void
_lz4_check(void)
{
	static uint8_t data[8192];
	static uint8_t back[sizeof(state_t)];
	static uint8_t block[BCL_LZ4_COMPRESS_BOUND(8192) + GUARD];
	uint32_t bad = 0;
	uint32_t past = 0;

	for (uint32_t n = 0; n < LZ4_CASES; n++) {
		const uint32_t size = (n < 64) ? n : _make_random((n % 16 == 0) ? sizeof data : 400);
		const uint32_t noise = 1 + _make_random((n % 3 == 0) ? 256 : 4);

		for (uint32_t i = 0; i < size; i++) {
			data[i] = (uint8_t)((i > 20 && _make_random(5) != 0) ? data[i - 1 - _make_random(3)] : _make_random(noise));
		}

		uint8_t * const input = _exact(data, size);
		const int32_t packed = bcl_lz4_compress(input, block, size, BCL_LZ4_COMPRESS_BOUND(size), _lz4_work);

		bad += packed <= 0;
		if (packed > 0) {
			uint8_t * const exact = _exact(block, (size_t)packed);

			bad += bcl_lz4_decompress(exact, back, (uint32_t)packed, size) != (int32_t)size ||
			    memcmp(back, data, size) != 0;
			bad += LZ4_decompress_safe((const char *)exact, (char *)back, packed, (int)size) != (int)size ||
			    memcmp(back, data, size) != 0;
			free(exact);

			// Its own size is enough, a byte less isn't, and any less writes nothing past it.
			const uint32_t less = _make_random((uint32_t)packed);

			(void)memset(block, GUARD_BYTE, sizeof block);
			bad += bcl_lz4_compress(input, block, size, less, _lz4_work) != -1;
			for (uint32_t i = 0; i < GUARD; i++) {
				past += block[less + i] != GUARD_BYTE;
			}
			bad += bcl_lz4_compress(input, block, size, (uint32_t)packed - 1, _lz4_work) != -1;
			bad += bcl_lz4_compress(input, block, size, (uint32_t)packed, _lz4_work) != packed;
		}
		free(input);
	}
	_check(bad == 0, "an LZ4 block unpacks to another");
	_check(past == 0, "an LZ4 block goes past its room");

	const int32_t size = bcl_lz4_compress(&_state, _packed, sizeof _state, sizeof _packed, _lz4_work);

	_check(size > 0 && bcl_lz4_decompress(_packed, back, (uint32_t)size, sizeof back) == (int32_t)sizeof back &&
	    memcmp(back, &_state, sizeof _state) == 0, "the state's LZ4 block unpacks to another");

	const int32_t map = bcl_lz4_compress(&_state, _packed, MAP_BYTES, sizeof _packed, _lz4_work);
	const uint32_t crc = _crc_get(_packed, (uint32_t)map);

	_check(crc == MAP_LZ4_CRC, "the LZ4 blocks have changed (MAP_LZ4_CRC)");
	printf("lz4: %u cases; the state in %d bytes, the map in %d, CRC-32 %08x\n", LZ4_CASES, (int)size, (int)map,
	    (unsigned)crc);
}

static int
_file_write(const char *folder, const char *name, size_t size)
{
	char path[1024];
	FILE *file;

	(void)snprintf(path, sizeof path, "%s/%s", folder, name);
	file = fopen(path, "wb");
	if (file == NULL || size == 0) {
		return 0;
	}

	const int ok = fwrite(_packed, 1, size, file) == size;

	return (fclose(file) == 0) && ok;
}

static size_t
_file_read(const char *path)
{
	FILE * const file = fopen(path, "rb");

	if (file == NULL) {
		return 0;
	}

	const size_t size = fread(_packed, 1, sizeof _packed, file);

	(void)fclose(file);
	return size;
}

int
main(int argc, char **argv)
{
	state_make(&_state, SEED);
	if (argc == 3 && strcmp(argv[1], "--write") == 0) {
		int ok = _file_write(argv[2], "whole.bin", _state_pack(&_state, true, _packed, sizeof _packed));

		ok &= _file_write(argv[2], "map.bin", _state_pack(&_state, false, _packed, sizeof _packed));
		ok &= _file_write(argv[2], "map.lz4",
		    (size_t)bcl_lz4_compress(&_state, _packed, MAP_BYTES, sizeof _packed, _lz4_work));
		return ok ? 0 : 1;
	}
	if (argc == 5 && strcmp(argv[1], "--read") == 0) {
		size_t size = _file_read(argv[2]);

		_check(size != 0 && _state_unpack(_packed, size, true, &_back) == size &&
		    memcmp(&_back, &_state, sizeof _state) == 0, "the console's whole state");
		(void)memset(&_back, 0, sizeof _back);
		size = _file_read(argv[3]);
		_check(size != 0 && _state_unpack(_packed, size, false, &_back) == size &&
		    memcmp(&_back, &_state, MAP_BYTES) == 0, "the console's map");
		(void)memset(&_back, 0, sizeof _back);
		size = _file_read(argv[4]);
		_check(LZ4_decompress_safe((const char *)_packed, (char *)&_back, (int)size, MAP_BYTES) == MAP_BYTES &&
		    memcmp(&_back, &_state, MAP_BYTES) == 0, "the console's LZ4 block");
		return (_failed != 0) ? 1 : 0;
	}
	_control = (argc == 2 && strcmp(argv[1], "--control") == 0);
	if (argc != 1 && !_control) {
		printf("state_pack_test [--control | --write <folder> | --read <whole> <map> <lz4>]\n");
		return 2;
	}

	_entries_check();
	_whole_check();
	_damage_check();
	_shapes_check();
	_lz4_check();
	printf("%s: long of %u bits\n", (_failed != 0) ? "FAIL" : "ok", (unsigned)(sizeof(long) * 8));
	return (_failed != 0) ? 1 : 0;
}
