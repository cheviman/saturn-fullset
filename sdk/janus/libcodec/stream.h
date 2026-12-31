/**
 *    Name:         stream.h
 *    Description:  Streamed sound (#17): a QOA file plays from the disc while the game runs, without the whole sound
 *                  in work RAM or in sound RAM, and loops to the sample. Two at a time, such as music and a voice
 *                  (#487). The file system's reads go on working.
 *    Version:      0.11.0
 *    Created:      30-11-2026
 *    Modified:     31-12-2026 (0.11.0: a stream of 8- or 16-bit samples with nothing to decode, codec_stream_config_t's
 *                  pcm, #1265);
 *                  29-12-2026 (0.10.0: a sound given a buffer of the program's reads ahead into it by cd-block/read.h,
 *                  and the program's background reads go on while it plays, codec_stream_config_t's shared, #1224);
 *                  28-12-2026 (0.9.0: how much one update may do, codec_stream_config_t's update_sectors and one_share,
 *                  #1122);
 *                  27-12-2026 (0.8.1: a sound at an odd sample goes by the DMA too, #1078);
 *                  26-12-2026 (0.8.0: codec_stream_config_t's dma, #1070);
 *                  25-12-2026 (0.7.0: codec_stream_play_t's start, codec_stream_position_get, codec_stream_next_get and
 *                  codec_stream_pause, #1046);
 *                  24-12-2026 (0.6.0: codec_stream_change, #1029);
 *                  24-12-2026 (0.5.0: CODEC_STREAM_BUFFERS, each sound's buffers by what it plays, #1026);
 *                  22-12-2026 (0.4.0: two sounds at a time, by index, #487; the update sends its CD commands before
 *                  decoding, #951);
 *                  20-12-2026 (0.3.0: CODEC_STREAM_ERROR_BUSY, #682);
 *                  18-12-2026 (0.2.6: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  16-12-2026 (0.2.5: the flags found before each sector's transfer, #821);
 *                  15-12-2026 (0.2.4: the WAITs after the data, and where the first bad header was; 0.2.3: the
 *                  transfers the block answered WAIT; 0.2.2: read_again counted by its reason, and the last failed
 *                  transfer, #821);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  01-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief Streamed sound (#17): a QOA file plays from the disc while the game runs, without the whole sound in work RAM
 * or in sound RAM, and loops to the sample. The file system's reads go on working.
 */

#ifndef _JANUS_CODEC_STREAM_H_
#define _JANUS_CODEC_STREAM_H_

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cd-block.h>
#include <cpu/job.h>
#include <scsp.h>

#include "qoa.h"

