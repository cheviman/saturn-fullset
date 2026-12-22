/**
 *    Name:         main.c
 *    Description:  The CD block and loading test's discs (#392, #393, #394, #409): each does what CDL_DISC says
 *                  (cd_load_test.h) and leaves its results in the record, which sdk/tests/cd_load.py checks; a console
 *                  has the screen.
 *    Version:      0.2.3
 *    Created:      01-12-2026
 *    Modified:     21-12-2026 (0.2.3: BENCH times the decoder of the SDK's own FS_PACK_FORMAT, #34; 0.2.2: the DMAC's
 *                  read into a buffer the cache holds, #938), 16-12-2026 (0.2.1: the record takes
 *                  codec_stream_stats_t's first ten figures, which #821's added after, #821), 03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Built against today's SDK and against the one before #392-#409 (the controls): CDL_NEW is 1 when the SDK has the
 *    calls those added, which only the checks of them and the BENCH disc use. Everything else is the same program.
 */

#include <janus.h>

#include <codec/stream.h>
#include <fs/cd/cdfs.h>
#include <fs_load.h>
#include <fs_pack.h>
#include <mm/lwram.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if CDL_NEW
#include <bcl.h>
#include <crc.h>
#endif

#include "cd_load_test.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, CDL_RECORD_OFFSET))
// The back screen's colour word, the last word of bank B1 (tests/jobs's BACK_VRAM).
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
// VDP1 VRAM, cache-through (SCU User's Manual, Figure 1.5): nothing draws in these discs, so it's BIG.BIN's place.
#define VDP1_VRAM	((uint8_t *)0x25C00000UL)
// Sound RAM, cache-through (the same figure).
#define SOUND_RAM(x)	(0x25A00000UL + (x))

#define SLOT		4
#define BLOCKS		8

// The record takes codec_stream_stats_t's first CDL_STATS_WORDS figures, underruns to read_again (cd_load.py's
// STATS); the ones #821 added after them are the console's diagnosis, not this test's.
_Static_assert(offsetof(codec_stream_stats_t, read_again) == (CDL_STATS_WORDS - 1) * sizeof(uint32_t),
	"the record's figures are the record's first");
_Static_assert(CDL_RECORD_OFFSET + CDL_RECORD_WORDS * sizeof(uint32_t) <= 0x60000, "the record ends in its bank");
_Static_assert(CDL_B_CALLS < CDL_RESULTS, "BENCH's results fit");
_Static_assert(CDL_FILTERS * CDL_FILTER_WORDS <= CDL_RESULTS, "FILTER's results fit");

// A result that must be OK: the first one that isn't is kept, as its line.
#define CHECK(condition)	_check((condition), __LINE__)

static uint32_t _frames;

static void
_check(bool good, uint32_t line)
{
	if (!good && RECORD[CDL_W_FAILED] == 0) {
		RECORD[CDL_W_FAILED] = line;
	}
}

static uint32_t
_hash(uint32_t hash, uint32_t word)
{
	return (hash ^ word) * CDL_FNV_PRIME;
}

// What size bytes hash to: whole words, the last one with zeros after the end (the bytes there are cleared). Hashing
// BIG.BIN in VDP1 VRAM takes longer than a sound's feed lasts: the sound has its update each CDL_HASH_UPDATE_BYTES, so
// the test's own check isn't an underrun it counts (codec_stream_update() does nothing when none plays).
static uint32_t
_bytes_hash(uint8_t *bytes, uint32_t size)
{
	uint32_t hash = CDL_FNV_OFFSET;

	for (uint32_t i = size; (i & 3) != 0; i++) {
		bytes[i] = 0;
	}
	for (uint32_t i = 0; i < size; i += 4) {
		hash = _hash(hash, ((uint32_t)bytes[i] << 24) | ((uint32_t)bytes[i + 1] << 16) |
		    ((uint32_t)bytes[i + 2] << 8) | bytes[i + 3]);
		if (i % CDL_HASH_UPDATE_BYTES == 0) {
			codec_stream_update();
		}
	}
	return hash;
}

