/**
 *    Name:         video_play.h
 *    Description:  The video player (#400): a video of codec/video.h with its sound, from the disc, on the screen.
 *    Version:      0.2.1
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.2.1: a read of 128 sectors is faster, #1024);
 *                  24-12-2026 (0.2.0: what another read takes on the console's drive, #1022);
 *                  24-12-2026 (0.1.1: what another read and a pause of the drive do to the picture, #984);
 *                  22-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The video player: a video of codec/video.h plays from the disc with its sound, for cutscenes.
 *
 * The program opens the file, gives the player some work RAM, starts it and calls codec_video_play_update() once a
 * field; the player reads the file in one sequential read, decodes, plays the sound and shows each frame at its time in
 * it.
 *
 * ## What it takes, while a video plays
 *
 *  - **The screen NBG0**, a bitmap of 512x256, the video in the middle of the display. The pixels around a video
 *    smaller than the display are colour 0 of its palette (in RGB555, black).
 *  - **VRAM**: for a video of 256 colours, VRAM-A0 and A1, a bitmap of 128 KB in each, one shown while the other is
 *    written, and their cycle patterns (two character pattern reads at t0 and t1 in both banks, the rest for the CPU,
 *    so the rule of #136 holds). VRAM-B0 and B1 and their cycle patterns stay the program's. A video in RGB555 takes
 *    VRAM-A for one bitmap and VRAM-B for the other, four reads a cycle in each: no VRAM is left for another VDP2
 *    screen, dbgio's included, nor for a back screen's colour table or a line colour's, which the bitmaps cover:
 *    set them again after.
 *  - **Colour RAM**: 256 colours, one bank (codec_video_play_config_t.bank), for a video of 256 colours. Colour RAM
 *    mode 0 or 1.
 *  - **SCU DMA level 0**, to copy a frame, and vdp2_sync() and Janus's DMA queue to swap the bitmaps and the palette
 *    at a vertical blank. A swap commits the VDP2 registers, as vdp2_sync() does.
 *  - **The drive**: one partition of the CD block (the stream's first, CODEC_STREAM_PARTITION) and up to
 *    CODEC_VIDEO_PLAY_SECTORS_AHEAD of its 200 sectors.
 *  - **Sound**: the slots and the sound RAM of one feed (scsp.h), for a video with sound.
 *  - **Work RAM**: what codec_video_play_start() is given (two frames and a ring of the file, see
 *    codec_video_play_memory_get()), and about 30 KB of its own.
 *
 * ## The sound is the clock
 *
 * A frame is shown when the sound reaches its time: the player counts the samples the sound CPU has played (the block
 * the slot is in, scsp_sound_feed_entered_get(), and the FRT within it). A frame is on the screen within one field of
 * its time in the sound when codec_video_play_update() is called every field. A video without sound takes its time
 * from the FRT, whose clock is the video's.
 *
 * ## When it can't keep up
 *
 * Every frame is decoded, since each is made from the one before; what is skipped is showing one, when the next one is
 * already due. A frame shown more than a field after its time is counted late. When the drive doesn't keep up, the
 * sound stops until it does (an underrun), and the picture with it, so the two stay together.
 *
 * ## The disc and other calls
 *
 * One video plays at a time, and not with a stream of codec/stream.h: codec_video_play_start() answers
 * CODEC_VIDEO_PLAY_ERROR_BUSY while a stream plays, and codec_stream_play() answers CODEC_STREAM_ERROR_BUSY while a
 * video does. Another read of the disc while a video plays (a cd-block/read.h call, cdfs, opening another file) works
 * as during a stream: the sound goes on without a gap, and the picture stops while the program is in the call and goes
 * on where the sound is, the frames in between skipped.
 *
 * The video goes first, so such a read is slow (#1022). The drive goes to the other file when the trip, there and
 * back, fits in what the video has ahead, and reads ahead for the video before it when it doesn't; a read longer than
 * that is done in several trips. At 170 KB/s with 44.1 kHz stereo a video takes 102 of the 150 sectors a second a 2x
 * drive reads, and a trip costs 0.4 s of seeks to a file near it, 0.75 s to one some 15,000 sectors away and 1.4 s
 * across the disc (the console's figures, cheviman/saturn-chevoz#284). On the native with that drive:
 *
 * | the read | the file | time |
 * |---|---|---|
 * | 4 sectors | near the video | 0.43 to 0.55 s |
 * | 128 sectors (256 KB) | near the video | 2.5 s |
 * | 384 sectors (768 KB) | near the video | 10.4 to 12.8 s, 60 to 74 KB/s |
 * | 4 sectors | 15,000 sectors away | 0.62 s |
 * | 128 sectors | 15,000 sectors away | 4.3 s |
 * | 4 sectors | 200,000 sectors away | 2.9 to 3.4 s |
 *
 * So load what follows a cutscene before it, or little of it, from files next to the video on the disc
 * (saturn_add_disc()'s DISC_ORDER). Finding a file reads the directory, at the start of the disc: find them before the
 * video starts. Many calls cost more than one, since each may be a trip.
 *
 * What always fits is a trip of some 1.7 s, at that rate and with the ring of codec_video_play_memory_get(). With less
 * memory, or a higher rate and a file at the other end of the disc, a read may still stop the sound: an underrun.
 *
 * After a pause of the drive long enough to run out of what was read ahead, the sound and the picture go on together
 * where they stopped, and while the ring and the sound's feed fill again some frames come late, up to 60 ms, none
 * skipped: the CPU has all three to do at once, and the picture goes first once the sound has half its feed.
 *
 * The CPU's FRT must count phi/8, /32 or /128 (cpu/frt.h), and so without a change while it plays:
 * codec_video_play_start() has its wraps counted (cpu/perf.h) if nothing else has.
 */