#ifdef __cplusplus
extern "C" {
#endif

// How it works. Each sound goes through three buffers:
//  - the CD block's own RAM (its 200 sectors): the drive reads up to CODEC_STREAM_SECTORS_AHEAD sectors of the file
//    into a partition of it, then stops and is free until CODEC_STREAM_SECTORS_LOW are left;
//  - work RAM: the program takes sectors from there, one for each Get Then Delete Sector Data (a SAROO corrupts more
//    than one, docs/research.md), into a window of CODEC_STREAM_WINDOW_SECTORS, and decodes QOA from it;
//  - sound RAM: the decoded samples go to a feed (scsp.h), which the slots play. What isn't there in time is
//    silence and never what played before; it's counted (codec_stream_stats_t), and the sound goes on after it.
// All of it is done by codec_stream_update(), which the program calls in its loop. Nothing runs in an interrupt. Its
// commands to the CD block are sent before the decoding and their answers read after (#951), and none is out when it
// returns. A CD command of the program's that comes meanwhile from an interrupt handler is safe: it reads the stream's
// answer first and keeps it. One that moves data or takes sectors while the stream takes a sector is refused with
// CD_BLOCK_ERROR_POSTED (cd-block.h).
//
// Two sounds (#487): codec_stream_sound_*() take a sound's index, 0 or 1, and codec_stream_*() are sound 0's. Each
// has its own partition, feed, slots, window and figures, and codec_stream_update() keeps both going. There is one
// pickup, so the drive reads a range of one of them at a time, at most CODEC_STREAM_SECTORS_LOW when the other plays,
// and then gives it to the sound with the least time left of what it has; each switch is a seek. The console's own
// drive takes about 113 ms and 7.7 ms a sector for a read with a seek, and 0.7 to 1 s more after 1.5 s or more paused
// (#34, inferred from compress's medians). Music at 39.6 kHz stereo (15.6 sectors a second) has 2 s when it asks again,
// with CODEC_STREAM_SECTORS_LOW left, and the feed's 0.7 s on top; at worst it waits a long pause (1 s), the voice's 32
// sectors (0.36 s) and its own seek, 1.5 s in all. //? Two streams weren't run on a real drive; docs/decisions.md has
// the sums.
// A sound started while the other plays waits for the range under way (0.25 s at most, 0.5 the other's first) and a
// seek before its first sector comes.
//
// The time each buffer gives, for 44.1 kHz stereo (285 kbps, 17.4 sectors a second; a 2x drive reads 150):
//  - the program may go without calling codec_stream_update() for blocks - 3 blocks of the feed, 464 ms with 8, less
//    the updates that fill the block the slot has just left, three of a 60th of a second: count on some 410 ms;
//  - the drive may go without reading for the file, seeks included, as long as the sectors in the CD block last: when
//    it's asked to read there are about CODEC_STREAM_SECTORS_LOW, 1.8 s, and after it has, about twice that, 3.6 s.
// From the rates alone, then, and not from what an emulator or a SAROO does: a 2x drive reads the next 32 sectors in
// 213 ms, each 1.8 s, 12% of its time. It has the other 1.6 s of the 1.8 to get to them. When something else is
// read, that read's 32 sectors take 213 ms too and it's one seek there and one back, so the two may take 1.4 s between
// them. That is the margin of the read ahead alone. What is decoded, in the feed, is more, for when the program is
// late. //? A real drive's seek isn't in any manual we have, and wasn't measured: #634 times it on the console. The
// emulator's takes 7 ms, and a SAROO has no pickup and reads 7 times faster than a 2x drive (docs/decisions.md, #34).
//
// Other reads. While a sound with no buffer of its own (shared, below) plays, cd_block_sector_read(), cd_block_sectors_read() and all that goes through them
// (fopen's reads, fs_load(), cdfs) are done by this code (cd_block_read_hook_set()): it stops the sound's read,
// reads CODEC_STREAM_READ_SECTORS at a time, also one for each command, keeps the sound going meanwhile, and goes back
// to read ahead for it when less than CODEC_STREAM_SECTORS_LOW are left. Such a read may take as long as it wants.
// What the program does between two of them has the feed's time and no more, unless it calls cd_block_service()
// every so often, which calls codec_stream_update() while a sound plays (cd_block_service_hook_set()): fs_load()'s
// CRC and unpacking do, so a file of any size loads with no silence (#394).
// What doesn't go through those calls must leave the drive alone while a sound plays: the CD's audio
// (cd_block_cdda_play()) and the cd_block_cmd_* calls that move the pickup, connect the drive or use filter or
// partition CODEC_STREAM_PARTITION. If one does, or if cd_block_init() is called, the stream finds out and reads what
// it lost again, and a silence is heard only if that takes too long. fopen() calls cd_block_init() only when nothing
// has (cd_block_initialized()), so after codec_stream_file_open() it never does (#394).
//
// What one update does (#1122). By default the work comes in lumps: up to two sectors are copied from the CD block, and
// with a job's workers (config's workers not CPU_JOB_MASTER) twice what an update plays is decoded every time, so one
// update decodes for two and the next finds the feed full. The samples are written to the feed as they are decoded, so
// their copy to sound RAM comes in the same lumps. A program that must fit each field evens them out:
//  - update_sectors: 1 or 2 sectors an update for each sound. 44.1 kHz stereo takes 17.4 sectors a second. One sector
//    is for a program that calls every field: 60 a second, 3.4 times that. One that calls every two fields or less
//    often keeps two: with one it has 30 a second, 1.7 times, and so half as much to make up for a wait or a seek with
//    (on the native one stereo sound, with nothing else reading, went ten minutes so with no silence). With one, a
//    play or a change also takes longer to be heard.
//  - one_share: a job decodes one update's share, as the master's decoding does, and twice as much only when the feed
//    is behind (two blocks of room, or one with a window that only holds a frame). What is decoded is what is copied
//    to sound RAM, so the copy keeps to the share too. updates is what sets the share: a program that calls each field
//    says 60, also when some of its pictures take two, which the catching up makes up for. With 30 and a call each
//    field the share is two fields' worth, and the work comes every other field. A job can't go on into the next
//    frame, so its share is a frame's 256 slices in equal parts, as many as whole updates play it: 43 slices (860
//    samples) for 44.1 kHz at 60 updates a second, where a 60th of a second is 735.
//
// The drive shared with the program's reads (#1224). By default a sound and cd-block/read.h's background reads refuse
// each other. A program that reads in the background and streams its music gives the sound a buffer of its own, config's
// shared, shared_sectors and shared_mark:
//  - The sound's read ahead is then in that buffer, in work RAM, and not in the CD block: the drive's sectors go to it as
//    reads of cd-block/read.h's queue, of a priority above every other, one queue for both. When what is ahead in the
//    buffer comes down to the mark, the sound asks for all that fills it, as two reads at most (at the buffer's end and
//    at the file's), and they go first; the rest of the time the drive is the program's reads'. So each change of the
//    drive is a long read of the sound's. At half the mark, and when a sound begins or changes, the read goes at the
//    sector being taken (cd_read_t's cut) and not at the end of the range the drive is reading.
//  - A sound's second of 44.1 kHz stereo is 35.6 KB, and of 22,050 Hz mono 8.9 KB (a QOA frame of 2,072 bytes a
//    channel each 5,120 samples, and 8 bytes of header). CODEC_STREAM_SHARED_SIZE(64, 1) is 130 KB and 14.5 s of
//    22,050 Hz mono; (32, 1), 7.2 s; (64, 2), 3.6 s of 44.1 kHz stereo. With the default mark, 2 s of the sound or half
//    the buffer, the drive goes to the sound once in the time the rest of the buffer plays.
//  - The program calls cd_read_update() once a frame beside codec_stream_update(), and cd_read_idle() where its idle
//    begins: the sound's sectors are taken in the reads' window (cd-block/read.h) and count in sectors_per_update. In a
//    program with little idle they come slowly; what a read of the sound has had nothing of for, and how much was
//    ahead at the least, are in the figures (refill_wait_max, sectors_ahead_min), and cd_read_stats_get()'s held and
//    behind say how long each waited for the other.
//  - Loops, codec_stream_change(), pauses and two sounds go as with no buffer. Each sound has its own buffer. The two
//    ways of reading don't go together: with one sound playing with a buffer and one without, the second play answers
//    CODEC_STREAM_ERROR_BUSY. So does a video (video_play.h, film.h) while a shared sound plays.
//  - The program's blocking reads (cd_block_sectors_read(), fopen, fs_load()) are reads of the same queue while a shared
//    sound plays, before the program's background ones, and the sound goes on while one is waited for, and while
//    cd_read_wait() waits. What cd-block/read.h says a program must not do while a read is queued, it must not do while
//    such a sound plays: no cd_block_cmd_* call, no CD audio, the master's DMAC channel 1 left alone, no SCU DMA between
//    the A-bus and the B-bus.
//  - codec_stream_pause(), _stop() and the end of a sound with no loop give the buffer back at once. The reads they took
//    back end in the background, so a play with no buffer right after may answer CODEC_STREAM_ERROR_BUSY for a moment.
//  - CD audio (CD-DA) from the disc is not this: while it plays, nothing else can be read from the disc.
//
// Samples with nothing to decode (#1265), for a program whose SH-2s have no time left. The file is of samples, 8 or 16
// bits, as satasset writes it (saturn_pcm_file() in CMake, or satasset pcmfile), and config's pcm names which:
// &codec_stream_pcm8 or &codec_stream_pcm16. A program that names neither carries none of it. Everything else is the
// same: the opening, loops to the sample, start, codec_stream_change() (to a file of the same width), pauses, two sounds,
// one of each kind if wanted, the program's other reads and config's shared. What differs:
//  - The feed's sound RAM: 8-bit samples take half, 64 KB for 8 blocks of stereo (PCM8B). They have no decoding and no
//    detail under 1/256 of the peak, so satasset raises each sound to full scale and says in file.level the slots' TL
//    that takes it back: the program adds it to play's level (codec_stream_file_t's level, and after a change
//    scsp_sound_level_set(), since codec_stream_change() takes no level).
//  - The disc and the drive. 32 kHz stereo is 62.5 KB a second in 8 bits (31 sectors) and 125 in 16; QOA is 26. 32,728
//    Hz of 44.1 kHz stereo likewise. A 2x drive reads 150 sectors a second.
//  - The read ahead follows the sound's rate: 4 s of it in the CD block, 64 sectors at least and 84 at most, and the drive
//    is asked again at half. In seconds: 8-bit stereo at 32 kHz, 84 and 42 sectors, 2.7 s and 1.3 s; 8-bit mono at
//    32 kHz, 64 and 32, 4.1 s and 2 s; 16-bit stereo at 44.1 kHz, 84 and 42, 1 s and 0.5 s. In seeks: with other
//    reads going on the drive goes to the sound once in the time half of that plays, and back: every 1.3 s for 8-bit
//    stereo at 32 kHz, where QOA's goes every 2.5 s. A program that loads much while such a sound plays gives it a
//    buffer (config's shared), of up to 256 sectors, 8 s of it.
//  - A call of codec_stream_update() takes twice the sectors that play between two calls (config's update_sectors 0), 8
//    at most, and writes the samples it has to sound RAM, by the CPU for 8 bits and by config's dma for 16.
//  - The CPUs. Measured on the native, one sound of 32 kHz stereo and a program that calls every field: 1.6 million of
//    the master's cycles a second in 8 bits (6% of it) and 3.0 million in 16 (11%), by the CPU (config's dma takes the
//    copy of 16-bit samples), and nothing of the slave's. The same sound in QOA takes 1.9 million of the master's and 4.2
//    of the slave's when the slave decodes, and 6.2 of the master's when it does. The longest call: 5.4 ms, 8.7, 4.1 and
//    8.9.
//  //? A real drive wasn't measured with these reads and seeks: it is on #439's list.
//
// Cost at 26.8 MHz, measured on the native (docs/decisions.md, #17, #487). One sound of 44.1 kHz stereo: 30% of the
// master when it decodes. When the slave does (config's workers), 10% of the master: 6% to copy the samples to sound
// RAM, and 4% to ask the CD block and take its sectors; and 21% of the slave, as QOA takes (#50). Half the rate or one
// channel takes about half. With a 32 kHz mono voice over it, the master decoding both: 41% of the master. Work
// RAM: 33 KB, and 33 more for the second sound, only in a program that calls codec_stream_sound_*(). Sound RAM: 128 KB
// for 8 blocks of stereo, and 48 KB for a mono voice with 6.

/// @brief The sounds that may play at once, and so the indices codec_stream_sound_*() take: 0 and 1.
#define CODEC_STREAM_SOUNDS		2
/// @brief The CD block's filter and partition sound 0 is read into: the last of its 24, and the stream's own.
#define CODEC_STREAM_PARTITION		23
/// @brief Sound 1's filter and partition (cd-block/read.h's reads, which refuse a stream, have 22).
#define CODEC_STREAM_PARTITION_SECOND	21
/// @brief The sectors of the file read ahead into the CD block at most, and the ones left when it reads again.
#define CODEC_STREAM_SECTORS_AHEAD	64
/**
 * The number of sectors left in the CD block's partition when the drive is asked to read ahead again; about 1.8 s of
 * sound at 44.1 kHz stereo.
 */
#define CODEC_STREAM_SECTORS_LOW	32
/// @brief The window, in sectors, unless CODEC_STREAM_BUFFERS() says another: a power of two, with room for a frame
/// however it lies (4 sectors) twice.
#define CODEC_STREAM_WINDOW_SECTORS	8
/// @brief The sectors another read takes from the drive before the sound is looked at: 213 ms of a 2x drive.
#define CODEC_STREAM_READ_SECTORS	32

/// @brief What codec_stream_config_t's shared_sectors may be: a power of two from the smallest to the largest.
#define CODEC_STREAM_SHARED_SECTORS_MIN	8
#define CODEC_STREAM_SHARED_SECTORS_MAX	256 ///< The largest.
/// @brief The bytes of a shared sound's buffer (codec_stream_config_t's shared): its sectors and a frame of its channels
/// after them. Aligned on 16 bytes, a cache line.
#define CODEC_STREAM_SHARED_SIZE(sectors, channels) \
	((sectors) * 2048 + CODEC_QOA_FRAME_SIZE(channels))

/// @brief What codec_stream_config_t's fields may hold, and the ones it has by default.
#define CODEC_STREAM_UPDATES_MIN	20
/**
 * The most times a second the program may call codec_stream_update(), the upper bound of the allowed range
 * CODEC_STREAM_UPDATES_MIN to CODEC_STREAM_UPDATES_MAX.
 */
#define CODEC_STREAM_UPDATES_MAX	60
/**
 * A brace-enclosed initializer for codec_stream_config_t with the default settings: slot 30, 2 channels, 8 blocks, 50
 * updates per second, master decoding, the CPU's copy to sound RAM, two sectors an update and twice an update's share
 * for a job.
 */
#define CODEC_STREAM_CONFIG_DEFAULT { \
	.slot = 30, .channels = 2, .blocks = 8, .updates = 50, .workers = CPU_JOB_MASTER, \
	.dma = false, .update_sectors = 0, .one_share = false \
}

