/**
 *    Name:         cd_load_test.h
 *    Description:  The CD block and loading test's numbers (#392, #393, #394, #409): what each disc does, and the record
 *                  it leaves in VDP2 VRAM for sdk/tests/cd_load.py. Only numbers: the script reads it too.
 *    Version:      0.2.1
 *    Created:      01-12-2026
 *    Modified:     21-12-2026 (0.2.1: BENCH's decoder is the packed file's, #34); 03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_LOAD_TEST_H
#define CD_LOAD_TEST_H

// The discs (CDL_DISC):
//  - FILTER (#393): Set Filter Mode and Set Filter Connection on two filters, each read back with the commands that
//    get them, and filter 0's too;
//  - SECTORS (#392): a file read whole with cd_block_sectors_read(), and the first CDL_ABIN_SIZE bytes of it, timed,
//    then the whole file again with a busy VBLANK-IN, then CDL_TRANSFER_SECTORS sectors with one call of
//    cd_block_transfer_data() and one of cd_block_transfer_data_dmac(); the script reads the CD block's commands in the
//    native's --events;
//  - LOAD (#394): while a sound plays, an fopen() and a big packed file with fs_load(), and the sound's underruns;
//  - NOINIT (#394): no cd_block_init(): fopen() and fs_load() as the program's first reads;
//  - REINIT (#409): a sound plays, scsp_sound_init(), a sample loaded, the stream updated and read through;
//  - INITS (#409): codec_stream_init() many times, and the sound RAM it takes;
//  - BENCH (#394): the packed file's decoder (LZ4, #34) with and without the service, into high work RAM and VDP1
//    VRAM, and the CRC; only with the functions #394 added (CDL_BENCH_BUILT).
#define CDL_FILTER		1
#define CDL_SECTORS		2
#define CDL_LOAD		3
#define CDL_NOINIT		4
#define CDL_REINIT		5
#define CDL_INITS		6
#define CDL_BENCH		7

// LONG.QOA is audio_stream's (sdk/tests/audio_stream.py makes it): stereo at 44.1 kHz, looped from this sample.
#define CDL_LONG_SAMPLES	250007
#define CDL_LOOP_START		41237

// SECT.BIN: bytes nothing compresses, a sector less 5 short of CDL_SECT_SECTORS so its last sector is part of one.
// CDL_ABIN_SIZE is hello's A.BIN's size in #34's table (docs/decisions.md): the read #34 timed, 44 sectors.
#define CDL_SECT_SECTORS	100
#define CDL_SECT_SIZE		(CDL_SECT_SECTORS * 2048 - 5)
#define CDL_ABIN_SIZE		88248
// What fread() takes of SECT.BIN in LOAD and NOINIT.
#define CDL_FREAD_SIZE		10000

// BIG.BIN, packed by the build (COMPRESSED): bytes of a small alphabet with short repeats, so an LZ decoder unpacks
// it slowly, as it does a game's pictures and programs (#34: LZ4 15 cycles a byte and more into high work RAM, 56 and
// more into VRAM).
// Unpacked into VDP1 VRAM it takes longer than the sound's feed lasts (464 ms) with fs_load() 0.1.0.
#define CDL_BIG_SIZE		393216

// The filters FILTER sets, the mode it gives them and the partition it connects them to. Every filter's true
// connection is its own partition after cd_block_init() (the native's Reset Selector), so a partition that is no
// filter's own shows the command took. The mode's bit 0 is the file number's check; nothing reads through them here.
#define CDL_FILTERS		2
#define CDL_FILTER_A		7
#define CDL_FILTER_B		23
#define CDL_FILTER_MODE		0x01
#define CDL_FILTER_PARTITION	3
// Set Filter Connection's flags: bit 0 sets the true connection, bit 1 the false one.
#define CDL_CONNECT_TRUE	0x01

// REINIT's sample: 16-bit, of this many samples, and its words.
#define CDL_SAMPLE_SAMPLES	16384
#define CDL_SAMPLE_SEED		0x2545F491UL

// INITS: codec_stream_init() this many times with the same configuration, then once with more blocks.
#define CDL_INITS_COUNT		20
#define CDL_INITS_OTHER_BLOCKS	6

// BENCH: each way this many times, in turns that change their order (MEASUREMENT METHOD).
#define CDL_BENCH_REPS		4
#define CDL_BENCH_WAYS		4
#define CDL_BENCH_SERVICE_STEP	2048

// The frames: LOAD's before and after the loads, REINIT's after scsp_sound_init(), and how long a sound may take to
// start.
#define CDL_SETTLE_FRAMES	60
#define CDL_REINIT_FRAMES	120
#define CDL_START_FRAMES	180

// The record, where tests/audio_stream has its own: VDP2 VRAM from this offset, 32-bit words.
#define CDL_RECORD_OFFSET	0x5E000
#define CDL_MAGIC		0x43444C44UL
#define CDL_DONE		0x444F4E45UL
#define CDL_W_MAGIC		0
#define CDL_W_DISC		1
#define CDL_W_DONE		2
// The first result that wasn't what it should, as the place in main.c, or 0.
#define CDL_W_FAILED		3
#define CDL_W_STATE		4
// codec_stream_stats_t, in its order.
#define CDL_W_STATS		5
#define CDL_STATS_WORDS		10
// Whether the program was built with #393's getters and #394's service (1) or without them (0).
#define CDL_W_NEW		15
#define CDL_W_RESULTS		16
#define CDL_RESULTS		48
#define CDL_RECORD_WORDS	(CDL_W_RESULTS + CDL_RESULTS)

// FILTER's results, for each filter in turn (CDL_FILTER_WORDS each): the mode and the connection (true << 8 | false)
// of the filter and of filter 0, before and after; by the test's own Get commands (cd_block_cmd_execute()).
#define CDL_F_MODE_BEFORE	0
#define CDL_F_MODE0_BEFORE	1
#define CDL_F_MODE_AFTER	2
#define CDL_F_MODE0_AFTER	3
#define CDL_F_CONN_BEFORE	4
#define CDL_F_CONN0_BEFORE	5
#define CDL_F_CONN_AFTER	6
#define CDL_F_CONN0_AFTER	7
#define CDL_FILTER_WORDS	8

// The commands the test sends itself (cd_block_cmd_execute()), as CR1 with no parameter: Get Filter Mode (0x45) and
// Get Filter Connection (0x47). SECTORS sends the first for filter CDL_MARK_FILTER right before its reads, which
// nothing else asks for: the script's mark in the native's --events.
#define CDL_GET_MODE		0x4500
#define CDL_GET_CONNECTION	0x4700
#define CDL_MARK_FILTER		22
// The second mark, right before the cd_block_transfer_data() reads: the same command for this filter.
#define CDL_MARK_TRANSFER	21
// Get Then Delete Sector Data, in CR1's high byte; the sectors it asks for are CR4 (#392).
#define CDL_GET_DELETE		0x63

// SECTORS's results.
#define CDL_S_HASH		0
#define CDL_S_US		1
#define CDL_S_ABIN_HASH		2
#define CDL_S_ABIN_US		3
// SECT.BIN read again with a VBLANK-IN that spins CDL_BUSY_LOOPS times (some 7 ms of the master's 16.7 a frame,
// counted at the loop's 4 to 5 cycles a turn: not measured, the native's events show what the drive did meanwhile).
#define CDL_S_BUSY_HASH		4
#define CDL_S_BUSY_US		5
#define CDL_BUSY_LOOPS		25000
// SECT.BIN's first CDL_TRANSFER_SECTORS sectors with one cd_block_transfer_data() call, once the CD block holds them
// all, and again with cd_block_transfer_data_dmac() on SH-2 DMAC channel CDL_DMAC_CHANNEL. Before #392's second
// change (03-12-2026) each call took them with one 0x63 for them all, whatever the master was doing: the control that
// doesn't depend on the busy VBLANK-IN.
#define CDL_TRANSFER_SECTORS	4
#define CDL_DMAC_CHANNEL	0
#define CDL_S_TRANSFER_HASH	6
#define CDL_S_DMAC_HASH		7

// LOAD's and NOINIT's results.
#define CDL_L_UNDERRUNS_BEFORE	0
#define CDL_L_AGAIN_BEFORE	1
#define CDL_L_AGAIN_AFTER	2
#define CDL_L_FREAD_HASH	3
#define CDL_L_UNDERRUNS_LOAD	4
#define CDL_L_STATUS		5
#define CDL_L_SIZE		6
#define CDL_L_HASH		7
#define CDL_L_US		8
#define CDL_L_UNDERRUNS_AFTER	9
#define CDL_L_SILENT_AFTER	10

// REINIT's results.
#define CDL_R_FEED_BEFORE	0
#define CDL_R_SAMPLE_ADDRESS	1
#define CDL_R_SAMPLE_HASH	2
#define CDL_R_RAM_HASH		3
#define CDL_R_STATE_AFTER	4
#define CDL_R_PLAY_AFTER	5
#define CDL_R_INIT_AGAIN	6
#define CDL_R_STATE_AGAIN	7
#define CDL_R_RAM_HASH_END	8
#define CDL_R_FEED_AGAIN	9

// INITS's results.
#define CDL_I_FREE_BEFORE	0
#define CDL_I_FREE_FIRST	1
#define CDL_I_FREE_ALL		2
#define CDL_I_OK		3
#define CDL_I_OTHER		4
#define CDL_I_FREE_OTHER	5
#define CDL_I_STATE		6

// BENCH's results: the stream's bytes and the CRC's time; then each rep's time of each way, in us, way by way
// (CDL_BENCH_WAYS: plain into high work RAM, with the service there, plain into VDP1 VRAM, with the service there);
// then each way's output hash, and the service's calls in one serviced unpacking.
#define CDL_B_STREAM		0
#define CDL_B_CRC_US		1
#define CDL_B_US		2
#define CDL_B_HASHES		(CDL_B_US + CDL_BENCH_WAYS * CDL_BENCH_REPS)
#define CDL_B_CALLS		(CDL_B_HASHES + CDL_BENCH_WAYS)

// The bytes a hash takes between two of the sound's updates: 2 KB of VDP1 VRAM, read a byte at a time, is well under
// the 20 ms between two updates at 50 a second.
#define CDL_HASH_UPDATE_BYTES	2048

// FNV-1a over 32-bit words, for the files; a file's last word has zeros after its last byte (audio_stream's).
#define CDL_FNV_OFFSET		0x811C9DC5UL
#define CDL_FNV_PRIME		0x01000193UL

#endif