#ifndef _JANUS_CODEC_VIDEO_PLAY_H_
#define _JANUS_CODEC_VIDEO_PLAY_H_

#include <stdint.h>

#include <cd-block.h>
#include <cpu/job.h>

#include "video.h"

#ifdef __cplusplus
extern "C" {
#endif

/// @brief The calls' answers.
/// @{
#define CODEC_VIDEO_PLAY_OK		0
/// @brief An argument out of its range.
#define CODEC_VIDEO_PLAY_ERROR_ARGUMENT	(-1)
/// @brief There is no such file.
#define CODEC_VIDEO_PLAY_ERROR_NOT_FOUND	(-2)
/// @brief The disc couldn't be read.
#define CODEC_VIDEO_PLAY_ERROR_READ	(-3)
/// @brief The file isn't a video, or one the player can't show.
#define CODEC_VIDEO_PLAY_ERROR_FORMAT	(-4)
/// @brief The sound isn't initialized, or has no room for the feed.
#define CODEC_VIDEO_PLAY_ERROR_SOUND	(-5)
/// @brief The drive is taken: a stream plays, or a background read is queued.
#define CODEC_VIDEO_PLAY_ERROR_BUSY	(-6)
/// @brief The work RAM given is too small.
#define CODEC_VIDEO_PLAY_ERROR_MEMORY	(-7)
/// @}

/// @brief The widest and the tallest video the player shows: the bitmap's size.
/// @{
#define CODEC_VIDEO_PLAY_WIDTH_MAX	512
/** The tallest. */
#define CODEC_VIDEO_PLAY_HEIGHT_MAX	256
/// @}

/// @brief The sectors the player keeps read ahead in the CD block, at most: 200 less another read's.
#define CODEC_VIDEO_PLAY_SECTORS_AHEAD	168

/// @brief How the player is set up.
typedef struct codec_video_play_config {
	/// The first of the sound's slots: two for stereo.
	uint8_t slot;
	/// The sound's channels at most, 1 or 2, or 0 for videos without sound only: the feed's.
	uint8_t channels;
	/// The feed's blocks of 4,096 samples of each channel (scsp.h).
	uint8_t blocks;
	/// Who decodes: CPU_JOB_MASTER, in codec_video_play_update(), a half of a frame at a time; CPU_JOB_CPUS, a frame's
	/// halves split between the two SH-2s, the sound on the master; or CPU_JOB_SLAVE, the picture's halves and the
	/// sound as jobs for the slave.
	uint8_t workers;
	/// The sound's level: 0 the loudest, each step about 0.4 dB down (scsp_sound_play_t).
	uint8_t level;
	/// The sound's pan (scsp_sound_play_t).
	uint8_t pan;
	/// NBG0's priority while a video plays, 1 to 7.
	uint8_t priority;
	/// The bank of 256 colours of colour RAM a 256-colour video takes, 0 to 7, or 0 to 3 in colour RAM mode 0, which
	/// holds 1,024 colours.
	uint8_t bank;
} codec_video_play_config_t;

/// @brief The usual setup: slots 30 and 31, stereo, a feed of 8 blocks (743 ms at 44.1 kHz), the master SH-2 alone, the
/// loudest, NBG0 on top, and colour RAM's second bank (dbgio's palette is in the first).
#define CODEC_VIDEO_PLAY_CONFIG_DEFAULT { \
	.slot = 30, .channels = 2, .blocks = 8, .workers = CPU_JOB_MASTER, .level = 0, .pan = 0, .priority = 7, .bank = 1 \
}