/** The return value of a call that succeeded. */
#define CODEC_STREAM_OK			0
/// @brief A value out of its range, or a sound with more channels than the configuration's.
#define CODEC_STREAM_ERROR_ARGUMENT	(-1)
/// @brief There is no file by that path.
#define CODEC_STREAM_ERROR_NOT_FOUND	(-2)
/// @brief The CD block could not read the file.
#define CODEC_STREAM_ERROR_READ		(-3)
/// @brief It isn't a file this plays: a QOA file with every frame but the last whole, or a file of samples (pcm), of 1 or
/// 2 channels from 173 to 44,100 Hz.
#define CODEC_STREAM_ERROR_FORMAT	(-4)
/// @brief The sound driver isn't loaded (scsp_sound_init()), or there is no sound RAM for the feed.
#define CODEC_STREAM_ERROR_SOUND	(-5)
/// @brief A background read is queued (cd-block/read.h, #682) and the sound has no buffer to share the drive with it
/// (codec_stream_config_t's shared); or a video plays; or the other sound reads the other way.
#define CODEC_STREAM_ERROR_BUSY		(-6)

/// @brief A width of samples with nothing to decode: what codec_stream_config_t's pcm is (#1265).
typedef struct codec_stream_pcm codec_stream_pcm_t;
/// @brief Files of 8-bit samples, and 16-bit ones.
extern const codec_stream_pcm_t codec_stream_pcm8;
extern const codec_stream_pcm_t codec_stream_pcm16; ///< 16-bit samples.

