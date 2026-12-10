/**
 *    Name:         cd_read_test.h
 *    Description:  The background read test's numbers (#682): what each disc does, the files it reads, and the record
 *                  it leaves in VDP2 VRAM for sdk/tests/cd_read.py. Only numbers: the script reads it too.
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_READ_TEST_H
#define CD_READ_TEST_H

// The discs (CDR_DISC):
//  - BG: a fixed workload draws at 60 frames a second (variable interval, #604), first CDR_BASE_FRAMES frames with no
//    read, then with the three files read in the background (cd_read_start(), queued in one frame); the record has the
//    fields each frame took, the master's free time each frame, the time and the hashes.
//  - SYNC, BG's control: the same frames, the same files read in the same frame with cd_block_sectors_read(); it must
//    miss frames.
//  - DRIVE: a byte range of a file, a read taken back halfway, a cd_block_sectors_read() in the middle of a read, a
//    sound that plays from the disc against a read (each refuses the other), and a packed file read in the background
//    and unpacked with fs_unpack() against fs_load().
#define CDR_BG			1
#define CDR_SYNC		2
#define CDR_DRIVE		3

// The files cd_read.py writes: bytes nothing compresses (audio_stream.py's Lcg). 64 KB, an odd size whose last
// sector is part of one, and 999,999 bytes, the largest odd size under a MB that low work RAM's heap holds (lwram.h).
#define CDR_FILES		3
#define CDR_F64_SIZE		65536
#define CDR_F300_SIZE		300001
#define CDR_F1M_SIZE		999999
#define CDR_F64_SEED		0x0682A064UL
#define CDR_F300_SEED		0x0682A300UL
#define CDR_F1M_SEED		0x0682A1F1UL

// DRIVE's range: from this byte of F1M.BIN, this many bytes (neither a sector's multiple).
#define CDR_RANGE_OFFSET	12345
#define CDR_RANGE_LENGTH	100000
// DRIVE's read taken back once it has this many bytes, and the read in the middle of another once that one has these.
#define CDR_CANCEL_AT		200000
#define CDR_MIDDLE_AT		100000
// DRIVE's packed file (COMPRESSED): bytes of a small alphabet with short repeats, as cd_load's BIG.BIN.
#define CDR_PACKED_SIZE		131072
#define CDR_PACKED_SEED		0x0682B16BUL

// LONG.QOA, audio_stream.py's: DRIVE plays it from the disc to see a read refused, and a play refused.
#define CDR_LONG_SAMPLES	250007
#define CDR_LOOP_START		41237

// The workload, each frame of BG and SYNC: the master turns CDR_WORK_LOOPS times in a loop of its own, and the VDP1
// draws CDR_POLYGONS polygons of CDR_POLYGON_SIZE dots a side. The two go one after the other in a field: the master
// submits the list, the VDP1 draws it, and the frame buffers change at the first V blank after its end (libgame2d's
// frame.c), so both must end before VBLANK-IN for a frame a field. The native's first run (10-12-2026) had 40,000
// turns and squares of 48: two fields a frame with no read. //? Sized on the native, not measured on the console: the
// record's base frames say.
#define CDR_WORK_LOOPS		24000
#define CDR_POLYGONS		48
#define CDR_POLYGON_SIZE	32

// The frames: BG's and SYNC's with no read first, and the most a disc waits for its reads.
#define CDR_BASE_FRAMES		60
#define CDR_READ_FRAMES_MAX	1200
#define CDR_DRIVE_FRAMES_MAX	900
// What BG must reach of a 2x drive's 150 sectors a second, in percent, from its first read's start to its last read's
// end: three files, so three seeks among the sectors. //? Set from the native's first run (docs/decisions.md, #682).
#define CDR_DRIVE_SECTORS_PER_SECOND	150
#define CDR_THROUGHPUT_MIN_PERCENT	80

// The record, where tests/audio_stream and cd_load have theirs: VDP2 VRAM from this offset, 32-bit words.
#define CDR_RECORD_OFFSET	0x5E000
#define CDR_MAGIC		0x43445244UL
#define CDR_DONE		0x444F4E45UL
#define CDR_W_MAGIC		0
#define CDR_W_DISC		1
#define CDR_W_DONE		2
// The first result that wasn't what it should, as the line in main.c, or 0.
#define CDR_W_FAILED		3
// cd_read_stats_t, in its order, at the disc's end.
#define CDR_W_STATS		4
#define CDR_STATS_WORDS		11
// BG's and SYNC's frames: before the reads, the frames, the master's free time each frame (CDR_W_*_IDLE_*: turns of
// the wait for the sync, min and sum), and the fields.
#define CDR_W_BASE_FRAMES	15
#define CDR_W_BASE_IDLE_MIN	16
#define CDR_W_BASE_IDLE_SUM	17
#define CDR_W_BASE_FIELDS	18
// From the frame the reads start to the frame they have all ended.
#define CDR_W_FRAMES		19
#define CDR_W_FIELDS		20
#define CDR_W_MISSED		21
#define CDR_W_FIELDS_MAX	22
#define CDR_W_IDLE_MIN		23
#define CDR_W_IDLE_SUM		24
// The reads' time, from the first's start to the last's end, in microseconds (cpu_perf), and their sectors.
#define CDR_W_READ_US		25
#define CDR_W_READ_SECTORS	26
// What CDR_CALIBRATE_TURNS turns of the wait take, in microseconds (cpu_perf), timed in an empty frame's wait: a
// turn's time, which makes the free time's turns microseconds. The native's turn is about 1.1 us: 8000 turns are some
// 9 ms, inside the field the empty frame waits.
#define CDR_W_TURN_US		27
#define CDR_CALIBRATE_TURNS	8000
// Each file's hash, bytes, state and the frame of the window it ended in (CDR_FILE_WORDS each).
#define CDR_W_FILES		28
#define CDR_FILE_HASH		0
#define CDR_FILE_BYTES		1
#define CDR_FILE_STATE		2
#define CDR_FILE_FRAME		3
#define CDR_FILE_WORDS		4
// The FRT's counts a millisecond (cpu_frt_count_1ms_get()): the stats' frt in time.
#define CDR_W_FRT_1MS		40
// DRIVE's results.
#define CDR_W_DRIVE		41
#define CDR_D_RANGE_HASH	0
#define CDR_D_RANGE_STATE	1
#define CDR_D_CANCEL_STATE	2
#define CDR_D_CANCEL_BYTES	3
#define CDR_D_AFTER_HASH	4
#define CDR_D_AFTER_STATE	5
#define CDR_D_MIDDLE_RET	6
#define CDR_D_MIDDLE_HASH	7
#define CDR_D_BIG_HASH		8
#define CDR_D_BIG_STATE		9
#define CDR_D_YIELDED		10
#define CDR_D_STREAM_PLAY	11
#define CDR_D_START_STREAM	12
#define CDR_D_START_AFTER	13
#define CDR_D_PLAY_BUSY		14
#define CDR_D_PACKED_STATUS	15
#define CDR_D_PACKED_HASH	16
#define CDR_D_LOAD_STATUS	17
#define CDR_D_LOAD_HASH		18
#define CDR_D_DONE_CALLS	19
#define CDR_DRIVE_WORDS		20
#define CDR_RECORD_WORDS	(CDR_W_DRIVE + CDR_DRIVE_WORDS)

// The values of Janus's enums and statuses the record holds, for cd_read.py (main.c checks they are Janus's):
// cd_read_state_t's, codec_stream_state_t's PLAYING, cd_read_start()'s and codec_stream_play()'s refusals.
#define CDR_STATE_QUEUED	1
#define CDR_STATE_READING	2
#define CDR_STATE_DONE		3
#define CDR_STATE_CANCELLED	4
#define CDR_STATE_FAILED	5
#define CDR_STREAM_PLAYING	2
#define CDR_ERROR_STREAM	(-2)
#define CDR_ERROR_BUSY		(-6)

// FNV-1a over 32-bit words, for the files; a file's last word has zeros after its last byte (audio_stream's).
#define CDR_FNV_OFFSET		0x811C9DC5UL
#define CDR_FNV_PRIME		0x01000193UL

#endif /* CD_READ_TEST_H */