static void
_record(void)
{
	codec_stream_stats_t stats;
	const uint32_t * const words = (const uint32_t *)&stats;

	codec_stream_stats_get(&stats);
	for (uint32_t i = 0; i < CDL_STATS_WORDS; i++) {
		RECORD[CDL_W_STATS + i] = words[i];
	}
	RECORD[CDL_W_STATE] = codec_stream_state_get();
}

static void
_show(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1Hcd_load 0.1.0 (#392-#409), disc %d\n\n", CDL_DISC);
	dbgio_printf("frame %lu  state %lu  failed %lu\n", (unsigned long)_frames, (unsigned long)RECORD[CDL_W_STATE],
	    (unsigned long)RECORD[CDL_W_FAILED]);
	dbgio_printf("underruns %lu, silent blocks %lu\n\nresults\n", (unsigned long)RECORD[CDL_W_STATS],
	    (unsigned long)RECORD[CDL_W_STATS + 1]);
	for (uint32_t i = 0; i < 16; i++) {
		dbgio_printf("%2lu: %08lX\n", (unsigned long)i, (unsigned long)RECORD[CDL_W_RESULTS + i]);
	}
	dbgio_printf("%s", (RECORD[CDL_W_DONE] == CDL_DONE) ? "complete!" : "");
	dbgio_flush();
}

// A frame of the program's loop, with the sound's update.
static void
_frame(void)
{
	codec_stream_update();
	_record();
	if (_frames % 30 == 0) {
		_show();
	}
	_frames++;
	vdp2_sync();
	vdp2_sync_wait();
}

static void __unused
_run(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		_frame();
	}
}

// Runs until the sound is in that state, but not for ever.
static void __unused
_state_wait(codec_stream_state_t state, uint32_t frames)
{
	for (uint32_t i = 0; codec_stream_state_get() != state && i < frames; i++) {
		_frame();
	}
	CHECK(codec_stream_state_get() == state);
}

static void __unused
_play(void)
{
	codec_stream_file_t file;
	const codec_stream_play_t play = { .level = 0, .pan = 0, .loop = true, .loop_start = CDL_LOOP_START };

	CHECK(codec_stream_file_open("LONG.QOA", &file) == CODEC_STREAM_OK);
	CHECK(codec_stream_play(&file, &play) == CODEC_STREAM_OK);
}

static void __unused
_stream_init(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;

	config.slot = SLOT;
	config.blocks = BLOCKS;
	CHECK(codec_stream_init(&config) == CODEC_STREAM_OK);
}

static uint32_t __unused
_read_again(void)
{
	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);
	return stats.read_again;
}

static uint32_t __unused
_underruns(void)
{
	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);
	return stats.underruns;
}

// The first CDL_FREAD_SIZE bytes of SECT.BIN by fopen() and fread(): their hash.
static uint32_t __unused
_fread_hash(void)
{
	uint8_t * const data = malloc(CDL_FREAD_SIZE + 4);
	FILE * const f = fopen("SECT.BIN", "rb");
	uint32_t hash = 0;

	CHECK(data != NULL && f != NULL);
	if (data != NULL && f != NULL) {
		CHECK(fread(data, 1, CDL_FREAD_SIZE, f) == CDL_FREAD_SIZE);
		hash = _bytes_hash(data, CDL_FREAD_SIZE);
	}
	if (f != NULL) {
		fclose(f);
	}
	free(data);
	return hash;
}

// BIG.BIN with fs_load() into VDP1 VRAM: its status, size, hash and time, from CDL_L_STATUS on.
static void __unused
_big_load(void)
{
	cpu_perf_t perf;
	size_t size = 0;

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	const fs_load_status_t status = fs_load("BIG.BIN", VDP1_VRAM, CDL_BIG_SIZE, &size);
	cpu_perf_stop(&perf);
	RECORD[CDL_W_RESULTS + CDL_L_US] = cpu_perf_us_get(&perf);
	RECORD[CDL_W_RESULTS + CDL_L_STATUS] = status;
	RECORD[CDL_W_RESULTS + CDL_L_SIZE] = size;
	CHECK(status == FS_LOAD_OK && size == CDL_BIG_SIZE);
	RECORD[CDL_W_RESULTS + CDL_L_HASH] = _bytes_hash(VDP1_VRAM, CDL_BIG_SIZE);
}

