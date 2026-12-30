/**
 *    Name:         main.c
 *    Description:  The saved game packer's disc (#1226, save_pack.h), judged by save_pack.py: streams of records
 *                  packed, unpacked and compared, with the ticks of both; the work memory in work RAM and in
 *                  VDP1 and VDP2 VRAM; a room too small; and damaged, cut and made-up packed bytes. With
 *                  SAVE_PACK_TEST_CONTROL, one packed byte is changed before the first stream is unpacked, and
 *                  its comparison must fail. The lines it sends on the SCI:
 *                  "save_pack stream <name> records <n> sizes <n> raw <n> packed <n> equal <0|1> end <0|1> pack_us <n> unpack_us <n> hash <hex>",
 *                  "save_pack room cases <n> wrong <n> past <n>",
 *                  "save_pack damage cases <n> reported <n> same <n> silent <n> past <n>" and "save_pack done".
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The records of a stream, all of them one after another, as made and as unpacked
#define RAW_BYTES		(192 * 1024)
#define PACKED_BYTES		(160 * 1024)
#define RECORDS_MAX		8192

// The room and damage cases take a short stream of these
#define SHORT_RECORDS		64
#define SHORT_PACKED_BYTES	2048
#define GUARD_BYTES		64
#define GUARD			0x5A

// VRAM for the work: the second half of VDP1's (ST-013-R3, p. 19) and VDP2's bank B (ST-058-R2 1.2, p. 3), both
// through the cache-through addresses
#define WORK_VDP1		((save_pack_work_t *)VDP1_VRAM(0x40000))
#define WORK_VDP2		((save_pack_work_t *)VDP2_VRAM_ADDR(2, 0))

// The control disc changes a byte and runs the first stream only
#if defined(SAVE_PACK_TEST_CONTROL)
#define CONTROL			true
#else
#define CONTROL			false
#endif /* SAVE_PACK_TEST_CONTROL */

typedef struct record {
	uint32_t at;
	uint32_t bytes;
} record_t;

typedef struct stream {
	const char *name;
	uint32_t records;
	uint32_t raw_bytes;
} stream_t;

static uint8_t _raw[RAW_BYTES];
static uint8_t _out[RAW_BYTES + GUARD_BYTES];
static uint8_t _packed[PACKED_BYTES];
static record_t _records[RECORDS_MAX];
static save_pack_work_t _work;

static uint32_t _seed;

static uint32_t
_random(uint32_t below)
{
	// xorshift32 (Marsaglia)
	_seed ^= _seed << 13;
	_seed ^= _seed >> 17;
	_seed ^= _seed << 5;

	return _seed % below;
}

static bool
_record_add(stream_t *stream, uint32_t bytes)
{
	if ((stream->records == RECORDS_MAX) || ((stream->raw_bytes + bytes) > RAW_BYTES)) {
		return false;
	}
	_records[stream->records] = (record_t){ .at = stream->raw_bytes, .bytes = bytes };
	stream->records++;
	stream->raw_bytes += bytes;

	return true;
}

/* What a game saves: records of about thirty sizes, each the last one of its size with a few bytes changed */
static void
_scene_make(stream_t *stream, uint32_t records, uint32_t sizes)
{
	static uint32_t last_at[32];

	*stream = (stream_t){ .name = "scene" };
	_seed = 0x1226;
	memset(last_at, 0xFF, sizeof(last_at));

	for (uint32_t i = 0; i < records; i++) {
		const uint32_t kind = _random(sizes);
		const uint32_t bytes = 4 + (kind * 7);

		if (!_record_add(stream, bytes)) {
			return;
		}
		uint8_t * const to = &_raw[_records[i].at];

		if (last_at[kind] == UINT32_MAX) {
			for (uint32_t j = 0; j < bytes; j++) {
				to[j] = (_random(4) == 0) ? _random(256) : 0;
			}
		} else {
			memcpy(to, &_raw[last_at[kind]], bytes);
			to[0] = i >> 8;
			to[1] = i;
			to[2 + _random(bytes - 2)] = _random(256);
		}
		last_at[kind] = _records[i].at;
	}
}

/* Everything that isn't the usual: more sizes than are told apart, records longer than the work holds, empty
 * ones, and bytes that don't pack at all */
