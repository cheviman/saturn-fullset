/**
 *    Name:         main.c
 *    Description:  The test of a stream of samples with nothing to decode (#1265): see sdk/tests/pcm_stream.py, which
 *                  makes the files, runs the discs and judges their lines. One program, PCM_DISC says which disc: a
 *                  loop to the sample in 8 bits while files are read, the same with the drive shared, 16 bits with a
 *                  pause and a change, or a measure of what codec_stream_update() costs.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <string.h>

#include <janus.h>
#include <cd-block/read.h>
#include <codec/stream.h>
#include <cpu/job.h>
#include <cpu/perf.h>
#include <fs/cd/cdfs.h>

#define PCM_LOOP	1	// 8-bit, reads by cd_block_sectors_read() meanwhile
#define PCM_SHARED	2	// the same, the drive shared with cd-block/read.h's reads
#define PCM_CHANGE	3	// 16-bit by the DMA, a pause, and a change of sound
#define PCM_COST8	4
#define PCM_COST16	5
#define PCM_COSTQ	6	// QOA, the slave decoding
#define PCM_COSTQM	7	// QOA, the master decoding

#ifndef PCM_DISC
#error "PCM_DISC says which disc this is"
#endif

#define COST		(PCM_DISC >= PCM_COST8)
#define CHECKED		(!COST)

// The sounds' loop and start, in samples: at odd ones and inside a sector, so nothing lies on a sector's or a word's edge.
#define LOOP_START	40001
#define START		12345
#define SECOND_LOOP	5001
#define SECOND_START	77
#if PCM_WRONG_LOOP
// The control: the check expects the loop one sample later than what is played.
#define EXPECTED_LOOP	(LOOP_START + 1)
#else
#define EXPECTED_LOOP	LOOP_START
#endif

// The files are loaded into work RAM-L, to hold sound RAM against them.
#define FILES		((uint8_t *)0x00200000UL)
#define SECOND_AT	0x80000	// the second sound's place there: the first must end below it
#define SOUND_RAM(x)	(0x25A00000UL + (x))
#define SECTOR		2048
#define BLOCK		SCSP_SOUND_RING_BLOCK
// The most blocks a ring has, 1.9 s at 32 kHz, on the discs that are looked at: what is written while a blocking read
// holds the program, up to 1 s on the native, is still there to look at. The cost discs keep the default.
#define BLOCKS		SCSP_SOUND_FEED_BLOCKS_MAX
#define DATA_SIZE	65536
#define DATA_PIECE	16384
#define SHARED_SECTORS	64

#define BACK_ADDR	VDP2_VRAM_ADDR(3, 0x1FFFE)

// A stretch of what the feed has been given: from the sequence's sample at, a file's samples from first, then from loop
// to its end over and over.
typedef struct {
	uint32_t at;
	const uint8_t *file;
	uint32_t first;
	uint32_t loop;
	uint32_t samples;
} segment_t;

#if CHECKED
static segment_t _segments[2];
static uint32_t _segments_count;
static uint32_t _verified;
static uint32_t _bad;
static int32_t _bad_block = -1;
#endif
static uint32_t _bytes;		// a sample's
static uint32_t _channels;
static uint32_t _failed;
static uint32_t _reads;
static uint32_t _wrong;
#if PCM_DISC == PCM_SHARED
static uint8_t _shared[CODEC_STREAM_SHARED_SIZE(SHARED_SECTORS, 2)] __aligned(16);
static cd_read_t _read;
#endif
static uint8_t _data[DATA_PIECE] __aligned(16);
static fad_t _data_fad;
static cpu_perf_t _master;
#if COST
static cpu_perf_t _wall;
#endif
static uint32_t _calls;
static uint32_t _longest;

#define CHECK(condition) do { if (!(condition) && _failed == 0) { _failed = __LINE__; } } while (0)

static void
_line(const char *line)
{
	(void)printf("%s\n", line);
}

#if CHECKED
// The file's sample that the sequence's sample k is.
static uint32_t
_file_sample(const segment_t *segment, uint32_t k)
{
	const uint32_t j = segment->first + (k - segment->at);

	if (j < segment->samples) {
		return j;
	}
	return segment->loop + (j - segment->samples) % (segment->samples - segment->loop);
}

// The blocks written whole since the last look, held against the files: every byte of every channel. Sound RAM is
// copied by longwords and compared a run of the file at a time, so that the look takes little of a frame: a slow one
// would starve the sound it looks at.
static void
_verify(void)
{
	static uint32_t copy[(BLOCK * sizeof(int16_t)) / sizeof(uint32_t)];
	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	const uint32_t unit = SECTOR / _bytes;
	const uint32_t part_size = (_bytes == 1) ? SCSP_SOUND_FEED_PCM8_PART_SIZE((uint32_t)BLOCKS) :
	    SCSP_SOUND_FEED_PART_SIZE((uint32_t)BLOCKS);

	scsp_sound_feed_dma_wait();
	while ((int16_t)(feed->block - (uint16_t)_verified) > 0) {
		const uint32_t ring = (_verified % BLOCKS) * BLOCK * _bytes;
		bool bad = false;

		// More blocks than the ring holds since the last look: the first of them are gone, not looked at.
		CHECK((uint16_t)(feed->block - _verified) <= BLOCKS);
		for (uint32_t c = 0; c < _channels; c++) {
			const volatile uint32_t *word = (volatile uint32_t *)SOUND_RAM(feed->address + c * part_size +
			    SCSP_SOUND_FEED_RING + ring);

			for (uint32_t i = 0; i < (BLOCK * _bytes) / sizeof(uint32_t); i++) {
				copy[i] = word[i];
			}

			for (uint32_t n = 0; n < BLOCK;) {
				const uint32_t k = _verified * BLOCK + n;
				const segment_t * const segment =
				    &_segments[(_segments_count > 1 && k >= _segments[1].at) ? 1 : 0];
				const uint32_t i = _file_sample(segment, k);
				uint32_t run = BLOCK - n;

				// A run ends at the file's sector, at its end and where the other sound begins.
				if (run > unit - (i % unit)) {
					run = unit - (i % unit);
				}
				if (run > segment->samples - i) {
					run = segment->samples - i;
				}
				if (_segments_count > 1 && k < _segments[1].at && run > _segments[1].at - k) {
					run = _segments[1].at - k;
				}
				bad |= memcmp((const uint8_t *)copy + n * _bytes,
				    &segment->file[SECTOR * (1 + (i / unit) * _channels + c) + (i % unit) * _bytes],
				    run * _bytes) != 0;
				n += run;
			}
		}
		if (bad) {
			if (_bad_block < 0) {
				_bad_block = (int32_t)_verified;
			}
			_bad++;
		}
		_verified++;
	}
}

// A file of the disc in work RAM-L: its first byte there.
static const uint8_t *
_load(const char *path, uint32_t at, uint32_t end)
{
	cdfs_path_entry_t entry;

	CHECK(cdfs_path_find(path, &entry) == 0);
	CHECK(at + entry.size <= end);
	CHECK(cd_block_sectors_read(entry.starting_fad, &FILES[at], entry.size) == 0);
	return &FILES[at];
}

#endif

static void
_data_check(const uint8_t *bytes, uint32_t from, uint32_t size)
{
	for (uint32_t i = 0; i < size; i++) {
		const uint32_t at = from + i;

		if (bytes[i] != (uint8_t)(at * 7 + (at >> 8) * 13)) {
			_wrong++;
			return;
		}
	}
}

// Another file's piece, read while the sound plays.
static void
_read_meanwhile(uint32_t frame)
{
	static uint32_t from;
#if PCM_DISC == PCM_SHARED
	cd_read_update();
	if (_read.fad != 0 && _read.state == CD_READ_STATE_DONE) {
		_data_check(_data, from, DATA_PIECE);
		_reads++;
		cd_read_release(&_read);
		_read.fad = 0;
	}
	if (_read.fad == 0) {
		from = (from + DATA_PIECE) % DATA_SIZE;
		_read = (cd_read_t) {
			.fad = _data_fad + from / SECTOR,
			.length = DATA_PIECE,
			.buffer = _data,
			.priority = CD_READ_PRIORITY_LOW
		};
		CHECK(cd_read_start(&_read) == CD_READ_OK);
	}
	(void)frame;
#else
	// Not in the frames right after a play or a change: a read there waits for the new sound's first sectors too, and
	// more blocks than the ring holds would pass between two looks.
	if (frame % 30 != 29) {
		return;
	}
	from = (from + DATA_PIECE) % DATA_SIZE;
	CHECK(cd_block_sectors_read(_data_fad + from / SECTOR, _data, DATA_PIECE) == 0);
	_data_check(_data, from, DATA_PIECE);
	_reads++;
#endif
}

// A frame of the program's loop.
static void
_frame(uint32_t frame, bool reading)
{
	vdp2_sync();
	vdp2_sync_wait();
	if (reading) {
		_read_meanwhile(frame);
	}

	const uint32_t before = cpu_perf_ticks_get(&_master);

	cpu_perf_start(&_master);
	codec_stream_update();
	cpu_perf_stop(&_master);

	const uint32_t took = cpu_perf_ticks_get(&_master) - before;

	_calls++;
	_longest = (took > _longest) ? took : _longest;
#if CHECKED
	_verify();
#endif
}

static void
_frames(uint32_t count, bool reading)
{
	for (uint32_t frame = 0; frame < count; frame++) {
		_frame(frame, reading);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_ADDR, RGB1555(1, 0, 0, 16));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	char line[160];
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
	codec_stream_file_t file;
	codec_stream_stats_t stats;

	scsp_sound_init();
	CHECK(cd_block_init() == 0);
	cpu_perf_init();

	config.updates = 60;
#if CHECKED
	config.blocks = BLOCKS;
#endif
#if PCM_DISC == PCM_LOOP || PCM_DISC == PCM_SHARED || PCM_DISC == PCM_COST8
	config.pcm = &codec_stream_pcm8;
	const char * const path = "A.PCM";
#elif PCM_DISC == PCM_CHANGE || PCM_DISC == PCM_COST16
	config.pcm = &codec_stream_pcm16;
	config.dma = (PCM_DISC == PCM_CHANGE);
	const char * const path = "A16.PCM";
#else
	config.workers = (PCM_DISC == PCM_COSTQ) ? CPU_JOB_SLAVE : CPU_JOB_MASTER;
	const char * const path = "A.QOA";
#endif
#if PCM_DISC == PCM_SHARED
	config.shared = _shared;
	config.shared_sectors = SHARED_SECTORS;
#endif
	CHECK(codec_stream_init(&config) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open(path, &file) == CODEC_STREAM_OK);

	cdfs_path_entry_t data;

	CHECK(cdfs_path_find("DATA.BIN", &data) == 0 && data.size == DATA_SIZE);
	_data_fad = data.starting_fad;

	_bytes = (file.bits == 0) ? 2 : file.bits / 8U;
	_channels = file.info.channels;

	const codec_stream_play_t play = {
		.level = file.level,
		.loop = true,
		.loop_start = LOOP_START,
		.start = START
	};

#if CHECKED
	_segments[0] = (segment_t) {
		.file = _load(path, 0, (PCM_DISC == PCM_CHANGE) ? SECOND_AT : 0x100000),
		.first = START,
		.loop = EXPECTED_LOOP,
		.samples = file.info.samples
	};
	_segments_count = 1;
#endif
#if PCM_DISC == PCM_CHANGE
	codec_stream_file_t second;

	CHECK(codec_stream_file_open("B16.PCM", &second) == CODEC_STREAM_OK);

	const uint8_t * const second_bytes = _load("B16.PCM", SECOND_AT, 0x100000);
#endif
	// A file of another width than the configuration's isn't played.
	codec_stream_file_t wrong = file;

	wrong.bits = (file.bits == 8) ? 16 : 8;
	CHECK(codec_stream_play(&wrong, &play) == CODEC_STREAM_ERROR_ARGUMENT);
	CHECK(codec_stream_play(&file, &play) == CODEC_STREAM_OK);
	(void)snprintf(line, sizeof(line), "file bits %u level %u rate %lu channels %lu samples %lu", file.bits, file.level,
	    (unsigned long)file.info.rate, (unsigned long)file.info.channels, (unsigned long)file.info.samples);
	_line(line);

#if COST
	// The sound's start isn't measured: what a call costs once the feed is full.
	_frames(180, false);
	cpu_perf_clear(&_master);
	cpu_perf_clear(&_wall);
	_calls = 0;
	_longest = 0;
	cpu_jobs_perf_set(true);
	cpu_jobs_perf_clear();
	cpu_perf_start(&_wall);
	_frames(600, false);
	cpu_perf_stop(&_wall);

	const uint32_t slave = (PCM_DISC == PCM_COSTQ) ?
	    cpu_perf_us_get(cpu_jobs_perf_get(CPU_JOBS_WORKER_SLAVE)) : 0;

	(void)snprintf(line, sizeof(line), "cost calls %lu master_us %lu longest_us %lu slave_us %lu wall_us %lu",
	    (unsigned long)_calls, (unsigned long)cpu_perf_us_get(&_master),
	    (unsigned long)cpu_perf_ticks_us(_longest, _master.clock_div, cpu_perf_clock_get()),
	    (unsigned long)slave, (unsigned long)cpu_perf_us_get(&_wall));
	_line(line);
#elif PCM_DISC == PCM_CHANGE
	_frames(240, true);

	CHECK(codec_stream_pause(true) == CODEC_STREAM_OK);

	const uint32_t place = codec_stream_position_get();

	_frames(30, false);
	// What plays again is a new play, from the pause's place.
	_segments[0].first = place;
	_verified = 0;
	CHECK(codec_stream_pause(false) == CODEC_STREAM_OK);
	_frames(120, true);

	const scsp_sound_feed_t * const feed = codec_stream_feed_get();
	const codec_stream_play_t next = { .loop = true, .loop_start = SECOND_LOOP, .start = SECOND_START };

	_segments[1] = (segment_t) {
		.at = (uint32_t)feed->block * BLOCK + feed->offset,
		.file = second_bytes,
		.first = SECOND_START,
		.loop = SECOND_LOOP,
		.samples = second.info.samples
	};
	_segments_count = 2;
	CHECK(codec_stream_change(&second, &next) == CODEC_STREAM_OK);
	_frames(360, true);
#else
	// Two times round the loop and more.
	_frames(900, true);
#endif

	codec_stream_stats_get(&stats);
#if CHECKED
	(void)snprintf(line, sizeof(line), "sound blocks %lu bad %lu first %ld underruns %lu silent %lu loops %lu",
	    (unsigned long)_verified, (unsigned long)_bad, (long)_bad_block, (unsigned long)stats.underruns,
	    (unsigned long)stats.silent_blocks, (unsigned long)stats.loops);
	_line(line);
	(void)snprintf(line, sizeof(line), "reads count %lu wrong %lu dma %lu", (unsigned long)_reads, (unsigned long)_wrong,
	    (unsigned long)codec_stream_feed_get()->dma_samples);
	_line(line);
#endif
	const codec_stream_state_t state = codec_stream_state_get();

	(void)snprintf(line, sizeof(line), "end state %d failed %lu underruns %lu", (int)state,
	    (unsigned long)_failed, (unsigned long)stats.underruns);
	_line(line);
	_line("done");

	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
		codec_stream_update();
	}
}