#if CDL_DISC == CDL_FILTER || CDL_DISC == CDL_SECTORS
// The CD block's registers as cd_block_cmd_execute() takes them (libjanus's cd-block-internal.h, which a program
// doesn't see): the test asks the CD block itself, so it doesn't take the getters it checks as its referee.
struct cd_block_regs {
	uint16_t dtr;
	uint16_t hirq;
	uint16_t hirq_mask;
	uint16_t cr1;
	uint16_t cr2;
	uint16_t cr3;
	uint16_t cr4;
};

extern int cd_block_cmd_execute(struct cd_block_regs *regs, struct cd_block_regs *status);

// Get Filter Mode (0x45) and Get Filter Connection (0x47), the filter in CR3's high byte: the mode in the reply's CR1
// low byte, the connection in its CR2 (the native's system_bus.cpp).
static uint32_t __unused
_raw_get(uint16_t command, uint8_t filter)
{
	struct cd_block_regs regs = { .cr1 = command, .cr3 = (uint16_t)(filter << 8) };
	struct cd_block_regs status = { 0 };

	CHECK(cd_block_cmd_execute(&regs, &status) == 0);
	return (command == CDL_GET_MODE) ? (uint32_t)(status.cr1 & 0xFF) : status.cr2;
}
#endif

#if CDL_DISC == CDL_FILTER

static void
_filter(uint32_t at, uint8_t filter)
{
	volatile uint32_t * const r = &RECORD[CDL_W_RESULTS + at * CDL_FILTER_WORDS];

	r[CDL_F_MODE_BEFORE] = _raw_get(CDL_GET_MODE, filter);
	r[CDL_F_MODE0_BEFORE] = _raw_get(CDL_GET_MODE, 0);
	r[CDL_F_CONN_BEFORE] = _raw_get(CDL_GET_CONNECTION, filter);
	r[CDL_F_CONN0_BEFORE] = _raw_get(CDL_GET_CONNECTION, 0);
	CHECK(cd_block_cmd_filter_mode_set(CDL_FILTER_MODE, filter) == 0);
	CHECK(cd_block_cmd_filter_connection_set(CDL_CONNECT_TRUE, CDL_FILTER_PARTITION, 0, filter) == 0);
	r[CDL_F_MODE_AFTER] = _raw_get(CDL_GET_MODE, filter);
	r[CDL_F_MODE0_AFTER] = _raw_get(CDL_GET_MODE, 0);
	r[CDL_F_CONN_AFTER] = _raw_get(CDL_GET_CONNECTION, filter);
	r[CDL_F_CONN0_AFTER] = _raw_get(CDL_GET_CONNECTION, 0);
#if CDL_NEW
	// The getters #393 added give what the CD block does.
	uint8_t mode = 0xEE;
	uint8_t true_conn = 0xEE;
	uint8_t false_conn = 0xEE;

	CHECK(cd_block_cmd_filter_mode_get(filter, &mode) == 0 && mode == r[CDL_F_MODE_AFTER]);
	CHECK(cd_block_cmd_filter_connection_get(filter, &true_conn, &false_conn) == 0 &&
	    (((uint32_t)true_conn << 8) | false_conn) == r[CDL_F_CONN_AFTER]);
	CHECK(cd_block_cmd_filter_mode_get(0, &mode) == 0 && mode == r[CDL_F_MODE0_AFTER]);
#endif
}
#endif