/// @brief How every sound plays.
typedef struct codec_stream_config {
	/// The slot of the left or only channel, 0 to 31. A stereo sound takes the next one too.
	uint8_t slot;
	/// The most channels a sound has, 1 or 2.
	uint8_t channels;
	/// The feed's blocks, SCSP_SOUND_FEED_BLOCKS_MIN to _MAX: 8,192 bytes of sound RAM each, for each channel.
	uint8_t blocks;
	/// The fewest times a second the program calls codec_stream_update(), CODEC_STREAM_UPDATES_MIN to _MAX: each
	/// call decodes a share for that rate, and twice as much after a delay (but at most 3,000 samples). With one_share
	/// it is what paces the calls' work, and a program may say the rate it mostly calls at (see the top of this file).
	uint8_t updates;
	/// Who decodes: CPU_JOB_MASTER, in codec_stream_update(); or CPU_JOB_SLAVE, or CPU_JOB_CPUS for either, as a job
	/// (cpu/job.h). The stream then starts the job system if the program hasn't.
	uint8_t workers;
	/// Whether the SCU's DMA, on level 0, writes the decoded samples to sound RAM, and not the CPU, where it can
	/// (scsp_sound_feed_dma_set(), whose text says what shares the level and what isn't measured on the console). The
	/// stream waits for the DMA before it decodes over the samples. A sound that begins, loops or is changed at an odd
	/// sample goes by the DMA as any other. The update goes before the field's vdp1_sync_cmdt_put().
	bool dma;
	/// The sectors one codec_stream_update() copies from the CD block for each sound at most, 1 or 2 (#1122); 0 is 2.
	/// One for a program that calls every field; two, the default, for one that calls every two fields or less often
	/// (the top of this file has the sums).
	uint8_t update_sectors;
	/// Whether a job decodes one update's share and twice as much only when the feed is behind, as the master's decoding
	/// does, and not twice every time (#1122). With CPU_JOB_MASTER it changes nothing. A job's share is a frame's slices
	/// in equal parts, so it may be some more than what plays between two updates.
	bool one_share;
	/// The sound's buffer where the program shares the drive with it (#1224): CODEC_STREAM_SHARED_SIZE(shared_sectors,
	/// channels) bytes aligned on 16, in work RAM, the sound's from codec_stream_sound_init() until it stops, and each
	/// sound its own. NULL, the default: the sound and cd-block/read.h's reads refuse each other. See the top of this file.
	uint8_t *shared;
	/// The buffer's sectors: a power of two, CODEC_STREAM_SHARED_SECTORS_MIN to _MAX.
	uint16_t shared_sectors;
	/// The sectors left ahead in the buffer when the sound asks for more, or 0 for 2 s of the sound, half the buffer at
	/// most. It is kept to what a frame needs at least, and below the buffer's sectors.
	uint16_t shared_mark;
	/// NULL, the default: the sound is QOA. &codec_stream_pcm8 or &codec_stream_pcm16: it is a file of samples of that
	/// width, with nothing to decode (#1265, see the top of this file). Its update_sectors, at 0, goes by the sound's
	/// rate, and workers and one_share change nothing.
	const codec_stream_pcm_t *pcm;
} codec_stream_config_t;

/* What a sound's buffers are (#1026): libcodec's own, weak, take any configuration, and CODEC_STREAM_BUFFERS() gives a
 * program its own, smaller */
struct __codec_stream_buffers {
	uint8_t *window;		/* sectors sectors, and a frame of channels after them */
	uint32_t *slot_info;		/* a longword a sector */
	void *piece;			/* __CODEC_STREAM_PIECE_SIZE() */
	uint8_t sectors;
	uint8_t channels;
	uint8_t slices;
};

extern const struct __codec_stream_buffers __codec_stream_buffers_0;
extern const struct __codec_stream_buffers __codec_stream_buffers_1;

/* The SH-2's cache line (SH7604 hardware manual 8.2, p. 212), and a sector's bytes */
#define __CODEC_STREAM_LINE		16
#define __CODEC_STREAM_SECTOR_SIZE	2048
/* The most slices of a channel an update decodes: twice what 44,100 Hz plays between two updates, up to a piece's 150 */
#define __CODEC_STREAM_SLICES_MAX	150
#define __CODEC_STREAM_SLICES_TWICE(updates) \
	(2 * ((44100 / CODEC_QOA_SLICE_SAMPLES + (updates) - 1) / (updates)))
#define __CODEC_STREAM_SLICES(updates) \
	((__CODEC_STREAM_SLICES_TWICE(updates) < __CODEC_STREAM_SLICES_MAX) ? \
	__CODEC_STREAM_SLICES_TWICE(updates) : __CODEC_STREAM_SLICES_MAX)
/* A decoded piece: two channels' decoding and three longwords, a sample's room before the samples (qoa_feed.h's first),
 * and them, to the end of a cache line */
#define __CODEC_STREAM_PIECE_SIZE(channels, slices) \
	((2 * sizeof(codec_qoa_channel_t) + 3 * sizeof(uint32_t) + \
	(1 + (channels) * (slices) * CODEC_QOA_SLICE_SAMPLES) * sizeof(int16_t) + __CODEC_STREAM_LINE - 1) & \
	~(size_t)(__CODEC_STREAM_LINE - 1))

#define __CODEC_STREAM_BUFFERS_DEFINE(attributes, sound, channels_max, window_sectors, updates_min) \
	static uint8_t __codec_stream_window_##sound[(window_sectors) * __CODEC_STREAM_SECTOR_SIZE + \
	    CODEC_QOA_FRAME_SIZE(channels_max)] __aligned(__CODEC_STREAM_LINE); \
	static uint32_t __codec_stream_slot_info_##sound[window_sectors]; \
	static uint8_t __codec_stream_piece_##sound[__CODEC_STREAM_PIECE_SIZE(channels_max, \
	    __CODEC_STREAM_SLICES(updates_min))] __aligned(__CODEC_STREAM_LINE); \
	const attributes struct __codec_stream_buffers __codec_stream_buffers_##sound = { \
		__codec_stream_window_##sound, __codec_stream_slot_info_##sound, __codec_stream_piece_##sound, \
		window_sectors, channels_max, __CODEC_STREAM_SLICES(updates_min) \
	}

