/**
 *    Name:         audio_stream_test.h
 *    Description:  The streamed sound test's numbers (#17): what each disc does, and the record it leaves in VDP2 VRAM
 *                  for sdk/tests/audio_stream.py. Only numbers: the script reads it too.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.2.0: the drive shared with background reads, --shared and the disc alone, #1224);
 *                  27-12-2026 (0.1.8: AST_START's plays by the SCU's DMA, #1078);
 *                  26-12-2026 (0.1.7: the samples by the SCU's DMA, #1070);
 *                  25-12-2026 (0.1.6: the late disc's first stall within the feed's time wherever it falls, #1026);
 *                  22-12-2026 (0.1.5: two sounds at once, #487);
 *                  16-12-2026 (0.1.4: the flags found before each sector's transfer, #821);
 *                  15-12-2026 (0.1.3: where the first bad header was; 0.1.2: the transfers answered WAIT;
 *                  0.1.1: read_again by its reason, #821);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef AUDIO_STREAM_TEST_H
#define AUDIO_STREAM_TEST_H

// The discs (AST_DISC): a sound that loops, decoded by the master, by the slave, and from a wrong loop point (the
// control); a voice that ends, then a play that is stopped, then the voice again; the other ways to read the disc
// while a sound plays; delays of the program and of the drive; a file with a broken frame; what it all costs; two
// sounds at once, with a CD command from an interrupt handler between the stream's own (#487, #951), and its cost;
// a sound changed for another with no silence between (#1029); and sounds begun at a sample of the middle, paused, and
// changed at the place they were at (#1046); and, with no sound, the background reads the shared discs make (#1224).
#define AST_LOOP		1
#define AST_SLAVE		2
#define AST_WRONG_LOOP		3
#define AST_VOICE		4
#define AST_READS		5
#define AST_LATE		6
#define AST_BROKEN		7
#define AST_COST_MASTER		8
#define AST_COST_SLAVE		9
#define AST_TWO			10
#define AST_COST_TWO		11
#define AST_CHANGE		12
#define AST_START		13
#define AST_ALONE		14

// LONG.QOA, stereo at 44.1 kHz, and where it loops from: not a frame's start, nor a slice's, nor a block's.
#define AST_LONG_SAMPLES	250007
#define AST_LOOP_START		41237
// VOICE.QOA, mono at 22,050 Hz.
#define AST_VOICE_SAMPLES	30011
// VOICE32.QOA, mono at 32 kHz, the SDK's setting for speech (docs/decisions.md): sound 1's in AST_TWO and AST_COST_TWO.
#define AST_VOICE32_SAMPLES	43543
// SECOND.QOA, stereo at 44.1 kHz as LONG.QOA: what AST_CHANGE changes to.
#define AST_SECOND_SAMPLES	150013
// BROKEN.QOA is LONG.QOA with another rate in this frame's header.
#define AST_BROKEN_FRAME	7
// DATA.BIN, which the reads take, and PACK.BIN, which fs_load() does, unpacked: their bytes.
#define AST_DATA_SIZE		1000003
#define AST_PACK_SIZE		60000

// The feed's blocks on each disc but AST_VOICE's, whose blocks aren't a power of two, so the count of blocks modulo
// 65536 isn't the place in the ring.
#define AST_BLOCKS		8
#define AST_VOICE_BLOCKS	5

// The frames of AST_LOOP, AST_SLAVE and AST_WRONG_LOOP, which take the sound through its end about twice; of
// AST_COST_*; and the ones the stopped play of AST_VOICE is heard for, and the ones before the next.
#define AST_LOOP_FRAMES		720
#define AST_COST_FRAMES		600
#define AST_STOP_FRAMES		100
#define AST_GAP_FRAMES		30

// AST_CHANGE: LONG.QOA for this many frames, SECOND.QOA for as many as the next, LONG.QOA again from its first sample,
// and once it has ended in the feed, and is still heard, SECOND.QOA once more, looping.
#define AST_CHANGE_FIRST	130
#define AST_CHANGE_SECOND	70
#define AST_CHANGES		3

// AST_START: LONG.QOA from a sample before AST_LOOP_START for AST_START_FRAMES frames, and stopped; from one after it, past
// its end and into the loop, paused after AST_START_PAUSE frames for AST_START_PAUSED; and after as many again, changed for
// SECOND.QOA from a sample of its own. None of the three is a frame's first (5,120) nor a slice's (20).
#define AST_START_BEFORE	23457
#define AST_START_AFTER		187654
#define AST_START_SECOND	70001
#define AST_START_FRAMES	70
#define AST_START_PAUSE		130
#define AST_START_PAUSED	120

// AST_LATE's stages, one after the other, each followed by AST_LATE_AFTER frames. In the first two the program doesn't
// call codec_stream_update(); in the other two it does, and the drive is held. For the first of each there is enough
// ahead (stream.h: some 410 ms of the feed at the least, 1.8 s of the CD block), and for the second there isn't. N
// frames without an update are N + 1 from one to the next: 23 are 400 ms. 26, 450 ms, ran out or not by where in a block
// the slot was when they began (#1026).
#define AST_LATE_STAGES		4
#define AST_LATE_BEFORE		200
#define AST_LATE_AFTER		260
#define AST_LATE_STALL_SHORT	23
#define AST_LATE_STALL_LONG	90
#define AST_LATE_HOLD_SHORT	100
#define AST_LATE_HOLD_LONG	420

// AST_TWO: sound 0 plays LONG.QOA alone for AST_TWO_BEFORE frames; then VOICE32.QOA on sound 1 to its end, again and
// stopped after AST_TWO_STOP_FRAMES, and then looping while the other reads are done. Sound 1's slot and blocks.
#define AST_TWO_BEFORE		60
#define AST_TWO_STOP_FRAMES	40
#define AST_TWO_SLOT		6
#define AST_TWO_BLOCKS		6
// The HBlank-IN handler sends Get Status every this many lines: some 8 times a frame.
#define AST_HANDLER_LINES	32

// The frames BROKEN.QOA has to fail in.
#define AST_BROKEN_FRAMES	400

// The record, where tests/codecs has its own: VDP2 VRAM from this offset, 32-bit words.
#define AST_RECORD_OFFSET	0x5E000
#define AST_MAGIC		0x41535452UL
#define AST_DONE		0x444F4E45UL
#define AST_W_MAGIC		0
#define AST_W_DISC		1
#define AST_W_DONE		2
// The first result that wasn't what it should, as the place in main.c, or 0.
#define AST_W_FAILED		3
#define AST_W_STATE		4
// codec_stream_stats_t, in its order.
#define AST_W_STATS		5
#define AST_STATS_WORDS		36
// The feed, at the last look: its address, and its block, its offset and the block the slot is in (ENTERED).
#define AST_W_FEED		(AST_W_STATS + AST_STATS_WORDS)
#define AST_W_BLOCK		(AST_W_FEED + 1)
#define AST_W_OFFSET		(AST_W_FEED + 2)
#define AST_W_ENTERED		(AST_W_FEED + 3)
// The blocks looked at as each was written, and the ones that went by before they could be.
#define AST_W_SEEN		(AST_W_FEED + 4)
#define AST_W_MISSED		(AST_W_FEED + 5)
// The time of codec_stream_update(), in us: the calls, all of it, the longest call, and the time they were taken in.
#define AST_W_CALLS		(AST_W_FEED + 6)
#define AST_W_TIME		(AST_W_FEED + 7)
#define AST_W_LONGEST		(AST_W_FEED + 8)
#define AST_W_WALL		(AST_W_FEED + 9)
// AST_LATE's underruns after each stage, AST_READS's results (a hash of what each way read, or 0) and AST_CHANGE's.
#define AST_W_RESULTS		(AST_W_FEED + 10)
#define AST_RESULTS		11
// Each block's hash as it is in sound RAM, the channels in turn.
#define AST_W_HASHES		(AST_W_RESULTS + AST_RESULTS)
#define AST_HASHES_MAX		512
// Sound 1's codec_stream_stats_t, the underruns of its plays that ended, and the handler's calls, the ones that came
// inside codec_stream_update(), and the commands of its that failed.
#define AST_W_SECOND		(AST_W_HASHES + AST_HASHES_MAX)
#define AST_W_SECOND_UNDERRUNS	(AST_W_SECOND + AST_STATS_WORDS)
#define AST_W_HANDLER		(AST_W_SECOND_UNDERRUNS + 1)
#define AST_W_HANDLER_INSIDE	(AST_W_HANDLER + 1)
#define AST_W_HANDLER_FAILED	(AST_W_HANDLER + 2)
// AST_READS's and AST_TWO's steps of the other reads, in their order: for each, the time it took in us, sound 1's underruns
// so far, and the least samples ahead of sound 0 and of sound 1 so far.
#define AST_W_STAGES		(AST_W_HANDLER + 3)
#define AST_STAGE_WORDS		4
#define AST_STAGE_START		0	/* a second of the sounds alone */
#define AST_STAGE_FIND		1	/* cdfs_path_find() */
#define AST_STAGE_BIG		2	/* DATA.BIN in one read */
#define AST_STAGE_BIG_HASH	3	/* its hash and half a second */
#define AST_STAGE_SMALL		4	/* the single sectors */
#define AST_STAGE_FOPEN		5	/* fopen(), with its cd_block_init() */
#define AST_STAGE_FREAD		6	/* DATA.BIN by fread() */
#define AST_STAGE_FREAD_HASH	7	/* its hash and half a second */
#define AST_STAGE_LOAD		8	/* fs_load() of the packed file */
#define AST_STAGE_LOAD_AFTER	9	/* its hash and a second */
#define AST_STAGE_EMPTIED	10	/* cd_block_init() and a second and a half */
#define AST_STAGES		11
// How many of the play's samples of a channel the SCU's DMA wrote (#1070).
#define AST_W_DMA		(AST_W_STAGES + AST_STAGES * AST_STAGE_WORDS)
// The most an update of sound 0 did once its feed had been full (#1122): the samples of a channel it wrote to the feed
// and the sectors it took.
#define AST_W_MOST_SAMPLES	(AST_W_DMA + 1)
#define AST_W_MOST_SECTORS	(AST_W_DMA + 2)
// The shared discs' background reads (#1224): whether the disc is one, the reads that ended, the ones that failed or
// whose bytes weren't the file's, the pictures due and the ones late, the hash of the bytes they are compared with, and
// the longest the sound waited for the program's reads and they for it, in us (cd_read_stats_t's held and behind).
#define AST_W_SHARED		(AST_W_DMA + 3)
#define AST_W_CHUNKS		(AST_W_SHARED + 1)
#define AST_W_CHUNKS_BAD	(AST_W_SHARED + 2)
#define AST_W_PICTURES		(AST_W_SHARED + 3)
#define AST_W_LATE		(AST_W_SHARED + 4)
#define AST_W_POOL_HASH		(AST_W_SHARED + 5)
#define AST_W_HELD		(AST_W_SHARED + 6)
#define AST_W_BEHIND		(AST_W_SHARED + 7)
#define AST_RECORD_WORDS	(AST_W_SHARED + 8)