#if CDL_DISC == CDL_SECTORS
// A VBLANK-IN that keeps the master busy, as a game's may: the drive's sectors pile up in the CD block meanwhile, so a
// read that takes every sector ready in one command takes several (#392's control: on the native, with nothing else to
// do, the master takes each sector as it comes, and no command ever asks for more than one).
static void
_busy(void *work __unused)
{
	for (volatile uint32_t i = 0; i < CDL_BUSY_LOOPS; i++) {
	}
}

// A read of size bytes of the file at entry, with cd_block_sectors_read(): its hash at hash_at, its time at us_at.
static void
_sectors(const cdfs_path_entry_t *entry, uint8_t *data, uint32_t size, uint32_t hash_at, uint32_t us_at)
{
	cpu_perf_t perf;

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	CHECK(cd_block_sectors_read(entry->starting_fad, data, size) == 0);
	cpu_perf_stop(&perf);
	RECORD[CDL_W_RESULTS + us_at] = cpu_perf_us_get(&perf);
	RECORD[CDL_W_RESULTS + hash_at] = _bytes_hash(data, size);
}

// The file's first CDL_TRANSFER_SECTORS sectors played into partition 0 and left there until all of them are in.
static void
_transfer_play(const cdfs_path_entry_t *entry)
{
	CHECK(cd_block_cmd_selector_reset(0, 0) == 0);
	CHECK(cd_block_cmd_cd_dev_connection_set(0) == 0);
	CHECK(cd_block_cmd_disk_play(0, entry->starting_fad, CDL_TRANSFER_SECTORS) == 0);
	while (cd_block_cmd_sector_number_get(0) < CDL_TRANSFER_SECTORS) {
	}
}

// Those sectors with one cd_block_transfer_data() call, and with one cd_block_transfer_data_dmac() call: the DMAC
// writes memory behind the cache, so the buffer's first sector is left in the cache as zeros first, and the hash reads
// through the cache: a line the call didn't purge gives zeros (#938). One sector, since the hash reads the buffer from
// its start and the four are twice the cache: the later lines would be out of it before the hash came to them.
static void
_transfer(const cdfs_path_entry_t *entry, uint8_t *data)
{
	_transfer_play(entry);
	CHECK(cd_block_transfer_data(0, 0, data, CDL_TRANSFER_SECTORS * CDFS_SECTOR_SIZE) == 0);
	RECORD[CDL_W_RESULTS + CDL_S_TRANSFER_HASH] = _bytes_hash(data, CDL_TRANSFER_SECTORS * CDFS_SECTOR_SIZE);
	for (uint32_t i = 0; i < CDL_TRANSFER_SECTORS * CDFS_SECTOR_SIZE; i++) {
		data[i] = 0;
	}
	_transfer_play(entry);
	(void)_bytes_hash(data, CDFS_SECTOR_SIZE);
	CHECK(cd_block_transfer_data_dmac(0, 0, data, CDL_TRANSFER_SECTORS * CDFS_SECTOR_SIZE,
	    CDL_DMAC_CHANNEL) == 0);
	RECORD[CDL_W_RESULTS + CDL_S_DMAC_HASH] = _bytes_hash(data, CDL_TRANSFER_SECTORS * CDFS_SECTOR_SIZE);
}
#endif

#if CDL_DISC == CDL_REINIT
// REINIT's sample: words from a 32-bit xorshift, so no two blocks of it are alike.
static int16_t _sample[CDL_SAMPLE_SAMPLES];

static uint32_t
_sample_ram_hash(const scsp_sound_sample_t *sample)
{
	const volatile uint16_t *word = (const volatile uint16_t *)SOUND_RAM(sample->address);
	uint32_t hash = CDL_FNV_OFFSET;

	for (uint32_t i = 0; i < CDL_SAMPLE_SAMPLES; i += 2) {
		hash = _hash(hash, ((uint32_t)word[i] << 16) | word[i + 1]);
	}
	return hash;
}