/// @brief An opened video file.
typedef struct codec_video_play_file {
	/// Where it starts on the disc.
	fad_t fad;
	/// Its sectors.
	uint32_t sectors;
	/// The video, from its header.
	codec_video_info_t info;
} codec_video_play_file_t;

/// @brief What the player is doing.
typedef enum codec_video_play_state {
	/// Nothing: not started, or stopped by the program.
	CODEC_VIDEO_PLAY_STOPPED,
	/// Reading ahead before the first frame and its sound.
	CODEC_VIDEO_PLAY_STARTING,
	/// Playing.
	CODEC_VIDEO_PLAY_PLAYING,
	/// The video came to its end: its last frame stays on the screen until codec_video_play_stop().
	CODEC_VIDEO_PLAY_ENDED,
	/// The file couldn't be read or is damaged.
	CODEC_VIDEO_PLAY_FAILED
} codec_video_play_state_t;

/// @brief The figures of the video that plays, or of the last one.
typedef struct codec_video_play_stats {
	/// The number of the frame on the screen, from 0.
	uint32_t frame;
	/// Frames decoded.
	uint32_t frames;
	/// Frames shown.
	uint32_t shown;
	/// Frames shown more than a field after their time.
	uint32_t late;
	/// Frames decoded and not shown, the next one being due already.
	uint32_t skipped;
	/// The most a frame was shown after its time, in microseconds.
	uint32_t late_max_us;
	/// Times the sound ran out and waited for the decoding or the drive (scsp.h's feed).
	uint32_t underruns;
	/// Blocks of silence the sound played for it.
	uint32_t silent_blocks;
	/// Times a frame's time came and its data wasn't read yet.
	uint32_t waits;
	/// The least sectors read ahead, in work RAM and the CD block, while playing and before the end of the file.
	uint32_t sectors_ahead_min;
	/// The least samples of sound ahead in the feed, while playing and before the end.
	uint32_t samples_ahead_min;
	/// Sectors taken from the disc.
	uint32_t sectors;
	/// Times sectors were read again: a transfer that failed, or a chunk that read wrong.
	uint32_t read_again;
} codec_video_play_stats_t;

/// @brief Sets the player up: its feed in sound RAM, when it has sound.
///
/// After scsp_sound_init() with the sound driver, when channels isn't 0; and after cd_block_init() and the disc's file
/// system. The feed's sound RAM is taken once: a second call with the same channels and blocks takes no more. A call of
/// scsp_sound_init() takes it back, and this must be called again.
///
/// @param config The setup, or CODEC_VIDEO_PLAY_CONFIG_DEFAULT's values.
/// @returns CODEC_VIDEO_PLAY_OK; CODEC_VIDEO_PLAY_ERROR_ARGUMENT, a field out of its range; or
/// CODEC_VIDEO_PLAY_ERROR_SOUND, no room for the feed, or another shape than the one already taken.
///
/// Cost: the feed's allocation, once.
///
/// ### Example
/// @code{.c}
/// static const codec_video_play_config_t config = CODEC_VIDEO_PLAY_CONFIG_DEFAULT;
/// if (codec_video_play_init(&config) != CODEC_VIDEO_PLAY_OK) {
/// 	// no sound driver, or no sound RAM for the feed
/// }
/// @endcode
int32_t codec_video_play_init(const codec_video_play_config_t *config);

/// @brief Opens a video file of the disc: reads its first sector.
///
/// @param path The file's path on the disc, as cdfs_path_find() takes it.
/// @param file Where the file's figures go.
/// @returns CODEC_VIDEO_PLAY_OK, CODEC_VIDEO_PLAY_ERROR_NOT_FOUND, CODEC_VIDEO_PLAY_ERROR_READ, or
/// CODEC_VIDEO_PLAY_ERROR_FORMAT: not a video, or one past CODEC_VIDEO_PLAY_WIDTH_MAX x CODEC_VIDEO_PLAY_HEIGHT_MAX, a
/// chunk the CD block can't hold, or a sound the feed can't play.
///
/// Cost: a path's lookup and a sector's read, about 0.2 s on a console's drive with its seek.
///
/// ### Example
/// @code{.c}
/// codec_video_play_file_t file;
/// if (codec_video_play_file_open("INTRO.SVD", &file) == CODEC_VIDEO_PLAY_OK) {
/// 	uint32_t bytes = codec_video_play_memory_get(&file.info);
/// }
/// @endcode
int32_t codec_video_play_file_open(const char *path, codec_video_play_file_t *file);