/// @brief Sizes a sound's buffers in work RAM by what the program plays on it, instead of for any configuration.
/// @details Written once a sound, at file scope, in one of the program's C or C++ files. A sound with no such line has
/// libcodec's own buffers, 32,664 bytes, for 2 channels, 20 updates a second and a window of 8 sectors. With 4 sectors,
/// 50 updates a second and one channel they are 13,992 bytes, and with two channels 19,656. The window is what an update
/// has to decode without the CD block: with 4 sectors a frame has to end before the one after it is all there, so the
/// feed's blocks are what covers a late update.
///
/// codec_stream_init() and codec_stream_sound_init() answer CODEC_STREAM_ERROR_ARGUMENT to a configuration with more
/// channels, or with fewer updates a second.
///
/// @param sound The sound's index, written as 0 or 1.
/// @param channels The most channels codec_stream_config_t will say, 1 or 2.
/// @param sectors The window: 4, 8 or 16 sectors of 2,048 bytes.
/// @param updates The fewest updates a second codec_stream_config_t will say, CODEC_STREAM_UPDATES_MIN to _MAX.
///
/// ### Example
/// @code{.c}
/// // Music in stereo and a voice in mono, updated each frame of a game at 50 or 60 a second.
/// CODEC_STREAM_BUFFERS(0, 2, 8, 50);
/// CODEC_STREAM_BUFFERS(1, 1, 4, 50);
/// @endcode
#define CODEC_STREAM_BUFFERS(sound, channels, sectors, updates) \
	static_assert((channels) == 1 || (channels) == 2, "CODEC_STREAM_BUFFERS: 1 or 2 channels"); \
	static_assert((sectors) == 4 || (sectors) == 8 || (sectors) == 16, "CODEC_STREAM_BUFFERS: 4, 8 or 16 sectors"); \
	static_assert((updates) >= CODEC_STREAM_UPDATES_MIN && (updates) <= CODEC_STREAM_UPDATES_MAX, \
	    "CODEC_STREAM_BUFFERS: the updates are out of codec_stream_config_t's range"); \
	__CODEC_STREAM_BUFFERS_DEFINE(, sound, channels, sectors, updates)

/// @brief A sound on the disc, as codec_stream_file_open found it.
typedef struct codec_stream_file {
	/** The file access descriptor for the sound's file on the disc, as codec_stream_file_open found it. */
	fad_t fad;
	/** The sound's samples, rate and channels, as codec_stream_file_open read them. */
	codec_qoa_info_t info;
	/// A sample's bits in a file of samples, 8 or 16 (#1265); 0 for QOA.
	uint8_t bits;
	/// The slots' TL that takes a file of samples back to its source's level, to add to codec_stream_play_t's level;
	/// 0 for QOA.
	uint8_t level;
} codec_stream_file_t;

/// @brief How a sound plays.
typedef struct codec_stream_play {
	/// The slots' TL, 0 (the loudest) to 255 (ST-077-R2 p. 72), and a mono sound's DIPAN (p. 86). A stereo sound's
	/// channels are each on its own side. scsp_sound_level_set() changes them while it plays.
	uint8_t level;
	/**
	 * The DIPAN of a mono sound, set on the SCSP; a stereo sound's channels are each on their own side and this is
	 * not used for them.
	 */
	uint8_t pan;
	/// Whether it plays again from loop_start once it has played its last sample, over and over.
	bool loop;
	/// The sample played right after the last one: any, with CODEC_QOA_FRAME_SAMPLES or more from it to the end. A
	/// shorter loop would take more decoding than there is time for: a loop starts at a frame's first sample, and
	/// up to 5,119 that aren't heard are decoded to get to it.
	/// //? A 2x drive also has to seek at each turn, and a seek wasn't measured: a loop of some seconds is safe.
	uint32_t loop_start;
	/// The first sample played, any of the file: 0, its first, for who doesn't set it (#1046). With a loop it may be
	/// before loop_start or after it. As with loop_start, up to 5,119 that aren't heard are decoded to get to it.
	uint32_t start;
} codec_stream_play_t;

/**
 * The state of the sound: stopped, starting (reading and decoding what is needed to begin), playing, or failed (the
 * file could not be read or is not the sound it claimed to be), or paused.
 */
typedef enum codec_stream_state {
	/// Nothing plays: not yet, or it ended, or it was stopped.
	CODEC_STREAM_STOPPED,
	/// Reading and decoding what is needed to start.
	CODEC_STREAM_STARTING,
	/// Playing: the sound driver took the feed, and the samples go on being decoded into it.
	CODEC_STREAM_PLAYING,
	/// The file isn't the sound it said it was, or can't be read: it was tried again, then stopped.
	CODEC_STREAM_FAILED,
	/// Stopped with its place kept, by codec_stream_pause().
	CODEC_STREAM_PAUSED
} codec_stream_state_t;