static void
_reinit(void)
{
	scsp_sound_sample_t sample;
	uint32_t x = CDL_SAMPLE_SEED;
	uint32_t hash = CDL_FNV_OFFSET;

	for (uint32_t i = 0; i < CDL_SAMPLE_SAMPLES; i++) {
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		_sample[i] = (int16_t)x;
	}
	for (uint32_t i = 0; i < CDL_SAMPLE_SAMPLES; i += 2) {
		hash = _hash(hash, ((uint32_t)(uint16_t)_sample[i] << 16) | (uint16_t)_sample[i + 1]);
	}
	RECORD[CDL_W_RESULTS + CDL_R_SAMPLE_HASH] = hash;
	RECORD[CDL_W_RESULTS + CDL_R_FEED_BEFORE] = codec_stream_feed_get()->address;

	// The driver again: a game does it between two levels. Then a sample, where sound RAM is free again.
	scsp_sound_init();
	CHECK(scsp_sound_sample_load(&sample, _sample, CDL_SAMPLE_SAMPLES, false) == SCSP_SOUND_OK);
	RECORD[CDL_W_RESULTS + CDL_R_SAMPLE_ADDRESS] = sample.address;

	// The stream is updated, by the program's loop and by another read, which goes through its read hook.
	_run(CDL_REINIT_FRAMES / 2);

	uint8_t * const data = malloc(CDL_FREAD_SIZE + 4);
	cdfs_path_entry_t entry;

	CHECK(data != NULL && cdfs_path_find("SECT.BIN", &entry) == 0);
	if (data != NULL) {
		CHECK(cd_block_sectors_read(entry.starting_fad, data, CDL_FREAD_SIZE) == 0);
		free(data);
	}
	_run(CDL_REINIT_FRAMES / 2);
	RECORD[CDL_W_RESULTS + CDL_R_RAM_HASH] = _sample_ram_hash(&sample);
	RECORD[CDL_W_RESULTS + CDL_R_STATE_AFTER] = codec_stream_state_get();

	// It plays again once codec_stream_init() takes sound RAM again, after the sample.
	codec_stream_file_t file;
	const codec_stream_play_t play = { .level = 0, .pan = 0, .loop = true, .loop_start = CDL_LOOP_START };

	CHECK(codec_stream_file_open("LONG.QOA", &file) == CODEC_STREAM_OK);
	RECORD[CDL_W_RESULTS + CDL_R_PLAY_AFTER] = (uint32_t)codec_stream_play(&file, &play);

	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;

	config.slot = SLOT;
	config.blocks = BLOCKS;
	RECORD[CDL_W_RESULTS + CDL_R_INIT_AGAIN] = (uint32_t)codec_stream_init(&config);
	RECORD[CDL_W_RESULTS + CDL_R_FEED_AGAIN] = codec_stream_feed_get()->address;
	CHECK(codec_stream_play(&file, &play) == CODEC_STREAM_OK);
	_state_wait(CODEC_STREAM_PLAYING, CDL_START_FRAMES);
	_run(CDL_SETTLE_FRAMES);
	RECORD[CDL_W_RESULTS + CDL_R_STATE_AGAIN] = codec_stream_state_get();
	RECORD[CDL_W_RESULTS + CDL_R_RAM_HASH_END] = _sample_ram_hash(&sample);
}
#endif

#if CDL_DISC == CDL_INITS
static void
_inits(void)
{
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
	uint32_t ok = 0;

	config.slot = SLOT;
	config.blocks = BLOCKS;
	RECORD[CDL_W_RESULTS + CDL_I_FREE_BEFORE] = scsp_sound_free_get();
	for (uint32_t i = 0; i < CDL_INITS_COUNT; i++) {
		ok += (codec_stream_init(&config) == CODEC_STREAM_OK) ? 1 : 0;
		if (i == 0) {
			RECORD[CDL_W_RESULTS + CDL_I_FREE_FIRST] = scsp_sound_free_get();
		}
	}
	RECORD[CDL_W_RESULTS + CDL_I_OK] = ok;
	RECORD[CDL_W_RESULTS + CDL_I_FREE_ALL] = scsp_sound_free_get();

	// More blocks than the feed it took: refused, and the feed is kept.
	config.blocks = CDL_INITS_OTHER_BLOCKS;
	RECORD[CDL_W_RESULTS + CDL_I_OTHER] = (uint32_t)codec_stream_init(&config);
	RECORD[CDL_W_RESULTS + CDL_I_FREE_OTHER] = scsp_sound_free_get();

	// And a sound still plays.
	_play();
	_state_wait(CODEC_STREAM_PLAYING, CDL_START_FRAMES);
	_run(CDL_SETTLE_FRAMES);
	RECORD[CDL_W_RESULTS + CDL_I_STATE] = codec_stream_state_get();
}
#endif