/// @brief The work RAM to give codec_video_play_start() for a video.
///
/// Two frames and a ring of twice its largest chunk and a little more: what rides out a pause of the drive with the CD
/// block's read ahead. More is used too, as a longer ring; the least codec_video_play_start() takes is a ring of one
/// chunk and 8 sectors.
///
/// @param info The video.
/// @returns The bytes, a multiple of 16.
///
/// Cost: a few cycles.
///
/// ### Example
/// @code{.c}
/// extern codec_video_play_file_t file;	// from codec_video_play_file_open()
/// static uint8_t work[512 * 1024];
/// if (codec_video_play_memory_get(&file.info) <= sizeof(work)) {
/// 	codec_video_play_start(&file, work, sizeof(work));
/// }
/// @endcode
uint32_t codec_video_play_memory_get(const codec_video_info_t *info);

/// @brief Starts a video: stops the one playing, sets up the screen and reads ahead.
///
/// The first frame and the sound start when enough is read, after some calls of codec_video_play_update().
///
/// @param file The file, from codec_video_play_file_open().
/// @param memory Work RAM the player keeps until the video is stopped or ends, at least 4-byte aligned. In work RAM-H,
/// a frame is copied by DMA; in work RAM-L, which the SCU's DMA can't read, by the CPU, and decoding there is slower.
/// @param size Its bytes: codec_video_play_memory_get().
/// @returns CODEC_VIDEO_PLAY_OK, CODEC_VIDEO_PLAY_ERROR_ARGUMENT (the video's sound has more channels than the setup's,
/// or colour RAM is in mode 2), CODEC_VIDEO_PLAY_ERROR_MEMORY, CODEC_VIDEO_PLAY_ERROR_SOUND or
/// CODEC_VIDEO_PLAY_ERROR_BUSY.
///
/// Cost: clearing the two bitmaps (256 KB of VRAM) and a few commands to the CD block and the sound driver.
///
/// ### Example
/// @code{.c}
/// extern codec_video_play_file_t file;	// from codec_video_play_file_open()
/// static uint8_t work[512 * 1024];
/// if (codec_video_play_start(&file, work, sizeof(work)) == CODEC_VIDEO_PLAY_OK) {
/// 	while (codec_video_play_state_get() < CODEC_VIDEO_PLAY_ENDED) {
/// 		codec_video_play_update();
/// 		vdp2_sync();
/// 		vdp2_sync_wait();
/// 	}
/// 	codec_video_play_stop();
/// }
/// @endcode
int32_t codec_video_play_start(const codec_video_play_file_t *file, void *memory, uint32_t size);

/// @brief The video goes on: takes what the drive read, decodes, gives the sound to its feed and shows the frame whose
/// time has come.
///
/// Once a field, from the program's loop (not from an interrupt), for a frame to be shown within a field of its time.
/// Does nothing when no video plays.
///
/// Cost: a call does at most half a frame's decoding by the master alone (codec/video.h), its share of the sound's (21%
/// of an SH-2 for 44.1 kHz stereo) and a frame's copy (4.6 ms by DMA). On the native, a 320x224 video in 256 colours
/// at 15 frames a second with that sound and the master alone takes 6 to 10 ms a call in the mean and up to 32 ms, past
/// a field; with CPU_JOB_SLAVE the master's mean is 2.4 ms (sdk/tests/video_play.py).
///
/// ### Example
/// @code{.c}
/// codec_video_play_update();
/// vdp2_sync();
/// vdp2_sync_wait();
/// @endcode
void codec_video_play_update(void);

/// @brief Stops the video, and gives the drive back. NBG0 is turned off; its registers, VRAM and colour RAM stay as the
/// player left them.
///
/// Cost: the job out, if one is, ends first; a few commands to the CD block and the sound driver; and it waits for the
/// vertical blank that takes NBG0 off, up to a field. Does nothing when no video plays or ended.
///
/// ### Example
/// @code{.c}
/// input_update();
/// if (input_count() != 0 && (input_get(0)->pressed & INPUT_B) != 0) {
/// 	codec_video_play_stop();
/// }
/// @endcode
void codec_video_play_stop(void);

/// @brief What the player is doing.
///
/// @returns The state.
///
/// Cost: a few cycles.
///
/// ### Example
/// @code{.c}
/// if (codec_video_play_state_get() == CODEC_VIDEO_PLAY_FAILED) {
/// 	// the disc couldn't be read
/// }
/// @endcode
codec_video_play_state_t codec_video_play_state_get(void);

/// @brief The figures of the video that plays, or of the last one.
///
/// @param stats Where they go.
///
/// Cost: a copy of the figures.
///
/// ### Example
/// @code{.c}
/// codec_video_play_stats_t stats;
/// codec_video_play_stats_get(&stats);
/// if (stats.late != 0) {
/// 	// the picture fell behind the sound
/// }
/// @endcode
void codec_video_play_stats_get(codec_video_play_stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_VIDEO_PLAY_H_ */