/// @brief A play's figures, from its start.
typedef struct codec_stream_stats {
	/// The times the sound ran out, each a silence, and the blocks (SCSP_SOUND_RING_BLOCK samples) with silence in
	/// them because of it. Counted once there is something to play again.
	uint32_t underruns;
	/**
	 * The number of feed blocks (8,192 bytes of sound RAM each, per channel) that contain silence because the sound
	 * ran out; counted once there is something to play again.
	 */
	uint32_t silent_blocks;
	/// What there is ahead: samples of a channel in sound RAM (at least) and sectors in the CD block; and the least
	/// there was of each since it began to play, or UINT32_MAX before then. The sectors' is from the first time they
	/// were all there, and to when the last one of a sound without a loop was asked for.
	uint32_t samples_ahead;
	/**
	 * The least number of samples of one channel that were ahead in sound RAM at any time since the play began, or
	 * UINT32_MAX before then.
	 */
	uint32_t samples_ahead_min;
	/** The number of file sectors currently read ahead and available in the CD block's partition. */
	uint32_t sectors_ahead;
	/**
	 * The least number of sectors that were ahead in the CD block at any time since the first time they were all
	 * there, or UINT32_MAX before then; for a sound without a loop, tracked to when the last one was asked for.
	 */
	uint32_t sectors_ahead_min;
	/// Sectors taken, and times it went back to loop_start.
	uint32_t sectors;
	/** The number of times the sound has gone back to loop_start and started over. */
	uint32_t loops;
	/// Times its read ahead went on after another read or a stop, and times something else emptied its partition,
	/// or a command failed, or a frame wasn't the one expected, and it was read again.
	uint32_t resumed;
	/**
	 * The number of times the stream had to read sectors again because something else emptied its partition, a
	 * command failed, or a frame was not the one expected.
	 */
	uint32_t read_again;
	/// read_again by its reason (#821): the partition had fewer sectors than it had (Get Sector Number's 0 for a
	/// command that failed, asked POLL_TRIES times, counts here too), more than were asked for, a transfer failed, a
	/// frame's header wasn't the one the file must have there.
	uint32_t again_fewer;
	/// read_again because the partition had more sectors than were asked for.
	uint32_t again_more;
	/// read_again because a transfer (Get Then Delete Sector Data) failed.
	uint32_t again_transfer;
	/// Frames whose header wasn't the one expected: each one read again, but the one past the tries, which fails.
	uint32_t again_frame;
	/// The last count that was read again for: the count in the upper 16 bits, what the stream knew it had (fewer) or
	/// could have (more) in the lower; 0 before one.
	uint32_t again_count;
	/// The first frame header that wasn't the one the file must have there, its two words; 0 before one.
	uint32_t bad_header[2];
	/// The last transfer that failed (#821): cd_block_transfer_data()'s return, as a 32-bit word (-1, the block busy
	/// before a command; a status byte with CD_STATUS_WAIT or CD_STATUS_REJECT; 0xAA, DRDY never came), and HIRQ and
	/// CR1-CR4 read right after it, the answer of the command that failed or of the one before; 0 before one.
	uint32_t xfer_error;
	/// HIRQ read right after the last transfer that failed.
	uint32_t xfer_hirq;
	/// CR1-CR4 read right after the last transfer that failed.
	uint32_t xfer_cr[4];
	/// The times the block answered a transfer with CD_STATUS_WAIT and it was asked again (#821): a WAIT left the sector
	/// in the partition, so it's asked for again up to 16 times in a row before it counts in again_transfer.
	uint32_t xfer_waits;
	/// The most times in a row one sector's transfer was answered WAIT; 16, the bound, if one ran out.
	uint32_t xfer_waits_most;
	/// The WAITs of xfer_waits that came with DRDY still up: End Data Transfer's, after the sector's words were read.
	uint32_t xfer_waits_end;
	/// Where the first bad header (bad_header) was: the loops so far in the upper 16 bits, the frame in the lower.
	uint32_t bad_where;
	/// The decoding's position in the sequence, in bytes, at the first bad header.
	uint32_t bad_get;
	/// The window slot with that position: the file's sector its transfer took (low 16 bits), the WAITs it had (bits
	/// 16-23) and how many of those came after the data (bits 24-31); 0 before one.
	uint32_t bad_slot;
	/// The same for the slot before it in the window.
	uint32_t bad_slot_before;
	/// The first 8 bytes of the slot with that position, as two words.
	uint32_t bad_slot_head[2];
	/// The sectors whose first Get Then Delete Sector Data was asked with HIRQ's EHST down (#821): the End Data
	/// Transfer before it hadn't set it yet. One that set it after the command had cleared it ended a wait for DRDY or
	/// EHST before the data, as cd_block_transfer_data() waited until 16-12-2026.
	uint32_t xfer_ehst_down;
	/// The sectors whose first Get Then Delete Sector Data was asked with HIRQ's DRDY up: left from a transfer before.
	uint32_t xfer_drdy_up;
	/// A shared sound's (#1224), else 0: the reads asked of cd-block/read.h, and the most calls of codec_stream_update()
	/// in a row that one had nothing new of, which is how long it waited for the program's reads and the drive. Of the
	/// other figures such a sound has underruns to loops, read_again, again_frame and the first bad header's
	/// (bad_header, bad_where, bad_get and bad_slot_head); the rest stay 0, and the two sectors' ahead are the buffer's.
	/// While a blocking read is waited for, the calls come one after another, so refill_wait_max counts many more of
	/// them than there were frames.
	uint32_t refills;
	uint32_t refill_wait_max; ///< The most calls in a row with nothing new of a read.
} codec_stream_stats_t;

/// @brief Takes the feed's sound RAM and sets how sounds play: what plays is stopped. Call it after each
/// scsp_sound_init(), which takes the sound RAM back: a sound that plays then stops at once, before anything is
/// loaded over its feed, and codec_stream_play() answers CODEC_STREAM_ERROR_SOUND until this is called again (#409).
/// Called again with no scsp_sound_init() between, it keeps the feed it took: the same sound RAM, so it may be
/// called any number of times. A configuration with other channels or blocks than that feed's is refused then
/// (CODEC_STREAM_ERROR_SOUND, and the feed is kept as it was): sound RAM is given back only by scsp_sound_init().
/// This is sound 0's; codec_stream_sound_init() is each sound's.
///
/// @returns CODEC_STREAM_OK, CODEC_STREAM_ERROR_ARGUMENT or CODEC_STREAM_ERROR_SOUND.
///
/// @param config The channels, slot, blocks, updates and workers for the feed to take.
///
/// ### Example
/// @code{.c}
/// // after scsp_sound_init(), which takes the feed's sound RAM back
/// codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
/// if (codec_stream_init(&config) != CODEC_STREAM_OK) {
/// 	// CODEC_STREAM_ERROR_ARGUMENT or CODEC_STREAM_ERROR_SOUND
/// }
/// @endcode
int32_t codec_stream_init(const codec_stream_config_t *config);

/// @brief Finds a sound on the disc and reads its first sector, for codec_stream_play. A game opens all its sounds
/// as it loads: this waits for the drive, with a seek or more for each folder of the path. cd_block_init() first.
///
/// A file of samples (#1265) is known in a program whose config names one of the pcm, and is _FORMAT in the others.
///
/// @returns CODEC_STREAM_OK, CODEC_STREAM_ERROR_NOT_FOUND, _READ or _FORMAT.
///
/// @param path The path of the sound on the disc.
/// @param file Where the found file's info and starting FAD are written.
///
/// ### Example
/// @code{.c}
/// codec_stream_file_t file;
/// int32_t rc = codec_stream_file_open("SOUND/BGM.QOA", &file);
/// if (rc != CODEC_STREAM_OK) {
/// 	// CODEC_STREAM_ERROR_NOT_FOUND, _READ or _FORMAT
/// }
/// @endcode
int32_t codec_stream_file_open(const char *path, codec_stream_file_t *file);

/// @brief Starts a sound, after stopping the one that plays at its index (0). It doesn't wait for the drive: the sound is heard once
/// half the feed is decoded, at twice the speed it plays (with 8 blocks and an update each 60th of a second, some 160
/// ms at 44.1 kHz and 310 at 22), and the drive has come to the file.
///
/// @returns CODEC_STREAM_OK, CODEC_STREAM_ERROR_ARGUMENT, _SOUND before codec_stream_init, or _BUSY while the drive is
/// another's: a background read queued (cd_read_busy()) and no buffer to share it with, a video, or the other sound
/// reading the other way.
///
/// @param file The opened sound to play.
/// @param play The level, pan, loop, loop_start and start for the sound.
///
/// ### Example
/// @code{.c}
/// codec_stream_file_t file;
/// codec_stream_play_t play = { .level = 0, .loop = true };	// level: TL 0, the loudest
/// if (codec_stream_file_open("SOUND/BGM.QOA", &file) == CODEC_STREAM_OK) {
/// 	int32_t rc = codec_stream_play(&file, &play);
/// }
/// @endcode
int32_t codec_stream_play(const codec_stream_file_t *file, const codec_stream_play_t *play);