#if CDL_DISC == CDL_BENCH && CDL_NEW
// The decoder of the format the SDK packs in (fs_pack.h): BIG.BIN's.
#if FS_PACK_FORMAT == FS_PACK_FORMAT_LZ4
#define BENCH_DECOMPRESS		bcl_lz4_decompress
#define BENCH_DECOMPRESS_SERVICE	bcl_lz4_decompress_service
#else
#define BENCH_DECOMPRESS		bcl_lzsa2_decompress
#define BENCH_DECOMPRESS_SERVICE	bcl_lzsa2_decompress_service
#endif

static uint32_t _calls;

static void
_service(void)
{
	_calls++;
}

static void
_bench(void)
{
	cdfs_path_entry_t entry;

	CHECK(cdfs_path_find("BIG.BIN", &entry) == 0);

	uint8_t * const file = malloc(entry.size);
	uint8_t * const hwram = malloc(CDL_BIG_SIZE + 4);

	CHECK(file != NULL && hwram != NULL);
	if (file == NULL || hwram == NULL) {
		return;
	}
	CHECK(cd_block_sectors_read(entry.starting_fad, file, entry.size) == 0);

	const uint8_t * const stream = file + FS_PACK_HEADER_SIZE;
	const uint32_t stream_size = entry.size - FS_PACK_HEADER_SIZE;
	cpu_perf_t perf;

	RECORD[CDL_W_RESULTS + CDL_B_STREAM] = stream_size;
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	const crc_t crc = crc_calculate(stream, stream_size);
	cpu_perf_stop(&perf);
	RECORD[CDL_W_RESULTS + CDL_B_CRC_US] = cpu_perf_us_get(&perf);
	CHECK(crc == file[FS_PACK_OFFSET_CRC]);

	// Each rep takes the ways in another order: rep r starts at way r.
	for (uint32_t rep = 0; rep < CDL_BENCH_REPS; rep++) {
		for (uint32_t k = 0; k < CDL_BENCH_WAYS; k++) {
			const uint32_t way = (rep + k) % CDL_BENCH_WAYS;
			uint8_t * const out = (way < 2) ? hwram : VDP1_VRAM;
			int32_t written;

			_calls = 0;
			cpu_perf_clear(&perf);
			cpu_perf_start(&perf);
			if ((way & 1) == 0) {
				written = BENCH_DECOMPRESS(stream, out, stream_size, CDL_BIG_SIZE);
			} else {
				written = BENCH_DECOMPRESS_SERVICE(stream, out, stream_size, CDL_BIG_SIZE, _service,
				    CDL_BENCH_SERVICE_STEP);
			}
			cpu_perf_stop(&perf);
			CHECK(written == CDL_BIG_SIZE);
			RECORD[CDL_W_RESULTS + CDL_B_US + way * CDL_BENCH_REPS + rep] = cpu_perf_us_get(&perf);
			if (way == 1) {
				RECORD[CDL_W_RESULTS + CDL_B_CALLS] = _calls;
			}
			if (rep == 0) {
				RECORD[CDL_W_RESULTS + CDL_B_HASHES + way] = _bytes_hash(out, CDL_BIG_SIZE);
			}
		}
		_run(1);
	}
	free(hwram);
	free(file);
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < CDL_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[CDL_W_MAGIC] = CDL_MAGIC;
	RECORD[CDL_W_DISC] = CDL_DISC;
	RECORD[CDL_W_NEW] = CDL_NEW;

	cpu_perf_init();

#if CDL_DISC != CDL_NOINIT
	CHECK(cd_block_init() == 0);
#endif

#if CDL_DISC == CDL_FILTER
	_filter(0, CDL_FILTER_A);
	_filter(1, CDL_FILTER_B);
#elif CDL_DISC == CDL_SECTORS
	cdfs_path_entry_t entry;
	uint8_t * const data = malloc(CDL_SECT_SIZE + 4);

	CHECK(data != NULL && cdfs_path_find("SECT.BIN", &entry) == 0 && entry.size == CDL_SECT_SIZE);
	if (data != NULL) {
		_run(CDL_SETTLE_FRAMES);
		// The mark the script finds the reads' commands after, in the native's --events.
		(void)_raw_get(CDL_GET_MODE, CDL_MARK_FILTER);
		_sectors(&entry, data, CDL_SECT_SIZE, CDL_S_HASH, CDL_S_US);
		_run(CDL_SETTLE_FRAMES);
		_sectors(&entry, data, CDL_ABIN_SIZE, CDL_S_ABIN_HASH, CDL_S_ABIN_US);
		_run(CDL_SETTLE_FRAMES);
		vdp_sync_vblank_in_set(_busy, NULL);
		_sectors(&entry, data, CDL_SECT_SIZE, CDL_S_BUSY_HASH, CDL_S_BUSY_US);
		vdp_sync_vblank_in_clear();
		_run(CDL_SETTLE_FRAMES);
		(void)_raw_get(CDL_GET_MODE, CDL_MARK_TRANSFER);
		_transfer(&entry, data);
		free(data);
	}
#elif CDL_DISC == CDL_LOAD
	scsp_sound_init();
	_stream_init();
	_play();
	_state_wait(CODEC_STREAM_PLAYING, CDL_START_FRAMES);
	_run(CDL_SETTLE_FRAMES);
	RECORD[CDL_W_RESULTS + CDL_L_UNDERRUNS_BEFORE] = _underruns();
	// The program's first fopen(), after its own cd_block_init(): it mustn't empty the sound's partition.
	RECORD[CDL_W_RESULTS + CDL_L_AGAIN_BEFORE] = _read_again();
	RECORD[CDL_W_RESULTS + CDL_L_FREAD_HASH] = _fread_hash();
	_run(CDL_SETTLE_FRAMES);
	RECORD[CDL_W_RESULTS + CDL_L_AGAIN_AFTER] = _read_again();
	RECORD[CDL_W_RESULTS + CDL_L_UNDERRUNS_LOAD] = _underruns();
	_big_load();
	_run(CDL_SETTLE_FRAMES);
	RECORD[CDL_W_RESULTS + CDL_L_UNDERRUNS_AFTER] = _underruns();

	codec_stream_stats_t stats;

	codec_stream_stats_get(&stats);
	RECORD[CDL_W_RESULTS + CDL_L_SILENT_AFTER] = stats.silent_blocks;
#elif CDL_DISC == CDL_NOINIT
	// No cd_block_init(): fopen() does it, and fs_load() then reads.
	RECORD[CDL_W_RESULTS + CDL_L_FREAD_HASH] = _fread_hash();
	_big_load();
#elif CDL_DISC == CDL_REINIT
	scsp_sound_init();
	_stream_init();
	_play();
	_state_wait(CODEC_STREAM_PLAYING, CDL_START_FRAMES);
	_run(CDL_SETTLE_FRAMES);
	_reinit();
#elif CDL_DISC == CDL_INITS
	scsp_sound_init();
	_inits();
#elif CDL_DISC == CDL_BENCH
#if CDL_NEW
	_bench();
#else
	CHECK(false);
#endif
#else
#error "CDL_DISC is none of cd_load_test.h's"
#endif

	RECORD[CDL_W_DONE] = CDL_DONE;
	_record();
	_show();

	while (true) {
		_frame();
	}
}