// The shared discs: each sound's buffer in sectors (codec_stream_config_t's shared_sectors: 3.6 s of LONG.QOA), and the
// program's reads, two always queued, of a chunk of DATA.BIN's first AST_POOL bytes each, in turn; a picture is due
// every AST_PICTURE_FRAMES frames and takes a chunk, of the AST_CHUNKS_HELD the program holds ahead at most, and is
// late when there is none.
#define AST_SHARED_SECTORS	64
#define AST_CHUNK		8192
#define AST_CHUNKS		16
#define AST_POOL		(AST_CHUNKS * AST_CHUNK)
#define AST_CHUNKS_HELD		4
#define AST_PICTURE_FRAMES	4

// AST_CHANGE's results for each change: the samples of a channel written to the feed before it, how many of them hadn't
// been heard yet (samples_ahead), and the least there were ahead since (samples_ahead_min).
#define AST_CHANGE_WRITTEN	0
#define AST_CHANGE_AHEAD	1
#define AST_CHANGE_LEAST	2
#define AST_CHANGE_WORDS	3

// AST_START's results: codec_stream_position_get() right before the stop and right before the pause, right after the pause
// and at the end of it; what the feed had of the play that went on when it was changed, and codec_stream_next_get() then;
// and the underruns of the plays before the last. Then, for each of those two, the samples of a channel written, and how
// many of them the SCU's DMA wrote (#1078).
#define AST_START_STOPPED_AT	0
#define AST_START_PAUSED_AT	1
#define AST_START_KEPT		2
#define AST_START_KEPT_END	3
#define AST_START_WRITTEN	4
#define AST_START_NEXT		5
#define AST_START_UNDERRUNS	6
#define AST_START_COUNTS	7

// AST_READS's results, in order.
#define AST_READ_SECTORS	0
#define AST_READ_SMALL		1
#define AST_READ_FOPEN		2
#define AST_READ_FS_LOAD	3
#define AST_READ_EMPTIED	4
// The sectors read one at a time, far from each other, and the step between them.
#define AST_SMALL_READS		12
#define AST_SMALL_STEP		37

// The first blocks' samples themselves, in VDP1 VRAM as they were in sound RAM: the channels in turn, block by block.
#define AST_COPY_SIZE		0x80000

// FNV-1a over 32-bit words, for the blocks and the files; a file's last word has zeros after its last byte.
#define AST_FNV_OFFSET		0x811C9DC5UL
#define AST_FNV_PRIME		0x01000193UL

#endif