/// @brief Changes the sound that plays at index 0 for another with no silence between them (#1029): what the feed has
/// of the old one goes on being heard, up to blocks x 4,096 samples (0.7 s of 44.1 kHz with 8), and the new one's
/// first sample comes right after the last of them, while the drive goes to its file. The figures begin again but
/// underruns and silent_blocks, which are the feed's and go on; samples_ahead right after the call is how much of
/// the old one is left, and so how late the new one is heard. If the drive takes longer than that to bring the
/// first frames there is a silence, counted as an underrun. Open the file beforehand: codec_stream_file_open()
/// waits for the drive, and that time comes out of what is left to hear.
/// On the native, with a console drive's seek times, 0.56 to 0.6 s were left and the new file's first frames came with
/// 0.37 s of them to spare; with a window of 4 sectors (CODEC_STREAM_BUFFERS()) 0.44 and 0.25.
/// //? How long the seek takes to a file at the other end of the disc isn't measured, nor on a console.
///
/// The slots play on as they are: the new sound has to have the old one's channels and rate, and play's level and pan
/// aren't taken (scsp_sound_changes_set() changes them at once). With nothing playing it is codec_stream_play().
/// Like codec_stream_stop(), it waits for the job being decoded, if any.
///
/// @returns codec_stream_play's, and CODEC_STREAM_ERROR_ARGUMENT for other channels or another rate; on any error the
/// old sound plays on.
///
/// @param file The opened sound to go on with.
/// @param play Its loop, loop_start and start.
///
/// ### Example
/// @code{.c}
/// // The boss comes: its music goes on from the scene's
/// extern const codec_stream_file_t boss;
/// const codec_stream_play_t play = { .loop = true };
///
/// if (codec_stream_change(&boss, &play) != CODEC_STREAM_OK) {
/// 	// the scene's music plays on
/// }
/// @endcode
int32_t codec_stream_change(const codec_stream_file_t *file, const codec_stream_play_t *play);

/// @brief Stops the sound at index 0. It waits for the job being decoded, if any (up to 14 ms of the slave, and what the slave
/// had before it), and for the drive to stop. Other reads are then done without this code.
///
/// ### Example
/// @code{.c}
/// codec_stream_stop();
/// @endcode
void codec_stream_stop(void);

/// @brief Pauses the sound at index 0, or plays it on (#1046). Pausing is codec_stream_stop() with the place kept
/// (codec_stream_position_get()); going on is codec_stream_play() from that place, with the level and the pan it was
/// played with, and so it's heard as late as a play is. The last block heard may be heard again: up to 4,096 samples,
/// 93 ms at 44.1 kHz, and none is left out. With nothing playing a pause does nothing, and with nothing paused neither
/// does going on. codec_stream_stop() ends a pause too, and codec_stream_play() plays its own sound in the place of the
/// paused one. A pause while a changed sound (codec_stream_change()) isn't heard yet goes on with that one, from its
/// start.
///
/// @returns CODEC_STREAM_OK, or codec_stream_play's when it can't go on, such as CODEC_STREAM_ERROR_BUSY: it's still
/// paused then, to be asked again.
///
/// @param pause Whether to pause it or to play it on.
///
/// ### Example
/// @code{.c}
/// extern bool paused;	// the game's own, changed by START
///
/// if (codec_stream_pause(paused) != CODEC_STREAM_OK) {
/// 	// the drive is another read's: again in the next frame
/// }
/// @endcode
int32_t codec_stream_pause(bool pause);

/// @brief Keeps the sounds going: call it once in each turn of the game's loop, and never from an interrupt handler.
/// For 44.1 kHz stereo on the native, at 60 calls a second, 5.1 ms a call and 8.2 ms at most with the master decoding;
/// with the slave, 1.7 and 6.0; with a 32 kHz mono voice over it, the master decoding, 6.9 and 11.2. With nothing
/// playing it does nothing.
///
/// ### Example
/// @code{.c}
/// for (;;) {
/// 	codec_stream_update();	// once in each turn of the game's loop
/// 	// the game's frame
/// }
/// @endcode
void codec_stream_update(void);

/**
 * Returns the current state of the sound.
 *
 * @return The state: CODEC_STREAM_STOPPED, CODEC_STREAM_STARTING, CODEC_STREAM_PLAYING, CODEC_STREAM_FAILED or
 * CODEC_STREAM_PAUSED.
 *
 * ### Example
 * @code{.c}
 * if (codec_stream_state_get() == CODEC_STREAM_PLAYING) {
 * 	// the music is heard
 * }
 * @endcode
 */
codec_stream_state_t codec_stream_state_get(void);

/// @brief The file's sample being heard at index 0 (#1046), for a play's start later: a tune takes the music's place,
/// and then the music goes on from here.
///
/// It is the first of the block of the feed the slots are in, so what is heard is up to a block after it (4,096 samples,
/// 93 ms at 44.1 kHz) and never before it. While some of an underrun's silence is in the feed it may be that silence
/// earlier too.
///
/// @return The sample; the play's start until it is heard, and after codec_stream_change() the new sound's until that one
/// is; the place it goes on from while it's paused; and 0 with nothing playing.
///
/// ### Example
/// @code{.c}
/// extern const codec_stream_file_t scene;
/// extern const codec_stream_file_t tune;
/// const uint32_t place = codec_stream_position_get();
///
/// (void)codec_stream_play(&tune, &(codec_stream_play_t){ .loop = false });
/// while (codec_stream_state_get() != CODEC_STREAM_STOPPED) {
/// 	codec_stream_update();	// and the game's frame
/// }
/// (void)codec_stream_play(&scene, &(codec_stream_play_t){ .loop = true, .start = place });
/// @endcode
uint32_t codec_stream_position_get(void);

/// @brief The file's sample that comes after the last one the feed has at index 0 (#1046): what codec_stream_change()
/// called now puts another sound in the place of, exactly. It is for a change that keeps the place, such as to the same
/// music at another tempo.
///
/// @return The sample; the file's samples once all of a sound with no loop is in the feed; the place it goes on from while
/// it's paused; and 0 with nothing playing.
///
/// ### Example
/// @code{.c}
/// // The same music 5/4 as fast, in a file of its own that is 4/5 as long
/// extern const codec_stream_file_t fast;
/// const codec_stream_play_t play = { .loop = true, .start = codec_stream_next_get() * 4 / 5 };
///
/// (void)codec_stream_change(&fast, &play);
/// @endcode
uint32_t codec_stream_next_get(void);