static void
_odd_make(stream_t *stream)
{
	static const uint32_t big[] = { 9000, 0, 1, 8192, 8193, 2, 3 };

	*stream = (stream_t){ .name = "odd" };
	_seed = 0xBEEF;

	for (uint32_t i = 0; i < (sizeof(big) / sizeof(big[0])); i++) {
		(void)_record_add(stream, big[i]);
	}
	for (uint32_t i = 0; i < 300; i++) {
		(void)_record_add(stream, _random(200));
	}
	for (uint32_t i = 0; i < (sizeof(big) / sizeof(big[0])); i++) {
		(void)_record_add(stream, big[i]);
	}
	for (uint32_t i = 0; i < stream->raw_bytes; i++) {
		const uint32_t kind = (i >> 10) % 3;

		_raw[i] = (kind == 0) ? _random(256) : ((kind == 1) ? 0 : (i / 7));
	}
}

static size_t
_pack(const stream_t *stream, save_pack_work_t *work, uint8_t *out, size_t room)
{
	save_pack_t pack;

	save_pack_begin(&pack, work, out, room);
	for (uint32_t i = 0; i < stream->records; i++) {
		save_pack_put(&pack, &_raw[_records[i].at], _records[i].bytes);
	}

	return save_pack_end(&pack);
}

static bool
_unpack(const stream_t *stream, save_pack_work_t *work, const uint8_t *in, size_t bytes)
{
	save_pack_t pack;

	save_unpack_begin(&pack, work, in, bytes);
	for (uint32_t i = 0; i < stream->records; i++) {
		save_unpack_get(&pack, &_out[_records[i].at], _records[i].bytes);
	}

	return save_unpack_end(&pack);
}

/* FNV-1a of the packed bytes: the same whatever memory the work is in */
static uint32_t
_hash(const uint8_t *bytes, size_t count)
{
	uint32_t hash = 0x811C9DC5;

	for (size_t i = 0; i < count; i++) {
		hash = (hash ^ bytes[i]) * 0x01000193;
	}

	return hash;
}

static uint32_t
_sizes_count(const stream_t *stream)
{
	static uint32_t seen[512];
	uint32_t count = 0;

	for (uint32_t i = 0; i < stream->records; i++) {
		uint32_t j = 0;

		while ((j < count) && (seen[j] != _records[i].bytes)) {
			j++;
		}
		if ((j == count) && (count < 512)) {
			seen[count] = _records[i].bytes;
			count++;
		}
	}

	return count;
}

static void
_stream_run(const stream_t *stream, const char *where, save_pack_work_t *work, bool change)
{
	cpu_perf_t pack_perf;
	cpu_perf_t unpack_perf;

	cpu_perf_clear(&pack_perf);
	cpu_perf_clear(&unpack_perf);

	cpu_perf_start(&pack_perf);
	const size_t packed = _pack(stream, work, _packed, sizeof(_packed));
	cpu_perf_stop(&pack_perf);

	const uint32_t hash = _hash(_packed, packed);

	if (change) {
		_packed[packed / 2] ^= 0x01;
	}
	memset(_out, GUARD, sizeof(_out));

	cpu_perf_start(&unpack_perf);
	const bool end = _unpack(stream, work, _packed, packed);
	cpu_perf_stop(&unpack_perf);

	const bool equal = (memcmp(_raw, _out, stream->raw_bytes) == 0);

	(void)printf("save_pack stream %s-%s records %lu sizes %lu raw %lu packed %lu equal %d end %d pack_us %lu "
	    "unpack_us %lu hash %08lX\n", stream->name, where, (unsigned long)stream->records,
	    (unsigned long)_sizes_count(stream), (unsigned long)stream->raw_bytes, (unsigned long)packed, equal, end,
	    (unsigned long)cpu_perf_us_get(&pack_perf), (unsigned long)cpu_perf_us_get(&unpack_perf),
	    (unsigned long)hash);
}

static uint32_t
_past_count(const uint8_t *from, size_t count)
{
	uint32_t past = 0;

	for (size_t i = 0; i < count; i++) {
		past += (from[i] != GUARD);
	}

	return past;
}

