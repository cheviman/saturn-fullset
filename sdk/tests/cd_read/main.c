/**
 *    Name:         main.c
 *    Description:  The background read test's discs (#682): files of 64 KB to 1 MB read in the background while a fixed
 *                  workload draws at 60 frames a second (BG), the same files read with cd_block_sectors_read() as its
 *                  control (SYNC), the same with the CPU's copy in the DMAC's place (CPU) and beside the frame's work
 *                  (WORK), reads under frames of one and two fields and frames with no idle (ALT), a read that goes
 *                  before another (ORDER), what a read does against the drive's other users (DRIVE), and reads into the
 *                  VDPs' memories (VIDEO).
 *                  cd_read_test.h says what each disc does; the record
 *                  in VDP2 VRAM is for sdk/tests/cd_read.py, the screen for a console photo: it names the build
 *                  (CDR_TAG) and says PASS or FAIL against the hashes the build was given.
 *    Version:      0.6.0
 *    Created:      10-12-2026
 *    Modified:     28-12-2026 (0.6.0: the disc VIDEO, reads into the VDP2's and the VDP1's memory, #1120);
 *                  23-12-2026 (0.5.2: the screen shows the stats' blank and the frame buffer's late changes, #982);
 *                  22-12-2026 (0.5.1: each of ALT's parts begins after a frame with its idle, #940);
 *                  21-12-2026 (0.5.0: the disc ORDER, #943);
 *                  21-12-2026 (0.4.0: the disc ALT; the screen shows the stats' starved, #940);
 *                  21-12-2026 (0.3.0: the discs CPU and WORK, the read frames' work and draw, who copied the sectors
 *                  and what a sector costs the master, DRIVE's reads into each memory, #925);
 *                  21-12-2026 (0.2.0: the screen shows the stats' late, #715);
 *                  20-12-2026 (0.2.0: each frame opens the reads' window with cd_read_idle() once its list is handed
 *                  over; the calibration times a whole empty frame; the base frames' work and draw; the A-Bus probe,
 *                  #715);
 *                  10-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <codec/stream.h>
#include <draw_list.h>
#include <fs/cd/cdfs.h>
#include <fs_load.h>
#include <mm/lwram.h>
#include <scsp/sound.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cd_read_test.h"

// The discs that read their files in the background while the workload draws.
#define BACKGROUND	(CDR_DISC == CDR_BG || CDR_DISC == CDR_CPU || CDR_DISC == CDR_WORK)

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, CDR_RECORD_OFFSET))
#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

_Static_assert(CDR_RECORD_OFFSET + CDR_RECORD_WORDS * sizeof(uint32_t) <= 0x60000, "the record ends in its bank");
_Static_assert(CDR_W_FILES + CDR_FILES * CDR_FILE_WORDS <= CDR_W_DRIVE, "the files' words end before DRIVE's");
_Static_assert(CDR_STATE_QUEUED == CD_READ_STATE_QUEUED && CDR_STATE_READING == CD_READ_STATE_READING &&
    CDR_STATE_DONE == CD_READ_STATE_DONE && CDR_STATE_CANCELLED == CD_READ_STATE_CANCELLED &&
    CDR_STATE_FAILED == CD_READ_STATE_FAILED, "cd_read_test.h's states are cd_read_state_t's");
_Static_assert(CDR_STREAM_PLAYING == CODEC_STREAM_PLAYING && CDR_ERROR_STREAM == CD_READ_ERROR_STREAM &&
    CDR_ERROR_BUSY == CODEC_STREAM_ERROR_BUSY, "cd_read_test.h's values are Janus's");
_Static_assert(CDR_PASS_SECTORS == CD_READ_RANGE_SECTORS, "PASS's bound is a range");
_Static_assert(CDR_LOW_AT + CDR_LOW_LENGTH + 2 * sizeof(uint16_t) <= SCSP_SOUND_RAM_SIZE, "ORDER's low read ends in "
    "sound RAM");
_Static_assert(sizeof(cd_read_stats_t) == CDR_STATS_WORDS * sizeof(uint32_t), "the stats are CDR_STATS_WORDS words");

// A field of the stats as the record holds them.
#define CDR_STAT(field)		RECORD[CDR_W_STATS + offsetof(cd_read_stats_t, field) / sizeof(uint32_t)]

// The build's name for the photo, and the hashes the files must give (cd_read.py's, 0 for none: the screen's verdict
// then leaves them out).
#ifndef CDR_TAG
#define CDR_TAG			"?"
#endif
#define TITLE			"cd_read 0.6.0 (#1120) " CDR_TAG
#ifndef CDR_EXPECT_F64
#define CDR_EXPECT_F64		0
#endif
#ifndef CDR_EXPECT_F300
#define CDR_EXPECT_F300		0
#endif
#ifndef CDR_EXPECT_F1M
#define CDR_EXPECT_F1M		0
#endif
#ifndef CDR_EXPECT_RANGE
#define CDR_EXPECT_RANGE	0
#endif
#ifndef CDR_EXPECT_LOW
#define CDR_EXPECT_LOW		0
#endif
#ifndef CDR_EXPECT_PACKED
#define CDR_EXPECT_PACKED	0
#endif

#define F64			0
#define F300			1
#define F1M			2

// The polygons' place: a grid over the 320 x 224 screen, CDR_POLYGON_SIZE apart.
#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224
#define GRID_COLUMNS		8
#define POLYGON_COLOR		RGB1555(1, 31, 16, 0).raw
// The sprite layer hidden: priority 0, which the VDP2 takes as transparent (ST-058-R2 p.224, as tests/vdp1_endcode
// reads it). The VDP1 still draws the workload; the screen shows the text on the back screen.
#define SPRITE_PRIORITY		0

// The sound DRIVE plays: cd_load's slot and blocks.
#define SLOT			4
#define BLOCKS			8

// Sound RAM as the SH-2 reaches it, past the cache (SCU User's Manual, Figure 1.5, "Sound Region"): read and written in
// 16-bit words (ST-077-R2 3.1, caution (1), p. 19).
#define SOUND_RAM(x)		((volatile uint16_t *)(0x25A00000UL + (x)))

// The CD block's HIRQ, the probe's A-Bus word: a read changes nothing (cd-block-internal.h's map).
#define PROBE_HIRQ		((const volatile uint16_t *)CD_BLOCK(0x0008))

#define CHECK(condition)	_check((condition), __LINE__)

static const char * const _names[CDR_FILES] = { "F64.BIN", "F300.BIN", "F1M.BIN" };
static const uint32_t _sizes[CDR_FILES] = { CDR_F64_SIZE, CDR_F300_SIZE, CDR_F1M_SIZE };
static const uint32_t _expect[CDR_FILES] = { CDR_EXPECT_F64, CDR_EXPECT_F300, CDR_EXPECT_F1M };

static uint8_t _buf64[CDR_F64_SIZE] __aligned(16);
static uint8_t _buf300[CDR_F300_SIZE] __aligned(16);
static uint8_t *_buffers[CDR_FILES];

static cdfs_path_entry_t _entries[CDR_FILES];
static cd_read_t _reads[CDR_FILES];

// VBLANK-INs since the start (the fields), and the program's frames.
static volatile uint32_t _fields = 0;
static uint32_t _frames = 0;
static uint32_t _done_calls = 0;

// The base frames' work and draw, timed while these point at their counters.
static cpu_perf_t *_work_perf = NULL;
static cpu_perf_t *_draw_perf = NULL;

// The probe's word in high work RAM, and where its reads go so none is left out.
static uint16_t _probe_word __aligned(4) = 0x0682;
static volatile uint32_t _probe_sink;

static void
_check(bool good, uint32_t line)
{
	if (!good && RECORD[CDR_W_FAILED] == 0) {
		RECORD[CDR_W_FAILED] = line;
	}
}

// What size bytes hash to: whole words, the last one with zeros after the end; nothing past the end is read.
static uint32_t
_bytes_hash(const uint8_t *bytes, uint32_t size)
{
	uint32_t hash = CDR_FNV_OFFSET;
	uint32_t i = 0;

	for (; i + 4 <= size; i += 4) {
		const uint32_t word = ((uint32_t)bytes[i] << 24) | ((uint32_t)bytes[i + 1] << 16) |
		    ((uint32_t)bytes[i + 2] << 8) | bytes[i + 3];

		hash = (hash ^ word) * CDR_FNV_PRIME;
	}
	if (i < size) {
		uint32_t word = 0;

		for (uint32_t k = 0; k < 4; k++) {
			word = (word << 8) | ((i + k < size) ? bytes[i + k] : 0);
		}
		hash = (hash ^ word) * CDR_FNV_PRIME;
	}
	return hash;
}

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_done(cd_read_t *read __unused, void *work __unused)
{
	_done_calls++;
}

static bool
_ended(const cd_read_t *read)
{
	return read->state != CD_READ_STATE_QUEUED && read->state != CD_READ_STATE_READING;
}

static void
_stats_record(void)
{
	cd_read_stats_t stats;

	cd_read_stats_get(&stats);

	const uint32_t * const words = (const uint32_t *)&stats;

	for (uint32_t i = 0; i < CDR_STATS_WORDS; i++) {
		RECORD[CDR_W_STATS + i] = words[i];
	}
}

// ---------- BG and SYNC: the workload ----------

// The master's share of the workload.
static void
_work(void)
{
	for (volatile uint32_t i = 0; i < CDR_WORK_LOOPS; i++) {
	}
}

// The VDP1's: CDR_POLYGONS squares.
static void
_draw(void)
{
	draw_list_begin(NULL);

	for (uint32_t i = 0; i < CDR_POLYGONS; i++) {
		const int16_t x = (int16_t)((i % GRID_COLUMNS) * (SCREEN_WIDTH - CDR_POLYGON_SIZE) / (GRID_COLUMNS - 1));
		const int16_t y = (int16_t)((i / GRID_COLUMNS) * (SCREEN_HEIGHT - CDR_POLYGON_SIZE) /
		    ((CDR_POLYGONS + GRID_COLUMNS - 1) / GRID_COLUMNS));

		draw_list_shape_t shape = {
			.kind = DRAW_LIST_SHAPE_POLYGON,
			.color = POLYGON_COLOR,
			.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
		};

		shape.points[0] = (int16_vec2_t){ .x = x, .y = y };
		shape.points[1] = (int16_vec2_t){ .x = x + CDR_POLYGON_SIZE - 1, .y = y };
		shape.points[2] = (int16_vec2_t){ .x = x + CDR_POLYGON_SIZE - 1, .y = y + CDR_POLYGON_SIZE - 1 };
		shape.points[3] = (int16_vec2_t){ .x = x, .y = y + CDR_POLYGON_SIZE - 1 };
		(void)draw_list_shape_add(&shape, 1);
	}

	draw_list_submit();
}

// The wait for the sync, counted in turns: the master's free time. Stops at turns_max. One copy for every caller: a
// copy inlined in each, as LTO made it, gave the bg disc's calibration a loop with a branch over a literal pool in
// it (0.832 us a turn against the frames' 0.756), and the calibration timed a turn the frames didn't run (#715).
static uint32_t __noinline
_wait(uint32_t turns_max)
{
	uint32_t idle = 0;

	while (vdp1_sync_busy() && idle < turns_max) {
		idle++;
	}
	return idle;
}

// An empty frame: the VDP1 draws nothing and the master waits for the change.
static void
_empty_frame(void)
{
	draw_list_begin(NULL);
	draw_list_submit();
	vdp1_sync();
}

// A turn's time: an empty frame's whole wait timed, from the change before it (the frame before is empty too and ends
// at one) to its own, turns and microseconds. However long a turn takes, the count is what fits in the field: no count
// is asked of it (#715: 8,000 turns asked of a wait begun anywhere in the field didn't fit on the console).
static void
_calibrate(void)
{
	cpu_perf_t perf;

	_empty_frame();
	vdp1_sync_wait();

	_empty_frame();
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);

	const uint32_t turns = _wait(UINT32_MAX);

	cpu_perf_stop(&perf);
	RECORD[CDR_W_CALIBRATE_US] = cpu_perf_us_get(&perf);
	RECORD[CDR_W_CALIBRATE_TURNS] = turns;
	CHECK(turns != 0);
}

// One frame of the workload: the reads' update, the master's work, the VDP1's list, the reads' window opened once the
// list is handed over, and the wait for the sync. Returns the wait's turns.
static uint32_t
_frame(void)
{
	cd_read_update();

	if (_work_perf != NULL) {
		cpu_perf_start(_work_perf);
	}
	_work();
	if (_work_perf != NULL) {
		cpu_perf_stop(_work_perf);
	}

	if (_draw_perf != NULL) {
		cpu_perf_start(_draw_perf);
	}
	_draw();
	vdp1_sync();
	if (_draw_perf != NULL) {
		cpu_perf_stop(_draw_perf);
	}

#if CDR_DISC != CDR_WORK
	// The master has nothing more to do this frame: the reads may take the rest of it.
	cd_read_idle();
#endif

	const uint32_t idle = _wait(UINT32_MAX);

	_frames++;
	return idle;
}

// A window of frames: the fields each took and the free time, into the record from base.
static void
_window_frame(uint32_t *fields_before, uint32_t w_frames, uint32_t w_fields, uint32_t w_missed, uint32_t w_fields_max,
    uint32_t w_idle_min, uint32_t w_idle_sum)
{
	const uint32_t idle = _frame();
	const uint32_t fields = _fields;
	const uint32_t took = fields - *fields_before;

	*fields_before = fields;

	RECORD[w_frames]++;
	if (w_fields != 0) {
		RECORD[w_fields] += took;
	}
	if (w_missed != 0 && took > 1) {
		RECORD[w_missed]++;
	}
	if (w_fields_max != 0 && took > RECORD[w_fields_max]) {
		RECORD[w_fields_max] = took;
	}
	if (RECORD[w_frames] == 1 || idle < RECORD[w_idle_min]) {
		RECORD[w_idle_min] = idle;
	}
	RECORD[w_idle_sum] += idle;
}

static void
_files_find(void)
{
	for (uint32_t f = 0; f < CDR_FILES; f++) {
		CHECK(cdfs_path_find(_names[f], &_entries[f]) == 0 && _entries[f].size == _sizes[f]);
	}
}

static void
_workload(void)
{
	draw_list_init();
	vdp1_sync_interval_set(-1);

	_buffers[F64] = _buf64;
	_buffers[F300] = _buf300;
	_buffers[F1M] = lwram_malloc(CDR_F1M_SIZE);
	CHECK(_buffers[F1M] != NULL);
	if (_buffers[F1M] == NULL) {
		return;
	}
	_files_find();

	_calibrate();
	// A frame begun at a field's start: the calibration's sync ends at a change, as every frame's does.
	(void)_frame();

	uint32_t fields_before = _fields;
	cpu_perf_t work_perf;
	cpu_perf_t draw_perf;

	cpu_perf_clear(&work_perf);
	cpu_perf_clear(&draw_perf);
	_work_perf = &work_perf;
	_draw_perf = &draw_perf;
	for (uint32_t i = 0; i < CDR_BASE_FRAMES; i++) {
		_window_frame(&fields_before, CDR_W_BASE_FRAMES, CDR_W_BASE_FIELDS, 0, 0, CDR_W_BASE_IDLE_MIN,
		    CDR_W_BASE_IDLE_SUM);
	}
	_work_perf = NULL;
	_draw_perf = NULL;
	RECORD[CDR_W_BASE_WORK_US] = cpu_perf_us_get(&work_perf);
	RECORD[CDR_W_BASE_DRAW_US] = cpu_perf_us_get(&draw_perf);

	cpu_perf_t perf;

#if BACKGROUND
	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;

#if CDR_DISC != CDR_WORK
	// No cap but the window's time: what the frame leaves free is what the reads may take.
	config.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_MAX;
#endif
#if CDR_DISC == CDR_CPU
	config.copy = CD_READ_COPY_CPU;
#endif
	CHECK(cd_read_config_set(&config) == CD_READ_OK);

	cpu_perf_clear(&work_perf);
	cpu_perf_clear(&draw_perf);
	_work_perf = &work_perf;
	_draw_perf = &draw_perf;
#endif

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);

#if BACKGROUND
	for (uint32_t f = 0; f < CDR_FILES; f++) {
		_reads[f] = (cd_read_t){
			.fad = _entries[f].starting_fad, .offset = 0, .length = _sizes[f], .buffer = _buffers[f],
			.done = _done, .work = NULL
		};
		CHECK(cd_read_start(&_reads[f]) == CD_READ_OK);
	}

	for (uint32_t frame = 0; frame < CDR_READ_FRAMES_MAX; frame++) {
		bool all = true;

		_window_frame(&fields_before, CDR_W_FRAMES, CDR_W_FIELDS, CDR_W_MISSED, CDR_W_FIELDS_MAX, CDR_W_IDLE_MIN,
		    CDR_W_IDLE_SUM);
		for (uint32_t f = 0; f < CDR_FILES; f++) {
			const uint32_t at = CDR_W_FILES + f * CDR_FILE_WORDS;

			if (_ended(&_reads[f])) {
				if (RECORD[at + CDR_FILE_FRAME] == 0) {
					RECORD[at + CDR_FILE_FRAME] = frame + 1;
				}
			} else {
				all = false;
			}
		}
		if (all) {
			break;
		}
	}
	cpu_perf_stop(&perf);
	// The ends told, as a game's next frame does.
	cd_read_update();

	_work_perf = NULL;
	_draw_perf = NULL;
	RECORD[CDR_W_READ_WORK_US] = cpu_perf_us_get(&work_perf);
	RECORD[CDR_W_READ_DRAW_US] = cpu_perf_us_get(&draw_perf);
#else
	// The control: the same files in one frame, each with cd_block_sectors_read().
	{
		const uint32_t frame_fields = _fields;

		for (uint32_t f = 0; f < CDR_FILES; f++) {
			const int ret = cd_block_sectors_read(_entries[f].starting_fad, _buffers[f], _sizes[f]);

			_reads[f].state = (ret == 0) ? CD_READ_STATE_DONE : CD_READ_STATE_FAILED;
			_reads[f].bytes = (ret == 0) ? _sizes[f] : 0;
			RECORD[CDR_W_FILES + f * CDR_FILE_WORDS + CDR_FILE_FRAME] = 1;
		}
		cpu_perf_stop(&perf);
		(void)frame_fields;
		_window_frame(&fields_before, CDR_W_FRAMES, CDR_W_FIELDS, CDR_W_MISSED, CDR_W_FIELDS_MAX, CDR_W_IDLE_MIN,
		    CDR_W_IDLE_SUM);
		// The frame the reads were in counts what they took: fields_before was read before them.
	}
#endif

	RECORD[CDR_W_READ_US] = cpu_perf_us_get(&perf);

	uint32_t sectors = 0;

	for (uint32_t f = 0; f < CDR_FILES; f++) {
		const uint32_t at = CDR_W_FILES + f * CDR_FILE_WORDS;

		sectors += (_sizes[f] + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE;
		RECORD[at + CDR_FILE_HASH] = _bytes_hash(_buffers[f], _sizes[f]);
		RECORD[at + CDR_FILE_BYTES] = _reads[f].bytes;
		RECORD[at + CDR_FILE_STATE] = _reads[f].state;
		CHECK(_reads[f].state == CD_READ_STATE_DONE && _reads[f].bytes == _sizes[f]);
		if (_expect[f] != 0) {
			CHECK(RECORD[at + CDR_FILE_HASH] == _expect[f]);
		}
	}
	RECORD[CDR_W_READ_SECTORS] = sectors;

	// The workload a field a frame with no read: what the reads are measured against.
	CHECK(RECORD[CDR_W_BASE_FIELDS] == RECORD[CDR_W_BASE_FRAMES]);
	// The calibration's wait began at a change and ended at the next: a field at most, with its handlers.
	CHECK(RECORD[CDR_W_CALIBRATE_US] <= CDR_CALIBRATE_US_MAX);

#if BACKGROUND
	// No frame of two fields, and the drive's pace: the screen's verdict, the script's too.
	CHECK(RECORD[CDR_W_MISSED] == 0);
	CHECK((uint64_t)sectors * 1000000ULL * 100ULL >=
	    (uint64_t)RECORD[CDR_W_READ_US] * CDR_DRIVE_SECTORS_PER_SECOND * CDR_THROUGHPUT_MIN_PERCENT);
	CHECK(_done_calls == CDR_FILES);
#else
	// The control must miss frames.
	CHECK(RECORD[CDR_W_MISSED] != 0);
#endif

	// The VDP1 draws nothing more: the text is all the screen has.
	draw_list_begin(NULL);
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}

// ---------- ALT ----------

static void
_field_wait(void)
{
	const uint32_t field = _fields;

	while (_fields == field) {
	}
}

// A frame from the V blank it begins at: the reads' update, work ticks of the FRT gone by, the reads' window, and the
// wait for the next V blank, or for the frame's vblanks-th if that is later. The work is a time and not a count of
// turns, so the ticks' own time doesn't change the frame's shape, nor does the machine.
static void
_timed_frame(uint32_t work, uint32_t vblanks)
{
	const uint32_t start = _fields;
	uint16_t at = cpu_frt_count_get();
	uint32_t worked = 0;

	cd_read_update();

	while (worked < work) {
		const uint16_t now = cpu_frt_count_get();

		worked += (uint16_t)(now - at);
		at = now;
	}

	const uint32_t next = _fields - start + 1;
	const uint32_t until = (next < vblanks) ? vblanks : next;

	cd_read_idle();
	while (_fields - start < until) {
	}
}

// A part: a file read under its frames, the even ones with the first work and the odd ones with the second, until it
// has ended or frames_max have gone by. fields is what those frames must take.
static void
_part(uint32_t part, uint32_t file, const uint32_t works[2], uint32_t vblanks, uint32_t frames_max)
{
	volatile uint32_t * const words = &RECORD[CDR_W_PARTS + part * CDR_PART_WORDS];
	cd_read_t * const read = &_reads[file];
	cd_read_stats_t before;
	cd_read_stats_t after;

	memset(_buffers[file], 0, _sizes[file]);
	*read = (cd_read_t){
		.fad = _entries[file].starting_fad, .offset = 0, .length = _sizes[file], .buffer = _buffers[file],
		.done = _done, .work = NULL
	};
	cd_read_stats_get(&before);

	// A frame with no read first, as a game has: the part before ended with an update and no cd_read_idle(), so this
	// one's first update would open its window for the whole frame, as for a program that gives no idle, and FULL's
	// first sector went in it.
	_timed_frame(works[1], vblanks);
	_field_wait();

	const uint32_t from = _fields;
	uint32_t frames = 0;

	CHECK(cd_read_start(read) == CD_READ_OK);
	while (frames < frames_max && !_ended(read)) {
		_timed_frame(works[frames & 1], vblanks);
		frames++;
	}

	words[CDR_PART_FRAMES] = frames;
	words[CDR_PART_FIELDS] = _fields - from;
	words[CDR_PART_BYTES] = read->bytes;
	words[CDR_PART_STATE] = read->state;
	cd_read_stats_get(&after);
	words[CDR_PART_STARVED] = after.starved - before.starved;

	// One that stood still is taken back, and the drive let go before the next part.
	cd_read_cancel(read);
	for (uint32_t i = 0; i < CDR_DRIVE_FRAMES_MAX && cd_read_busy(); i++) {
		cd_read_update();
		_field_wait();
	}
	cd_read_update();

	words[CDR_PART_HASH] = _bytes_hash(_buffers[file], _sizes[file]);
	CHECK(words[CDR_PART_STATE] == CD_READ_STATE_DONE && words[CDR_PART_BYTES] == _sizes[file]);
	if (_expect[file] != 0) {
		CHECK(words[CDR_PART_HASH] == _expect[file]);
	}
}

static void
_alt(void)
{
	const uint32_t rate = RECORD[CDR_W_FRT_1MS];
	const uint32_t field_us = (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? CDR_FIELD_US_PAL :
	    CDR_FIELD_US_NTSC;
	// A work that ends just before the field does, and one that ends just after.
	const uint32_t below = (field_us - CDR_SHORT_LEFT_US) * rate / 1000;
	const uint32_t above = (field_us + CDR_LONG_OVER_US) * rate / 1000;
	const uint32_t alternate[2] = { below, above };
	const uint32_t full[2] = { below, below };
	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;

	// No cap but the windows' time, as BG.
	config.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_MAX;
	CHECK(cd_read_config_set(&config) == CD_READ_OK);

	_buffers[F64] = _buf64;
	_buffers[F300] = _buf300;
	_files_find();

	_part(CDR_PART_ALTERNATE, F300, alternate, 1, CDR_ALTERNATE_FRAMES_MAX);
	_part(CDR_PART_HELD, F64, full, 2, CDR_HELD_FRAMES_MAX);
	_part(CDR_PART_FULL, F64, full, 1, CDR_FULL_FRAMES_MAX);

	// The frames had the shape each part is for: one and two fields in turn, two each, one each.
	const volatile uint32_t * const parts = &RECORD[CDR_W_PARTS];
	const volatile uint32_t * const a = &parts[CDR_PART_ALTERNATE * CDR_PART_WORDS];
	const volatile uint32_t * const h = &parts[CDR_PART_HELD * CDR_PART_WORDS];
	const volatile uint32_t * const f = &parts[CDR_PART_FULL * CDR_PART_WORDS];

	CHECK(a[CDR_PART_FIELDS] == a[CDR_PART_FRAMES] + a[CDR_PART_FRAMES] / 2);
	CHECK(h[CDR_PART_FIELDS] == h[CDR_PART_FRAMES] * 2);
	CHECK(f[CDR_PART_FIELDS] == f[CDR_PART_FRAMES]);
	// FULL's sectors all came with no window, and no closer together than CD_READ_STARVED_US.
	CHECK(f[CDR_PART_STARVED] == (CDR_F64_SIZE + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE);
	CHECK(f[CDR_PART_FRAMES] >= CDR_FULL_FRAMES_MIN);
	CHECK(_done_calls == CDR_PARTS);
}

// ---------- ORDER ----------

// Two readers: the low one, straight into sound RAM, and the high one, started once a part of the low one is in.
static void
_order_part(uint32_t part, bool cut)
{
	volatile uint32_t * const words = &RECORD[CDR_W_ORDER + part * CDR_OPART_WORDS];
	volatile uint16_t * const sound = SOUND_RAM(CDR_LOW_AT);
	const uint32_t sound_words = (CDR_LOW_LENGTH + 1) / 2;
	cd_read_t low = {
		.fad = _entries[F1M].starting_fad, .offset = CDR_LOW_OFFSET, .length = CDR_LOW_LENGTH,
		.buffer = (void *)(uintptr_t)sound, .done = _done, .priority = CD_READ_PRIORITY_LOW
	};
	cd_read_t high = {
		.fad = _entries[F64].starting_fad, .offset = 0, .length = CDR_F64_SIZE, .buffer = _buf64, .done = _done,
		.cut = cut
	};
	// The ticks write them while the loop below looks.
	const volatile cd_read_t * const low_now = &low;
	const volatile cd_read_t * const high_now = &high;
	bool started = false;
	bool began = false;
	bool ended = false;
	uint32_t started_at = 0;

	memset(_buf64, 0, CDR_F64_SIZE);
	for (int32_t i = -1; i <= (int32_t)sound_words; i++) {
		sound[i] = CDR_LOW_GUARD;
	}

	CHECK(cd_read_start(&low) == CD_READ_OK);
	_field_wait();

	for (uint32_t frame = 0; frame < CDR_ORDER_FRAMES_MAX && !(ended && _ended(&low)); frame++) {
		const uint32_t field = _fields;

		cd_read_update();
		if (!started && low.bytes >= CDR_HIGH_AT) {
			// No tick between the count and the start: what the low read takes from here is what the high one waits for.
			const uint8_t mask = cpu_intc_mask_get();

			cpu_intc_mask_set(15);
			words[CDR_OPART_FROM] = low_now->bytes;
			CHECK(cd_read_start(&high) == CD_READ_OK);
			cpu_intc_mask_set(mask);
			started = true;
			started_at = frame;
		}
		cd_read_idle();

		// Looked at all along: the low read goes on a few commands after the high one's end.
		while (_fields == field) {
			if (started && !began && high_now->bytes != 0) {
				words[CDR_OPART_BEGAN] = low_now->bytes;
				began = true;
			}
			if (started && !ended && high_now->state >= CD_READ_STATE_DONE) {
				words[CDR_OPART_ENDED] = low_now->bytes;
				words[CDR_OPART_STATE_THEN] = low_now->state;
				words[CDR_OPART_FRAMES] = frame - started_at + 1;
				ended = true;
			}
		}
	}
	cd_read_update();

	cd_read_stats_t stats;

	cd_read_stats_get(&stats);
	words[CDR_OPART_HELD] = stats.held;
	words[CDR_OPART_TRANSFER] = stats.transfer;
	words[CDR_OPART_LOW_STATE] = low.state;
	words[CDR_OPART_HIGH_HASH] = _bytes_hash(_buf64, CDR_F64_SIZE);

	// The words before and after it, and the byte beside its last one.
	words[CDR_OPART_GUARD] = sound[-1] == CDR_LOW_GUARD && sound[sound_words] == CDR_LOW_GUARD &&
	    (sound[sound_words - 1] & 0xFF) == (CDR_LOW_GUARD & 0xFF);
	for (uint32_t i = 0; i < sound_words; i++) {
		((uint16_t *)(uintptr_t)_buf300)[i] = sound[i];
	}
	words[CDR_OPART_LOW_HASH] = _bytes_hash(_buf300, CDR_LOW_LENGTH);

	const uint32_t most = cut ? CDR_CUT_SECTORS : CDR_PASS_SECTORS;

	CHECK(began && ended);
	CHECK(words[CDR_OPART_BEGAN] - words[CDR_OPART_FROM] <= most * CDFS_SECTOR_SIZE);
	CHECK(words[CDR_OPART_ENDED] == words[CDR_OPART_BEGAN]);
	CHECK(words[CDR_OPART_STATE_THEN] == CD_READ_STATE_READING);
	CHECK(high.state == CD_READ_STATE_DONE && low.state == CD_READ_STATE_DONE && low.bytes == CDR_LOW_LENGTH);
	CHECK(words[CDR_OPART_GUARD] != 0);
	if (CDR_EXPECT_F64 != 0 && CDR_EXPECT_LOW != 0) {
		CHECK(words[CDR_OPART_HIGH_HASH] == CDR_EXPECT_F64 && words[CDR_OPART_LOW_HASH] == CDR_EXPECT_LOW);
	}
	// One that never ended is taken back: its cd_read_t goes with this call.
	cd_read_cancel(&low);
	cd_read_cancel(&high);
	for (uint32_t i = 0; i < CDR_DRIVE_FRAMES_MAX && cd_read_busy(); i++) {
		cd_read_update();
		_field_wait();
	}
	cd_read_update();
}

static void
_queue_done(cd_read_t *read __unused, void *work)
{
	RECORD[CDR_W_QUEUE_ORDER] = (RECORD[CDR_W_QUEUE_ORDER] << 4) | (uint32_t)(uintptr_t)work;
}

static void
_order(void)
{
	static const int8_t priorities[CDR_QUEUE_READS] = {
		CD_READ_PRIORITY_LOW, CD_READ_PRIORITY_NORMAL, CD_READ_PRIORITY_HIGH, CD_READ_PRIORITY_NORMAL
	};
	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;

	// No cap but the windows' time, as BG.
	config.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_MAX;
	CHECK(cd_read_config_set(&config) == CD_READ_OK);
	_files_find();
	// The 68000 runs its driver from sound RAM all along, as a game's.
	scsp_sound_init();

	_order_part(CDR_ORDER_CUT, true);
	_order_part(CDR_ORDER_PASS, false);
	CHECK(RECORD[CDR_W_ORDER + CDR_ORDER_PASS * CDR_OPART_WORDS + CDR_OPART_HELD] >
	    RECORD[CDR_W_ORDER + CDR_ORDER_CUT * CDR_OPART_WORDS + CDR_OPART_HELD]);

	// QUEUE. No tick between the first start and the last, so the four are queued before any has begun.
	static cd_read_t reads[CDR_QUEUE_READS];
	const uint32_t bytes = CDR_QUEUE_READS * CDR_QUEUE_LENGTH;

	memset(_buf300, 0, bytes);
	_field_wait();

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	for (uint32_t i = 0; i < CDR_QUEUE_READS; i++) {
		reads[i] = (cd_read_t){
			.fad = _entries[F300].starting_fad, .offset = i * CDR_QUEUE_LENGTH, .length = CDR_QUEUE_LENGTH,
			.buffer = _buf300 + i * CDR_QUEUE_LENGTH, .done = _queue_done, .work = (void *)(uintptr_t)(i + 1),
			.priority = priorities[i]
		};
		CHECK(cd_read_start(&reads[i]) == CD_READ_OK);
	}
	cpu_intc_mask_set(mask);

	for (uint32_t i = 0; i < CDR_ORDER_FRAMES_MAX && cd_read_busy(); i++) {
		cd_read_update();
		cd_read_idle();
		_field_wait();
	}
	cd_read_update();
	CHECK(RECORD[CDR_W_QUEUE_ORDER] == CDR_QUEUE_ORDER);

	CHECK(cd_block_sectors_read(_entries[F300].starting_fad, _buf64, bytes) == 0);
	RECORD[CDR_W_QUEUE_SAME] = memcmp(_buf64, _buf300, bytes) == 0;
	CHECK(RECORD[CDR_W_QUEUE_SAME] != 0);

	cd_read_stats_t stats;

	cd_read_stats_get(&stats);
	CHECK(stats.before == CDR_ORDER_BEFORE && stats.aside == CDR_ORDER_ASIDE);
	CHECK(stats.behind != 0);
	CHECK(_done_calls == 2 * CDR_ORDERS);
}

// ---------- VIDEO ----------

#if CDR_DISC == CDR_VIDEO

static const char * const _vnames[CDR_VPARTS] = { "WRAM", "SHOWN", "HIDDEN", "VDP1", "WRAM-S", "CRAM" };

// NBG0 as a 512x256 bitmap of 256 colours on bank A0, so a part's read is seen as it comes: two reads a cycle of its
// character patterns (ST-058-R2 Table 3.3), the other six timings the CPU's. Bank A1 keeps what Janus starts it with, no
// access at all: the bank no screen uses, as a program that sets no cycle pattern of its own has it (#1120).
static void
_video_screen(void)
{
	const vdp2_scrn_bitmap_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = VDP2_CRAM_ADDR(0),
		.bitmap_base = VDP2_VRAM_ADDR(0, 0)
	};
	vdp2_vram_cycp_bank_t reads = { .raw = 0 };

	reads.t0 = reads.t1 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t2 = reads.t3 = VDP2_VRAM_CYCP_CPU_RW;
	reads.t4 = reads.t5 = reads.t6 = reads.t7 = VDP2_VRAM_CYCP_CPU_RW;

	// Grey by the dot's value: the file's bytes, which nothing compresses, show as noise.
	for (uint32_t i = 0; i < 256; i++) {
		((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i] = RGB1555(1, i >> 3, i >> 3, i >> 3).raw;
	}
	vdp2_scrn_bitmap_format_set(&format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &reads);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG3);
	vdp2_sync();
	vdp2_sync_wait();
}

// The words of a buffer's region, filled and read back: colour RAM takes no bytes.
static void
_video_fill(uintptr_t base, uint32_t bytes)
{
	volatile uint16_t * const words = (volatile uint16_t *)base;

	for (uint32_t i = 0; i < bytes / 2; i++) {
		words[i] = CDR_VFILL;
	}
}

static const uint8_t *
_video_back(uintptr_t base, uint32_t bytes)
{
	const volatile uint16_t * const words = (const volatile uint16_t *)base;
	uint16_t * const copy = (uint16_t *)_buf300;

	_Static_assert(CDR_F300_SIZE >= CDR_VOWN_AT + 2 * CDR_VOWN_WORDS, "the read back fits");
	for (uint32_t i = 0; i < bytes / 2; i++) {
		copy[i] = words[i];
	}
	return _buf300;
}

static bool
_video_held(const uint8_t *bytes, uint32_t from, uint32_t count)
{
	for (uint32_t i = from; i < from + count; i++) {
		if (bytes[i] != (uint8_t)CDR_VFILL) {
			return false;
		}
	}
	return true;
}

// One part in one mode: the buffer filled, its reads started, waited for, and what they left read back.
static void
_video_part(uint32_t part, uint32_t mode, uintptr_t base)
{
	volatile uint32_t * const words = &RECORD[CDR_W_VIDEO + (part * CDR_VMODES + mode) * CDR_VPART_WORDS];
	const bool small = part == CDR_VPART_WRAM_SMALL || part == CDR_VPART_CRAM;
	const uint32_t own_at = small ? CDR_VOWN_SMALL_AT : CDR_VOWN_AT;
	const uint32_t region = own_at + 2 * CDR_VOWN_WORDS;
	volatile uint16_t * const own = (volatile uint16_t *)(base + own_at);
	const fad_t fad = _entries[F64].starting_fad;
	cd_read_t reads[2] = {
		{ .fad = fad, .offset = 0, .length = CDR_F64_SIZE, .buffer = (void *)base },
		{ .fad = fad, .offset = CDR_VODD_OFFSET, .length = CDR_VODD_LENGTH, .buffer = (void *)(base + CDR_VODD_AT) }
	};
	uint32_t count = 2;

	if (small) {
		reads[0] = (cd_read_t){
			.fad = fad, .offset = CDR_VODD_OFFSET, .length = CDR_VSMALL_LENGTH, .buffer = (void *)(base + CDR_VSMALL_AT)
		};
		count = 1;
	}

	_video_fill(base, region);
	vdp1_sync_wait();

	cpu_perf_t perf;
	uint32_t turn = 0;

	cpu_perf_clear(&perf);
	const uint32_t fields_before = _fields;

	cpu_perf_start(&perf);
	for (uint32_t r = 0; r < count; r++) {
		CHECK(cd_read_start(&reads[r]) == CD_READ_OK);
	}
	if (mode == CDR_MODE_WAIT) {
		for (uint32_t r = 0; r < count; r++) {
			(void)cd_read_wait(&reads[r], 0);
		}
		cpu_perf_stop(&perf);
	} else {
		uint32_t before = _fields;

		for (uint32_t frame = 0; frame < CDR_READ_FRAMES_MAX; frame++) {
			turn++;
			for (uint32_t i = 0; i < CDR_VOWN_WORDS; i++) {
				own[i] = (uint16_t)(turn + i);
			}
			(void)_frame();

			const uint32_t now = _fields;

			words[CDR_VPART_FRAMES]++;
			if (now - before > 1) {
				words[CDR_VPART_MISSED]++;
			}
			before = now;
			if (_ended(&reads[0]) && (count == 1 || _ended(&reads[1]))) {
				break;
			}
		}
		cpu_perf_stop(&perf);
		cd_read_update();
	}
	words[CDR_VPART_FIELDS] = _fields - fields_before;
	words[CDR_VPART_US] = cpu_perf_us_get(&perf);

	cd_read_stats_t stats;

	cd_read_stats_get(&stats);
	words[CDR_VPART_COST] = stats.cost;
	words[CDR_VPART_STATE] = reads[0].state;
	for (uint32_t r = 0; r < count; r++) {
		if (reads[r].state != CD_READ_STATE_DONE || reads[r].bytes != reads[r].length) {
			words[CDR_VPART_STATE] = reads[r].state;
			CHECK(false);
		}
	}

	const uint8_t * const back = _video_back(base, region);
	bool held;

	if (small) {
		words[CDR_VPART_HASH] = _bytes_hash(back + CDR_VSMALL_AT, CDR_VSMALL_LENGTH);
		held = _video_held(back, 0, CDR_VSMALL_AT) &&
		    _video_held(back, CDR_VSMALL_AT + CDR_VSMALL_LENGTH, CDR_VGUARD_BYTES);
	} else {
		words[CDR_VPART_HASH] = _bytes_hash(back, CDR_F64_SIZE);
		words[CDR_VPART_HASH_ODD] = _bytes_hash(back + CDR_VODD_AT, CDR_VODD_LENGTH);
		held = _video_held(back, CDR_F64_SIZE, CDR_VODD_AT - CDR_F64_SIZE) &&
		    _video_held(back, CDR_VODD_AT + CDR_VODD_LENGTH, CDR_VGUARD_BYTES);
	}
	words[CDR_VPART_GUARD] = held;
	CHECK(held);

	// The program's words as its last frame left them (in the blocking mode it wrote none: the fill).
	uint32_t kept = 1;

	for (uint32_t i = 0; i < CDR_VOWN_WORDS; i++) {
		if (own[i] != ((mode == CDR_MODE_BG) ? (uint16_t)(turn + i) : CDR_VFILL)) {
			kept = 0;
		}
	}
	words[CDR_VPART_OWN] = kept;
	CHECK(kept != 0);
}

// The frame buffer as a buffer, whole, in part and by the cached address; and the buffer that ends where it begins.
static void
_video_refusals(void)
{
	static const uint32_t buffers[CDR_REFUSALS][2] = {
		{ 0x25C80000UL, 16 }, { 0x25C7FFF0UL, 32 }, { 0x05C80000UL, 16 }, { 0x25C7F000UL, 0x1000 }
	};

	for (uint32_t i = 0; i < CDR_REFUSALS; i++) {
		cd_read_t read = {
			.fad = _entries[F64].starting_fad, .length = buffers[i][1], .buffer = (void *)buffers[i][0]
		};
		const int32_t ret = cd_read_start(&read);

		// Taken back at once: nothing of it is written.
		cd_read_release(&read);
		RECORD[CDR_W_VIDEO_REFUSALS + i] = (uint32_t)ret;
		CHECK(ret == ((i == CDR_REFUSALS - 1) ? CD_READ_OK : CD_READ_ERROR_ARGUMENT));
	}
}

static void
_video(void)
{
	vdp1_vram_partitions_t partitions;

	draw_list_init();
	vdp1_sync_interval_set(-1);
	vdp1_vram_partitions_get(&partitions);
	RECORD[CDR_W_VIDEO_TEXTURE] = (uint32_t)partitions.texture_base;
	CHECK(((uint32_t)partitions.texture_base & 1) == 0 && partitions.texture_size >= CDR_VOWN_AT + 2 * CDR_VOWN_WORDS);

	uint8_t * const wram = lwram_malloc(CDR_VOWN_AT + 2 * CDR_VOWN_WORDS);

	CHECK(wram != NULL);
	if (wram == NULL) {
		return;
	}
	_files_find();
	_video_screen();

	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;

	config.sectors_per_update = CD_READ_SECTORS_PER_UPDATE_MAX;
	CHECK(cd_read_config_set(&config) == CD_READ_OK);

	const uintptr_t bases[CDR_VPARTS] = {
		(uintptr_t)wram, VDP2_VRAM_ADDR(0, 0), VDP2_VRAM_ADDR(1, 0), (uintptr_t)partitions.texture_base,
		(uintptr_t)wram, VDP2_CRAM_ADDR(0x400)
	};

	// A read first, so that every part finds the drive where the one before left it.
	cd_read_t warm = { .fad = _entries[F64].starting_fad, .length = CDR_F64_SIZE, .buffer = wram };

	CHECK(cd_read_start(&warm) == CD_READ_OK);
	CHECK(cd_read_wait(&warm, 0) == CD_READ_STATE_DONE);
	(void)_frame();

	for (uint32_t mode = 0; mode < CDR_VMODES; mode++) {
		for (uint32_t part = 0; part < CDR_VPARTS; part++) {
			_video_part(part, mode, bases[part]);
		}
	}

	// What the VDPs' memories give must be what work RAM does.
	for (uint32_t mode = 0; mode < CDR_VMODES; mode++) {
		for (uint32_t part = 0; part < CDR_VPARTS; part++) {
			const uint32_t ref = (part >= CDR_VPART_WRAM_SMALL) ? CDR_VPART_WRAM_SMALL : CDR_VPART_WRAM;
			const volatile uint32_t * const at = &RECORD[CDR_W_VIDEO + (part * CDR_VMODES + mode) * CDR_VPART_WORDS];
			const volatile uint32_t * const had = &RECORD[CDR_W_VIDEO + (ref * CDR_VMODES + mode) * CDR_VPART_WORDS];

			CHECK(at[CDR_VPART_HASH] == had[CDR_VPART_HASH] && at[CDR_VPART_HASH_ODD] == had[CDR_VPART_HASH_ODD]);
		}
	}
	if (CDR_EXPECT_F64 != 0) {
		CHECK(RECORD[CDR_W_VIDEO + CDR_VPART_HASH] == CDR_EXPECT_F64);
	}

	_video_refusals();

	// The text alone: the bitmap behind it wouldn't let a photo be read.
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG3);
	vdp2_sync();
	vdp2_sync_wait();

	draw_list_begin(NULL);
	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
}

#endif

// ---------- DRIVE ----------

// Frames of the update alone until the read has ended, and one more for its end to be told; not for ever.
static void
_until(const cd_read_t *read, uint32_t bytes)
{
	for (uint32_t i = 0; i < CDR_DRIVE_FRAMES_MAX; i++) {
		if (_ended(read) || (bytes != 0 && read->bytes >= bytes)) {
			break;
		}
		cd_read_update();
		codec_stream_update();
		vdp2_sync();
		cd_read_idle();
		vdp2_sync_wait();
	}
	cd_read_update();
}

// The words of the read that have come since seen, compared through the cache and past it: the ones that differ.
static uint32_t
_stale(const cd_read_t *read, uint32_t *seen)
{
	const uintptr_t base = (uintptr_t)read->buffer;
	const uint32_t bytes = read->bytes;
	uint32_t stale = 0;

	for (; *seen < bytes; *seen += sizeof(uint32_t)) {
		if (*(volatile uint32_t *)(base + *seen) != *(volatile uint32_t *)(CPU_CACHE_THROUGH | (base + *seen))) {
			stale++;
		}
	}
	return stale;
}

// F64.BIN read into this memory, by its address in the cached partition, while the master keeps in its cache the lines
// the next sector goes to: the buffer is cleared first, so a line loaded before its words came, or in the middle of
// them, holds zeros the read must drop. Each sector is compared as soon as bytes says it is in.
static void
_memory(uint32_t memory, void *buffer)
{
	volatile uint32_t * const words = &RECORD[CDR_W_DRIVE + CDR_D_MEMORIES + memory * CDR_MEMORY_WORDS];
	const uintptr_t base = (uintptr_t)buffer & ~CPU_ADDRESS_PARTITION_MASK;
	cd_read_t read = {
		.fad = _entries[F64].starting_fad, .offset = 0, .length = CDR_F64_SIZE, .buffer = (void *)base, .done = _done
	};
	uint32_t seen = 0;
	uint32_t stale = 0;

	memset(read.buffer, 0, CDR_F64_SIZE);
	CHECK(cd_read_start(&read) == CD_READ_OK);

	for (uint32_t i = 0; i < CDR_DRIVE_FRAMES_MAX && !_ended(&read); i++) {
		const uint32_t field = _fields;

		cd_read_update();
		cd_read_idle();
		while (_fields == field && !_ended(&read)) {
			stale += _stale(&read, &seen);
			for (uint32_t at = seen; at < seen + CDFS_SECTOR_SIZE && at < CDR_F64_SIZE; at += CPU_CACHE_LINE_SIZE) {
				_probe_sink = *(volatile uint32_t *)(base + at);
			}
		}
	}
	cd_read_update();
	stale += _stale(&read, &seen);

	words[CDR_MEMORY_STALE] = stale;
	words[CDR_MEMORY_HASH] = _bytes_hash(read.buffer, CDR_F64_SIZE);
	CHECK(read.state == CD_READ_STATE_DONE && seen == CDR_F64_SIZE);
	CHECK(stale == 0);
	if (CDR_EXPECT_F64 != 0) {
		CHECK(words[CDR_MEMORY_HASH] == CDR_EXPECT_F64);
	}
}

// CDR_PROBE_READS word reads of one address with every interrupt masked, in the FRT's counts: one loop for the three
// addresses, so its own instructions cost the same in each.
static uint32_t __noinline
_probe(const volatile uint16_t *address)
{
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t sink = 0;

	cpu_intc_mask_set(15);

	const uint16_t from = cpu_frt_count_get();

	for (uint32_t i = 0; i < CDR_PROBE_READS; i++) {
		sink += *address;
	}

	const uint16_t to = cpu_frt_count_get();

	cpu_intc_mask_set(mask);
	_probe_sink = sink;
	return (uint16_t)(to - from);
}

static void
_drive(void)
{
	uint8_t * const big = lwram_malloc(CDR_F1M_SIZE);

	CHECK(big != NULL);
	if (big == NULL) {
		return;
	}
	_files_find();

	volatile uint32_t * const d = &RECORD[CDR_W_DRIVE];

	// A byte range: neither end on a sector's.
	cd_read_t range = {
		.fad = _entries[F1M].starting_fad, .offset = CDR_RANGE_OFFSET, .length = CDR_RANGE_LENGTH,
		.buffer = _buf300, .done = _done
	};

	CHECK(cd_read_start(&range) == CD_READ_OK);
	_until(&range, 0);
	d[CDR_D_RANGE_HASH] = _bytes_hash(_buf300, CDR_RANGE_LENGTH);
	d[CDR_D_RANGE_STATE] = range.state;
	CHECK(range.state == CD_READ_STATE_DONE && range.bytes == CDR_RANGE_LENGTH);
	if (CDR_EXPECT_RANGE != 0) {
		CHECK(d[CDR_D_RANGE_HASH] == CDR_EXPECT_RANGE);
	}

	// Taken back halfway, and another read after it.
	cd_read_t whole = {
		.fad = _entries[F1M].starting_fad, .offset = 0, .length = CDR_F1M_SIZE, .buffer = big, .done = _done
	};

	CHECK(cd_read_start(&whole) == CD_READ_OK);
	_until(&whole, CDR_CANCEL_AT);
	cd_read_cancel(&whole);
	d[CDR_D_CANCEL_STATE] = whole.state;
	d[CDR_D_CANCEL_BYTES] = whole.bytes;
	CHECK(whole.state == CD_READ_STATE_CANCELLED && whole.bytes >= CDR_CANCEL_AT && whole.bytes < CDR_F1M_SIZE);

	cd_read_t after = {
		.fad = _entries[F300].starting_fad, .offset = 0, .length = CDR_F300_SIZE, .buffer = _buf300, .done = _done
	};

	CHECK(cd_read_start(&after) == CD_READ_OK);
	_until(&after, 0);
	d[CDR_D_AFTER_HASH] = _bytes_hash(_buf300, CDR_F300_SIZE);
	d[CDR_D_AFTER_STATE] = after.state;
	CHECK(after.state == CD_READ_STATE_DONE);
	if (CDR_EXPECT_F300 != 0) {
		CHECK(d[CDR_D_AFTER_HASH] == CDR_EXPECT_F300);
	}

	// A cd_block_sectors_read() in the middle of a read: both whole.
	cd_read_stats_t stats;

	CHECK(cd_read_start(&whole) == CD_READ_OK);
	_until(&whole, CDR_MIDDLE_AT);
	CHECK(!_ended(&whole));
	d[CDR_D_MIDDLE_RET] = (uint32_t)cd_block_sectors_read(_entries[F64].starting_fad, _buf64, CDR_F64_SIZE);
	d[CDR_D_MIDDLE_HASH] = _bytes_hash(_buf64, CDR_F64_SIZE);
	_until(&whole, 0);
	d[CDR_D_BIG_HASH] = _bytes_hash(big, CDR_F1M_SIZE);
	d[CDR_D_BIG_STATE] = whole.state;
	cd_read_stats_get(&stats);
	d[CDR_D_YIELDED] = stats.yielded;
	CHECK(d[CDR_D_MIDDLE_RET] == 0 && whole.state == CD_READ_STATE_DONE && stats.yielded >= 1);
	if (CDR_EXPECT_F64 != 0 && CDR_EXPECT_F1M != 0) {
		CHECK(d[CDR_D_MIDDLE_HASH] == CDR_EXPECT_F64 && d[CDR_D_BIG_HASH] == CDR_EXPECT_F1M);
	}

	// A sound from the disc: a read is refused while it plays, and a play while a read is queued.
	codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
	codec_stream_file_t file;
	const codec_stream_play_t play = { .level = 0, .pan = 0, .loop = true, .loop_start = CDR_LOOP_START };

	config.slot = SLOT;
	config.blocks = BLOCKS;
	scsp_sound_init();
	CHECK(codec_stream_init(&config) == CODEC_STREAM_OK);
	CHECK(codec_stream_file_open("LONG.QOA", &file) == CODEC_STREAM_OK);
	CHECK(codec_stream_play(&file, &play) == CODEC_STREAM_OK);

	cd_read_t small = {
		.fad = _entries[F64].starting_fad, .offset = 0, .length = CDR_F64_SIZE, .buffer = _buf64, .done = _done
	};

	for (uint32_t i = 0; i < CDR_DRIVE_FRAMES_MAX && codec_stream_state_get() != CODEC_STREAM_PLAYING; i++) {
		codec_stream_update();
		vdp2_sync();
		vdp2_sync_wait();
	}
	d[CDR_D_STREAM_PLAY] = codec_stream_state_get();
	d[CDR_D_START_STREAM] = (uint32_t)cd_read_start(&small);
	codec_stream_stop();
	d[CDR_D_START_AFTER] = (uint32_t)cd_read_start(&small);
	d[CDR_D_PLAY_BUSY] = (uint32_t)codec_stream_play(&file, &play);
	_until(&small, 0);
	CHECK(d[CDR_D_STREAM_PLAY] == CODEC_STREAM_PLAYING);
	CHECK((int32_t)d[CDR_D_START_STREAM] == CD_READ_ERROR_STREAM);
	CHECK((int32_t)d[CDR_D_START_AFTER] == CD_READ_OK);
	CHECK((int32_t)d[CDR_D_PLAY_BUSY] == CODEC_STREAM_ERROR_BUSY);
	CHECK(small.state == CD_READ_STATE_DONE);

	// A packed file read in the background and unpacked, against fs_load().
	cdfs_path_entry_t packed_entry;

	CHECK(cdfs_path_find("BIG.BIN", &packed_entry) == 0);

	uint8_t * const packed = malloc(packed_entry.size);

	CHECK(packed != NULL);
	if (packed != NULL) {
		cd_read_t read = {
			.fad = packed_entry.starting_fad, .offset = 0, .length = packed_entry.size, .buffer = packed,
			.done = _done
		};
		size_t size = 0;
		size_t load_size = 0;

		CHECK(cd_read_start(&read) == CD_READ_OK);
		_until(&read, 0);
		CHECK(read.state == CD_READ_STATE_DONE);
		d[CDR_D_PACKED_STATUS] = fs_unpack(packed, packed_entry.size, _buf300, CDR_F300_SIZE, &size);
		d[CDR_D_PACKED_HASH] = _bytes_hash(_buf300, (uint32_t)size);
		free(packed);

		d[CDR_D_LOAD_STATUS] = fs_load("BIG.BIN", big, CDR_F1M_SIZE, &load_size);
		d[CDR_D_LOAD_HASH] = _bytes_hash(big, (uint32_t)load_size);
		CHECK(d[CDR_D_PACKED_STATUS] == FS_LOAD_OK && d[CDR_D_LOAD_STATUS] == FS_LOAD_OK);
		CHECK(size == CDR_PACKED_SIZE && load_size == CDR_PACKED_SIZE);
		CHECK(d[CDR_D_PACKED_HASH] == d[CDR_D_LOAD_HASH]);
		if (CDR_EXPECT_PACKED != 0) {
			CHECK(d[CDR_D_PACKED_HASH] == CDR_EXPECT_PACKED);
		}
	}

	// Each memory a sector may go to, right in the cache at the read's end.
	_memory(CDR_MEMORY_HWRAM, _buf64);
	_memory(CDR_MEMORY_LWRAM, big);
	dram_cart_init();
	d[CDR_D_CART_SIZE] = dram_cart_size_get();
	if (d[CDR_D_CART_SIZE] != 0) {
		_memory(CDR_MEMORY_CART, dram_cart_area_get());
	}

	d[CDR_D_DONE_CALLS] = _done_calls;
	CHECK(_done_calls == CDR_DRIVE_DONE_CALLS + ((d[CDR_D_CART_SIZE] != 0) ? 1 : 0));

	// The A-Bus probe, with no read queued: the loop's own cost, the control, the CD block's register.
	CHECK(!cd_read_busy());
	d[CDR_D_PROBE_CACHED] = _probe(&_probe_word);
	d[CDR_D_PROBE_WRAM] = _probe((const volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_probe_word));
	d[CDR_D_PROBE_HIRQ] = _probe(PROBE_HIRQ);
	CHECK(d[CDR_D_PROBE_CACHED] != 0 && d[CDR_D_PROBE_WRAM] > d[CDR_D_PROBE_CACHED]);
}

// ---------- The screen ----------

static const char *
_verdict(void)
{
	return (RECORD[CDR_W_FAILED] == 0) ? "PASS" : "FAIL";
}

static const char *
_disc_name(void)
{
	switch (CDR_DISC) {
	case CDR_BG:
		return "BG";
	case CDR_SYNC:
		return "SYNC (control)";
	case CDR_CPU:
		return "CPU (the copy's control)";
	case CDR_WORK:
		return "WORK";
	case CDR_ALT:
		return "ALT";
	case CDR_ORDER:
		return "ORDER";
	case CDR_VIDEO:
		return "VIDEO";
	default:
		return "DRIVE";
	}
}

// Counts of the FRT in microseconds.
static unsigned long
_us(uint64_t counts)
{
	return (RECORD[CDR_W_FRT_1MS] != 0) ? (unsigned long)(counts * 1000ULL / RECORD[CDR_W_FRT_1MS]) : 0;
}

static void
_show(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE "\n");
	dbgio_printf("disc %s\n\n", _disc_name());

#if CDR_DISC == CDR_ALT
	static const char * const names[CDR_PARTS] = { "ALTERNATE", "HELD", "FULL" };

	dbgio_printf("part frames fields starved\n");
	for (uint32_t p = 0; p < CDR_PARTS; p++) {
		const volatile uint32_t * const words = &RECORD[CDR_W_PARTS + p * CDR_PART_WORDS];
		const uint32_t expect = _expect[(p == CDR_PART_ALTERNATE) ? F300 : F64];

		dbgio_printf("%-9s %lu %lu %lu\n", names[p], (unsigned long)words[CDR_PART_FRAMES],
		    (unsigned long)words[CDR_PART_FIELDS], (unsigned long)words[CDR_PART_STARVED]);
		dbgio_printf("  %lu bytes st %lu %08lX %s\n", (unsigned long)words[CDR_PART_BYTES],
		    (unsigned long)words[CDR_PART_STATE], (unsigned long)words[CDR_PART_HASH],
		    (expect == 0) ? "?" : (words[CDR_PART_HASH] == expect) ? "ok" : "BAD");
	}
#elif CDR_DISC == CDR_ORDER
	static const char * const names[CDR_ORDERS] = { "CUT", "PASS" };
	static const uint32_t most[CDR_ORDERS] = { CDR_CUT_SECTORS, CDR_PASS_SECTORS };

	for (uint32_t p = 0; p < CDR_ORDERS; p++) {
		const volatile uint32_t * const words = &RECORD[CDR_W_ORDER + p * CDR_OPART_WORDS];

		dbgio_printf("%-4s low took %lu bytes, max %lu\n", names[p],
		    (unsigned long)(words[CDR_OPART_BEGAN] - words[CDR_OPART_FROM]),
		    (unsigned long)(most[p] * CDFS_SECTOR_SIZE));
		dbgio_printf("  then %lu st %lu, %lu frames\n", (unsigned long)(words[CDR_OPART_ENDED] - words[CDR_OPART_BEGAN]),
		    (unsigned long)words[CDR_OPART_STATE_THEN], (unsigned long)words[CDR_OPART_FRAMES]);
		dbgio_printf("  held %lu us, dma to sound %lu us\n", _us(words[CDR_OPART_HELD]),
		    _us(words[CDR_OPART_TRANSFER]));
		dbgio_printf("  high %08lX %s low %08lX %s\n", (unsigned long)words[CDR_OPART_HIGH_HASH],
		    (CDR_EXPECT_F64 == 0) ? "?" : (words[CDR_OPART_HIGH_HASH] == CDR_EXPECT_F64) ? "ok" : "BAD",
		    (unsigned long)words[CDR_OPART_LOW_HASH],
		    (CDR_EXPECT_LOW == 0) ? "?" : (words[CDR_OPART_LOW_HASH] == CDR_EXPECT_LOW) ? "ok" : "BAD");
		dbgio_printf("  low st %lu, beside it %s\n", (unsigned long)words[CDR_OPART_LOW_STATE],
		    (words[CDR_OPART_GUARD] != 0) ? "ok" : "BAD");
	}
	dbgio_printf("QUEUE %04lX, bytes %s\n", (unsigned long)RECORD[CDR_W_QUEUE_ORDER],
	    (RECORD[CDR_W_QUEUE_SAME] != 0) ? "ok" : "BAD");
	dbgio_printf("before %lu aside %lu behind %lu us\n", (unsigned long)CDR_STAT(before),
	    (unsigned long)CDR_STAT(aside), _us(CDR_STAT(behind)));
#elif CDR_DISC == CDR_VIDEO
	// Each part in the background and blocking: frames, frames missed, milliseconds and blocking milliseconds.
	dbgio_printf("part   fr miss   ms  wait ms\n");
	for (uint32_t p = 0; p < CDR_VPARTS; p++) {
		const volatile uint32_t * const bg = &RECORD[CDR_W_VIDEO + (p * CDR_VMODES + CDR_MODE_BG) * CDR_VPART_WORDS];
		const volatile uint32_t * const wait =
		    &RECORD[CDR_W_VIDEO + (p * CDR_VMODES + CDR_MODE_WAIT) * CDR_VPART_WORDS];

		dbgio_printf("%-6s %3lu %3lu %5lu %5lu\n", _vnames[p], (unsigned long)bg[CDR_VPART_FRAMES],
		    (unsigned long)bg[CDR_VPART_MISSED], (unsigned long)(bg[CDR_VPART_US] / 1000),
		    (unsigned long)(wait[CDR_VPART_US] / 1000));
	}
	dbgio_printf("refused %ld %ld %ld, taken %ld\n", (long)RECORD[CDR_W_VIDEO_REFUSALS],
	    (long)RECORD[CDR_W_VIDEO_REFUSALS + 1], (long)RECORD[CDR_W_VIDEO_REFUSALS + 2],
	    (long)RECORD[CDR_W_VIDEO_REFUSALS + 3]);
#elif CDR_DISC != CDR_DRIVE
	const uint32_t base_frames = RECORD[CDR_W_BASE_FRAMES];
	const uint32_t frames = RECORD[CDR_W_FRAMES];
	const uint32_t base_idle = (base_frames != 0) ? RECORD[CDR_W_BASE_IDLE_SUM] / base_frames : 0;
	// A turn's nanoseconds, from the calibration; the base frames' free time and their work and draw, a frame.
	const uint32_t turn_ns = (RECORD[CDR_W_CALIBRATE_TURNS] != 0) ?
	    (uint32_t)((uint64_t)RECORD[CDR_W_CALIBRATE_US] * 1000ULL / RECORD[CDR_W_CALIBRATE_TURNS]) : 0;

	dbgio_printf("base frames %lu fields %lu\n", (unsigned long)base_frames,
	    (unsigned long)RECORD[CDR_W_BASE_FIELDS]);
	dbgio_printf("base idle min %lu avg %lu\n", (unsigned long)RECORD[CDR_W_BASE_IDLE_MIN], (unsigned long)base_idle);
	dbgio_printf("turn %lu ns  free %lu us\n", (unsigned long)turn_ns,
	    (unsigned long)((uint64_t)base_idle * turn_ns / 1000ULL));
	dbgio_printf("work %lu us  draw %lu us\n",
	    (unsigned long)((base_frames != 0) ? RECORD[CDR_W_BASE_WORK_US] / base_frames : 0),
	    (unsigned long)((base_frames != 0) ? RECORD[CDR_W_BASE_DRAW_US] / base_frames : 0));
	dbgio_printf("read frames %lu fields %lu\n", (unsigned long)frames, (unsigned long)RECORD[CDR_W_FIELDS]);
	dbgio_printf("missed %lu  max fields %lu\n", (unsigned long)RECORD[CDR_W_MISSED],
	    (unsigned long)RECORD[CDR_W_FIELDS_MAX]);
	dbgio_printf("read work %lu us  draw %lu us\n",
	    (unsigned long)((frames != 0) ? RECORD[CDR_W_READ_WORK_US] / frames : 0),
	    (unsigned long)((frames != 0) ? RECORD[CDR_W_READ_DRAW_US] / frames : 0));
	dbgio_printf("read idle min %lu avg %lu\n", (unsigned long)RECORD[CDR_W_IDLE_MIN],
	    (unsigned long)((frames != 0) ? RECORD[CDR_W_IDLE_SUM] / frames : 0));
	dbgio_printf("read %lu us, %lu sectors\n", (unsigned long)RECORD[CDR_W_READ_US],
	    (unsigned long)RECORD[CDR_W_READ_SECTORS]);
	if (RECORD[CDR_W_READ_US] != 0) {
		dbgio_printf("rate %lu sectors/s\n",
		    (unsigned long)((uint64_t)RECORD[CDR_W_READ_SECTORS] * 1000000ULL / RECORD[CDR_W_READ_US]));
	}
	for (uint32_t f = 0; f < CDR_FILES; f++) {
		const uint32_t at = CDR_W_FILES + f * CDR_FILE_WORDS;

		dbgio_printf("%-8s %08lX %s st %lu fr %lu\n", _names[f], (unsigned long)RECORD[at + CDR_FILE_HASH],
		    (_expect[f] == 0) ? "?" : (RECORD[at + CDR_FILE_HASH] == _expect[f]) ? "ok" : "BAD",
		    (unsigned long)RECORD[at + CDR_FILE_STATE], (unsigned long)RECORD[at + CDR_FILE_FRAME]);
	}
#else
	for (uint32_t i = 0; i < CDR_DRIVE_WORDS; i++) {
		dbgio_printf("%2lu %08lX%s", (unsigned long)i, (unsigned long)RECORD[CDR_W_DRIVE + i],
		    ((i % 3 == 2) || (i + 1 == CDR_DRIVE_WORDS)) ? "\n" : "  ");
	}
	// The probe's reads past the loop's own, in nanoseconds a read: the FRT's counts at its counts a millisecond.
	// cd_read.py turns them into the CPU's cycles.
	const volatile uint32_t * const d = &RECORD[CDR_W_DRIVE];
	const uint32_t cached = d[CDR_D_PROBE_CACHED];
	const uint64_t per = (uint64_t)RECORD[CDR_W_FRT_1MS] * CDR_PROBE_READS;

	if (per != 0) {
		dbgio_printf("abus hirq %lu ns  wram %lu ns\n",
		    (unsigned long)((uint64_t)(d[CDR_D_PROBE_HIRQ] - cached) * 1000000ULL / per),
		    (unsigned long)((uint64_t)(d[CDR_D_PROBE_WRAM] - cached) * 1000000ULL / per));
	}
#endif
	dbgio_printf("\nticks %lu cmds %lu sectors %lu\n", (unsigned long)CDR_STAT(ticks), (unsigned long)CDR_STAT(commands),
	    (unsigned long)CDR_STAT(sectors));
	dbgio_printf("yield %lu resume %lu again %lu full %lu\n", (unsigned long)CDR_STAT(yielded),
	    (unsigned long)CDR_STAT(resumed), (unsigned long)CDR_STAT(read_again), (unsigned long)CDR_STAT(slice_full));
	// A take's cost as the windows count it; who copied the sectors and the DMAC's time for one; and the master's: the
	// last sectors', and all the ticks' over the sectors.
	dbgio_printf("windows %lu cost %lu us late %lu\n", (unsigned long)CDR_STAT(windows), _us(CDR_STAT(cost)),
	    (unsigned long)CDR_STAT(late));
	dbgio_printf("by dma %lu, %lu us  by cpu %lu\n", (unsigned long)CDR_STAT(dma), _us(CDR_STAT(transfer)),
	    (unsigned long)CDR_STAT(cpu));
	if (CDR_STAT(sectors) != 0) {
		dbgio_printf("master %lu us/sector, all %lu\n", _us(CDR_STAT(master)),
		    _us(CDR_STAT(frt)) / CDR_STAT(sectors));
	}
	// Taken with no window: ALT's FULL part's, and none in the discs whose frames have an idle.
	dbgio_printf("starved %lu\n", (unsigned long)CDR_STAT(starved));
	// The V blanks a sector was under way at, and the changes that waited a field for one (#982).
	dbgio_printf("at blank %lu  late changes %lu\n", (unsigned long)CDR_STAT(blank),
	    (unsigned long)vdp1_sync_change_late_get());
	dbgio_printf("\n%s  line %lu\n", _verdict(), (unsigned long)RECORD[CDR_W_FAILED]);
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 4, 8));
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE "\nrunning...\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < CDR_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[CDR_W_MAGIC] = CDR_MAGIC;
	RECORD[CDR_W_DISC] = CDR_DISC;
	RECORD[CDR_W_FRT_1MS] = cpu_frt_count_1ms_get();

	cpu_perf_init();
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	CHECK(cd_block_init() == 0);

#if CDR_DISC == CDR_DRIVE
	_drive();
#elif CDR_DISC == CDR_ALT
	_alt();
#elif CDR_DISC == CDR_ORDER
	_order();
#elif CDR_DISC == CDR_VIDEO
	_video();
#else
	_workload();
#endif

	_stats_record();
	// Who copied the sectors: the CPU in its own disc, the DMAC every one in the others.
#if CDR_DISC == CDR_CPU
	CHECK(CDR_STAT(sectors) != 0 && CDR_STAT(cpu) == CDR_STAT(sectors) && CDR_STAT(dma) == 0);
#elif CDR_DISC != CDR_SYNC
	CHECK(CDR_STAT(sectors) != 0 && CDR_STAT(dma) == CDR_STAT(sectors) && CDR_STAT(cpu) == 0);
#endif
	RECORD[CDR_W_DONE] = CDR_DONE;

	while (true) {
		_show();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