/// @brief The play's figures so far; of the last one when none plays. A copy of 144 bytes.
///
/// @param stats Where the 144 bytes of play's figures are written.
///
/// ### Example
/// @code{.c}
/// codec_stream_stats_t stats;
/// codec_stream_stats_get(&stats);
/// if (stats.underruns > 0) {
/// 	// the sound ran out stats.underruns times
/// }
/// @endcode
void codec_stream_stats_get(codec_stream_stats_t *stats);

/// @brief The feed it plays through, to read only: where its samples are in sound RAM, for a test or a level meter.
///
/// @return The feed the sound plays through, where its samples are in sound RAM.
///
/// ### Example
/// @code{.c}
/// const scsp_sound_feed_t *feed = codec_stream_feed_get();
/// uint32_t address = feed->address;	// the first channel's samples: a byte address in sound RAM
/// @endcode
const scsp_sound_feed_t *codec_stream_feed_get(void);

/// @brief codec_stream_init() for the sound at index sound: its slots, channels, blocks and workers, apart from the
/// other's. Its slots can't be the other's. Both sounds are stopped by scsp_sound_init() (#409).
///
/// @returns CODEC_STREAM_OK, CODEC_STREAM_ERROR_ARGUMENT (an index of CODEC_STREAM_SOUNDS or more, slots the other
/// sound has, or a value out of its range) or CODEC_STREAM_ERROR_SOUND.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
/// @param config As codec_stream_init()'s.
///
/// ### Example
/// @code{.c}
/// // music on slots 30 and 31, and a voice on slot 29
/// codec_stream_config_t music = CODEC_STREAM_CONFIG_DEFAULT;
/// codec_stream_config_t voice = CODEC_STREAM_CONFIG_DEFAULT;
/// music.slot = 30;
/// voice.slot = 29;
/// voice.channels = 1;
/// voice.blocks = 6;
/// (void)codec_stream_sound_init(0, &music);
/// (void)codec_stream_sound_init(1, &voice);
/// @endcode
int32_t codec_stream_sound_init(uint32_t sound, const codec_stream_config_t *config);

/// @brief codec_stream_play() for the sound at index sound, without stopping the other.
///
/// @returns As codec_stream_play(), and CODEC_STREAM_ERROR_ARGUMENT for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
/// @param file The opened sound to play.
/// @param play The level, pan, loop and loop_start for the sound.
///
/// ### Example
/// @code{.c}
/// // while the music plays at index 0
/// codec_stream_file_t voice_file;
/// const codec_stream_play_t play = { .level = 0, .pan = 0, .loop = false };
/// if (codec_stream_file_open("VOICE.QOA", &voice_file) == CODEC_STREAM_OK) {
/// 	(void)codec_stream_sound_play(1, &voice_file, &play);
/// }
/// @endcode
int32_t codec_stream_sound_play(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play);

/// @brief codec_stream_change() for the sound at index sound, without stopping the other.
///
/// @returns As codec_stream_change(), and CODEC_STREAM_ERROR_ARGUMENT for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
/// @param file The opened sound to go on with.
/// @param play Its loop and loop_start.
///
/// ### Example
/// @code{.c}
/// extern const codec_stream_file_t rain;
///
/// (void)codec_stream_sound_change(1, &rain, &(codec_stream_play_t){ .loop = true });
/// @endcode
int32_t codec_stream_sound_change(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play);

/// @brief codec_stream_stop() for the sound at index sound.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
///
/// ### Example
/// @code{.c}
/// codec_stream_sound_stop(1);	// the voice; the music goes on
/// @endcode
void codec_stream_sound_stop(uint32_t sound);

/// @brief codec_stream_pause() for the sound at index sound.
///
/// @returns As codec_stream_pause(), and CODEC_STREAM_ERROR_ARGUMENT for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
/// @param pause Whether to pause it or to play it on.
///
/// ### Example
/// @code{.c}
/// (void)codec_stream_sound_pause(1, true);	// the voice; the music goes on
/// @endcode
int32_t codec_stream_sound_pause(uint32_t sound, bool pause);

/// @brief codec_stream_state_get() for the sound at index sound.
///
/// @return The state, CODEC_STREAM_STOPPED for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
///
/// ### Example
/// @code{.c}
/// if (codec_stream_sound_state_get(1) == CODEC_STREAM_STOPPED) {
/// 	// the voice ended
/// }
/// @endcode
codec_stream_state_t codec_stream_sound_state_get(uint32_t sound);

/// @brief codec_stream_position_get() for the sound at index sound: 0 for an index of CODEC_STREAM_SOUNDS or more.
///
/// @return The file's sample being heard, as codec_stream_position_get() says it.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
///
/// ### Example
/// @code{.c}
/// const uint32_t place = codec_stream_sound_position_get(1);
/// @endcode
uint32_t codec_stream_sound_position_get(uint32_t sound);

/// @brief codec_stream_next_get() for the sound at index sound: 0 for an index of CODEC_STREAM_SOUNDS or more.
///
/// @return The file's sample after the last one in the feed, as codec_stream_next_get() says it.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
///
/// ### Example
/// @code{.c}
/// extern const codec_stream_file_t faster;	// the same length, sung faster by its words
/// const codec_stream_play_t play = { .start = codec_stream_sound_next_get(1) };
///
/// (void)codec_stream_sound_change(1, &faster, &play);
/// @endcode
uint32_t codec_stream_sound_next_get(uint32_t sound);

/// @brief codec_stream_stats_get() for the sound at index sound: zeros for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
/// @param stats Where the figures are written.
///
/// ### Example
/// @code{.c}
/// codec_stream_stats_t stats;
/// codec_stream_sound_stats_get(1, &stats);
/// @endcode
void codec_stream_sound_stats_get(uint32_t sound, codec_stream_stats_t *stats);

/// @brief codec_stream_feed_get() for the sound at index sound.
///
/// @return The feed, or NULL for an index of CODEC_STREAM_SOUNDS or more.
///
/// @param sound The sound's index, below CODEC_STREAM_SOUNDS.
///
/// ### Example
/// @code{.c}
/// const scsp_sound_feed_t *voice = codec_stream_sound_feed_get(1);
/// @endcode
const scsp_sound_feed_t *codec_stream_sound_feed_get(uint32_t sound);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_STREAM_H_ */