/* Every room from 0 to the packed size: less is 0 and not a byte past it, the size itself fits */
static void
_room_run(const stream_t *stream)
{
	static uint8_t whole[SHORT_PACKED_BYTES];
	static uint8_t out[SHORT_PACKED_BYTES + GUARD_BYTES];
	const size_t bytes = _pack(stream, &_work, whole, sizeof(whole));
	uint32_t cases = 0;
	uint32_t wrong = 0;
	uint32_t past = 0;

	for (size_t room = 0; room <= bytes; room++) {
		// Each room near both ends, one in 37 between them
		if ((room > 8) && ((room + 8) < bytes) && ((room % 37) != 0)) {
			continue;
		}
		memset(out, GUARD, sizeof(out));

		const size_t got = _pack(stream, &_work, out, room);

		cases++;
		wrong += (room < bytes) ? (got != 0) : ((got != bytes) || (memcmp(out, whole, bytes) != 0));
		past += _past_count(&out[room], sizeof(out) - room);
	}

	(void)printf("save_pack room cases %lu wrong %lu past %lu\n", (unsigned long)cases, (unsigned long)wrong,
	    (unsigned long)past);
}

typedef struct damage {
	uint32_t cases;
	uint32_t reported;
	// Not reported, and the records are the ones packed: a byte that changes nothing
	uint32_t same;
	// Not reported, and the records differ
	uint32_t silent;
	uint32_t past;
} damage_t;

static void
_damage_case(const stream_t *stream, const uint8_t *in, size_t bytes, damage_t *damage)
{
	memset(_out, GUARD, stream->raw_bytes + GUARD_BYTES);

	const bool end = _unpack(stream, &_work, in, bytes);

	damage->cases++;
	if (!end) {
		damage->reported++;
	} else if (memcmp(_raw, _out, stream->raw_bytes) == 0) {
		damage->same++;
	} else {
		damage->silent++;
	}
	damage->past += _past_count(&_out[stream->raw_bytes], GUARD_BYTES);
}

static void
_damage_run(const stream_t *stream)
{
	static uint8_t whole[SHORT_PACKED_BYTES];
	static uint8_t damaged[SHORT_PACKED_BYTES + GUARD_BYTES];
	const size_t bytes = _pack(stream, &_work, whole, sizeof(whole));
	damage_t damage = { 0 };

	memcpy(damaged, whole, bytes);
	_seed = 0xD00D;

	// A bit of each byte in turn (one in 7 past the first 16)
	for (size_t i = 0; i < bytes; i += (i < 16) ? 1 : 7) {
		damaged[i] ^= 1 << _random(8);
		_damage_case(stream, damaged, bytes, &damage);
		damaged[i] = whole[i];
	}
	// Cut: nothing, less than the check, and shorter by 1 to 8 and by halves
	for (size_t cut = 0; cut <= 5; cut++) {
		_damage_case(stream, whole, cut, &damage);
	}
	for (size_t less = 1; less <= 8; less++) {
		_damage_case(stream, whole, bytes - less, &damage);
	}
	_damage_case(stream, whole, bytes / 2, &damage);
	// Longer than it was
	memset(&damaged[bytes], 0, GUARD_BYTES);
	_damage_case(stream, damaged, bytes + 1, &damage);
	_damage_case(stream, damaged, bytes + GUARD_BYTES, &damage);
	// Made up: all zeros, all ones and noise
	for (uint32_t kind = 0; kind < 3; kind++) {
		for (size_t i = 0; i < bytes; i++) {
			damaged[i] = (kind == 0) ? 0x00 : ((kind == 1) ? 0xFF : _random(256));
		}
		_damage_case(stream, damaged, bytes, &damage);
	}

	(void)printf("save_pack damage cases %lu reported %lu same %lu silent %lu past %lu\n",
	    (unsigned long)damage.cases, (unsigned long)damage.reported, (unsigned long)damage.same,
	    (unsigned long)damage.silent, (unsigned long)damage.past);
}

int
main(void)
{
	stream_t stream;

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	cpu_perf_init();
	// The work's old contents must not matter
	memset(&_work, 0xA5, sizeof(_work));

	_scene_make(&stream, RECORDS_MAX, 30);
	_stream_run(&stream, "hwram", &_work, CONTROL);
	if (!CONTROL) {
		_stream_run(&stream, "vdp1", WORK_VDP1, false);
		_stream_run(&stream, "vdp2", WORK_VDP2, false);

		_odd_make(&stream);
		_stream_run(&stream, "hwram", &_work, false);

		_scene_make(&stream, SHORT_RECORDS, 8);
		_room_run(&stream);
		_damage_run(&stream);
	}

	(void)printf("save_pack done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
