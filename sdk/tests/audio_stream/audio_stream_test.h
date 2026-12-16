/**
 *    Name:         audio_stream_test.h
 *    Description:  The streamed sound test's numbers (#17): what each disc does, and the record it leaves in VDP2 VRAM
 *                  for sdk/tests/audio_stream.py. Only numbers: the script reads it too.
 *    Version:      0.1.4
 *    Created:      30-11-2026
 *    Modified:     16-12-2026 (0.1.4: the flags found before each sector's transfer, #821);
 *                  15-12-2026 (0.1.3: where the first bad header was; 0.1.2: the transfers answered WAIT;
 *                  0.1.1: read_again by its reason, #821);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef AUDIO_STREAM_TEST_H
#define AUDIO_STREAM_TEST_H

// The discs (AST_DISC): a sound that loops, decoded by the master, by the slave, and from a wrong loop point (the
// control); a voice that ends, then a play that is stopped, then the voice again; the other ways to read the disc
// while a sound plays; delays of the program and of the drive; a file with a broken frame; and what it all costs.
#define AST_LOOP		1
#define AST_SLAVE		2
#define AST_WRONG_LOOP		3
#define AST_VOICE		4
#define AST_READS		5
#define AST_LATE		6
#define AST_BROKEN		7
#define AST_COST_MASTER		8
#define AST_COST_SLAVE		9

// LONG.QOA, stereo at 44.1 kHz, and where it loops from: not a frame's start, nor a slice's, nor a block's.
#define AST_LONG_SAMPLES	250007
#define AST_LOOP_START		41237
// VOICE.QOA, mono at 22,050 Hz.
#define AST_VOICE_SAMPLES	30011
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

// AST_LATE's stages, one after the other, each followed by AST_LATE_AFTER frames. In the first two the program doesn't
// call codec_stream_update(); in the other two it does, and the drive is held. For the first of each there is enough
// ahead (stream.h: 464 ms of the feed, 1.8 s of the CD block), and for the second there isn't.
#define AST_LATE_STAGES		4
#define AST_LATE_BEFORE		200
#define AST_LATE_AFTER		260
#define AST_LATE_STALL_SHORT	26
#define AST_LATE_STALL_LONG	90
#define AST_LATE_HOLD_SHORT	100
#define AST_LATE_HOLD_LONG	420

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
#define AST_STATS_WORDS		34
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
// AST_LATE's underruns after each stage, and AST_READS's results: a hash of what each way read, or 0.
#define AST_W_RESULTS		(AST_W_FEED + 10)
#define AST_RESULTS		6
// Each block's hash as it is in sound RAM, the channels in turn.
#define AST_W_HASHES		(AST_W_RESULTS + AST_RESULTS)
#define AST_HASHES_MAX		512
#define AST_RECORD_WORDS	(AST_W_HASHES + AST_HASHES_MAX)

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
