/**
 *    Name:         qoa_pool.h
 *    Description:  Sound effects kept in memory as QOA (#1096): decoded into a pool of sound RAM when they are played, the
 *                  beginning at once and the rest while the slot plays, and played with no decoding while they stay there.
 *    Version:      0.5.3
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.5.3: config.slices may change between two updates, #1225);
 *                  29-12-2026 (0.5.2: codec_qoa_pool_replace() waits for a job while the release runs, #1212);
 *                  29-12-2026 (0.5.1: a sound of two channels that loses a slot gives up the other, #1194);
 *                  29-12-2026 (0.5.0: a play that takes the place of a slot's sound, codec_qoa_pool_replace(), #1175);
 *                  29-12-2026 (0.4.0: sounds kept as samples, copied and not decoded, #1169);
 *                  29-12-2026 (0.3.0: the sounds kept in 8 bits, half the sound RAM, #1160);
 *                  29-12-2026 (0.2.0: a play from a sample on, and the beginning left to the job, #1148);
 *                  27-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief Sound effects kept in memory as QOA (#1096): decoded into a pool of sound RAM when they are played, the
 * beginning at once and the rest while the slot plays, and played with no decoding while they stay there.
 */

#ifndef _JANUS_CODEC_QOA_POOL_H_
#define _JANUS_CODEC_QOA_POOL_H_

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/job.h>
#include <cpu/perf.h>
#include <scsp.h>

#include "qoa.h"

#ifdef __cplusplus
extern "C" {
#endif

// How it works. A QOA file is a fifth of its samples, and may be in any memory a CPU reads: work RAM, a cartridge, VRAM
// that is free. The slots play from sound RAM only, so a pool of it holds the sounds decoded lately, each in one piece:
//  - a play of a sound that isn't there takes room in the pool, decodes its first 160 samples, starts the slot, and goes
//    on to start_ms of it. The rest is decoded by codec_qoa_pool_update(), up to slices of it a call, first for the
//    sound with the least time left;
//  - a play of one that is there only starts the slot. The file's address says which sound it is;
//  - room is given out in a circle, over what isn't playing. While nothing else can make way the play is refused: no
//    sound that plays is cut.
//
// What isn't decoded yet. The slot goes on whatever the program does, so a frame that takes too long lets it reach what
// is still to be written, where a sound of before was. At least hold_ms from where the slot is, that is silence: a frame of
// that length, counted from the last update, is heard as a gap, and the sound goes on after it. In a longer one what
// was there before may be heard.
//
// From a sample on (#1148). codec_qoa_pool_play_t's from, or codec_qoa_pool_play_from(): the sound is heard from that
// sample, as after a pause. It is counted in the file's samples; past its end the play is refused. A sound that is whole in
// the pool only needs the slot started further on. One that isn't is decoded from that place's QOA frame (5,120 samples,
// each frame with its own predictor): what is before the sample in its frame is decoded and dropped, up to 5,119 samples,
// by whoever decodes the beginning, and the pool then holds the sound from there on only, so a later play from before it
// decodes it again. With a loop, a from past loop_start is heard to the end and then from loop_start on, the loop as
// always: the slot can't begin in the middle of a loop, so the pool keeps the loop turned, from that sample on, in a room
// of its own, which only a play from the same sample uses again. A loop's last sample is its first again (scsp.h): from
// there is from loop_start. A program that counts time wraps it itself: with loop_start L and n samples,
// from = L + (played - L) % (n - 1 - L).
//
// The beginning left to the job (#1148). With config.begins, a play that needs decoding returns with nothing decoded: each
// sound's beginning, start_ms of it, is a job of its own, which decodes, writes it to sound RAM and clears the silence after
// it, and codec_qoa_pool_update() starts the slot once it's there. So it is heard at the first update after the play, or
// at a later one if the job isn't done by then. Until then the slot is silent, codec_qoa_pool_playing() says true,
// codec_qoa_pool_stop() and another play on the slot drop it unheard, codec_qoa_pool_pitch_set() changes what it will
// start with, and a sound of another kind played on the slot drops it too. Sounds played together start together, once
// all of them have theirs. A sound that is already there in the pool starts in the call, as without begins. A beginning's
// job has 640 bytes of samples on its CPU's stack (IP_SLAVE_STACK_SIZE).
//
// What it saves the master, on the native at 26.87 MHz, sounds at 22,050 Hz with the start_ms of 50, the pool in high work
// RAM decoding on the master against one with begins, all of it in low work RAM (sdk/tests/qoa_pool.py):
//
//                                             master decodes          begins: the play,    and the update
//                                             in the play                                  that starts it
//   one sound                                 6.3 ms (169,000 cycles) 0.6 ms (16,000)      0.5 ms (13,000), the next one
//   three together                            18.3 ms (491,000)       1.1 ms (30,000)      0.7 ms (20,000), the second
//   one from 5,119 samples into its frame     18.9 ms (508,000)       0.6 ms (16,000)      0.5 ms (13,000), the second
//   one that is whole in the pool             0.23 ms (6,300)         0.37 ms (9,800)      none
//
// The updates after those cost what they cost a pool with a job and no begins: each writes the samples its job decoded.
//
// In 8 bits (#1160). With config.pcm8b the pool keeps its sounds as the SCSP's PCM8B, two's complement bytes (ST-077-R2
// p. 37), and a slot plays each as the 16-bit sample with that byte on top: half the sound RAM, the same seconds in half
// the pool. samples, here and in every figure, counts samples in both sizes. Whoever decodes makes the bytes, in the same
// memory the 16-bit samples were decoded into, so the job's memory is the same. The samples are cut, not rounded: the byte
// is the sample's high one. Rounding would take an add and a clamp a sample, past 32,767, for the same noise; cutting
// leaves every sample 0 to 255 under its value. That is an error of 74 (of 32,768) rms around a level of -128, noise 50 dB
// under a full-scale sine and dB for dB nearer to a quieter sound, on top of QOA's own. The -128 is a constant that isn't
// heard; a passage of a few units around 0 plays as 0 and -256. An effect that is quiet all along is better encoded loud
// and played at a lower level. On the native (sdk/tests/qoa_pool.py, sounds at 22,050 Hz), against 16 bits: the play of
// one new sound 5.3 ms for 6.3 and of four 20.1 for 24.4, since half the bytes go to sound RAM; an update where the
// master decodes 4.9 ms for 5.0 with one and 6.1 for 6.5 with four; with the slave decoding, the master's update 0.7 for
// 1.1 and 1.3 for 2.3, and the slave's job, which makes the bytes, 3.3 for 2.9 and 4.2 for 3.7.
//
// Sounds kept as samples (#1169). For a program with no time to decode while it plays, a slave that draws among them: a
// sound that is already samples, 8 bits signed or 16 big-endian as the SCSP reads them (ST-077-R2 p. 37), one or two
// channels, each channel an array of its own. A codec_qoa_pool_samples_t says where they are (CODEC_QOA_POOL_SAMPLES()),
// and it is played where a QOA file is, its address as file and its own size as size: every call of the pool takes it, in
// a group with QOA sounds too. The room, the voices, the loop, a play from a sample on, the silence up to hold_ms and
// what makes way are as for any sound. What differs:
//  - nothing is decoded and no job is posted for it: its beginning is copied by the call that plays it, on the CPU that
//    calls, with config.begins as without;
//  - codec_qoa_pool_update() copies the rest, on the CPU that calls, up to config.copy_bytes a call, first for the sound
//    with the least time left, whether or not a job of the decoding is out;
//  - its width has to be the pool's: 8 bits with config.pcm8b, 16 without. The other is refused
//    (CODEC_QOA_POOL_ERROR_FORMAT), never converted.
// The code that copies them is linked into a program that uses CODEC_QOA_POOL_SAMPLES() and no other; the pool's own
// calls hold a test of the kind of sound and an indirect call. //? Neither the bytes of one and the other nor the cycles
// of a play and of an update, beside QOA's, are measured yet: sdk/tests/qoa_pool/samples.c prints the times.
//
// One sound in place of another (#1175). The room of a sound that is stopped, or played over, is kept for 100 ms, so a
// play that only fits in it is refused just after codec_qoa_pool_stop(). codec_qoa_pool_replace() is that play: it stops
// what the slot plays, waits in the call for the driver to take the key off and for its release, 6 ms in all after the
// driver's, and then plays. So the new sound isn't written over the old one while the slot still reads it. It stops and
// waits only when there is no room without that: with room, it is codec_qoa_pool_play_from().
//
// Two channels, two slots (#1194). A sound of two channels is one sound: a play that takes either of its slots stops it
// on the other too, in the same call, and so does one that waited, which is never heard. A sound that isn't the pool's on
// either of them (scsp_sound_play() and the rest) does the same at the pool's next call that looks at its slots. A play of
// two channels on the same two slots takes both, and the pool queues no key off for it.
//
// The slot's place is worked out from the time and the pitch: the SCSP tells it for one slot at a time and to 4,096 samples
// (ST-077-R2 p. 89), and the driver uses that for its streams. So a pitch is changed with codec_qoa_pool_pitch_set().
//
// Every call here is the master's, outside interrupt handlers.

/// @brief What the calls return: done.
#define CODEC_QOA_POOL_OK		0
/// @brief A value out of its range, or a sound longer than SCSP_SOUND_SAMPLES_MAX samples or than the pool.
#define CODEC_QOA_POOL_ERROR_ARGUMENT	(-1)
/// @brief The bytes aren't a QOA file of one or two channels, or are samples of the width that isn't the pool's.
#define CODEC_QOA_POOL_ERROR_FORMAT	(-2)
/// @brief What plays leaves no room in the pool, or codec_qoa_pool_init() found none in sound RAM.
#define CODEC_QOA_POOL_ERROR_NO_ROOM	(-3)
/// @brief The sound driver took nothing: its queue is full, or it isn't the one the pool was made with
/// (scsp_sound_init() was called after codec_qoa_pool_init(), or never).
#define CODEC_QOA_POOL_ERROR_SOUND	(-4)

/// @brief The bytes of a job's memory, config.work, for so many slices an update.
#define CODEC_QOA_POOL_WORK_SIZE(slices) \
	((offsetof(codec_qoa_pool_work_t, samples) + (slices) * CODEC_QOA_SLICE_SAMPLES * sizeof(int16_t) + 15) & ~(size_t)15)

/// @brief The sounds an update decodes at most, those with the least time left.
#define CODEC_QOA_POOL_PARTS		8
/// @brief The start_ms and the hold_ms of a pool made with CODEC_QOA_POOL_DEFINE().
#define CODEC_QOA_POOL_START_MS		50
/** Ten fields of a PAL console, twelve of an NTSC one. */
#define CODEC_QOA_POOL_HOLD_MS		200
/// @brief The bytes of samples an update copies at most, for a config.copy_bytes of 0.
/// @details At 60 updates a second a 16-bit channel at 44,100 Hz takes 1,470. Sound RAM takes some 34 cycles a longword
/// (docs/decisions.md, #117), so 4,096 bytes are some 1.3 ms of the SH-2.
#define CODEC_QOA_POOL_COPY_BYTES	4096
/// @brief What a codec_qoa_pool_samples_t begins with, "pcms", where a QOA file has "qoaf".
#define CODEC_QOA_POOL_SAMPLES_MAGIC	0x70636D73UL

/// @brief What the pool does with a sound kept as samples: the pool's own.
extern const struct __codec_qoa_pool_ops __codec_qoa_pool_samples_ops;

/// @brief A sound that is samples and not a QOA file (#1169): made with CODEC_QOA_POOL_SAMPLES(), played where a file is.
/// It stays where it is, and as it is, as its samples do, while the pool may have it (codec_qoa_pool_forget()).
typedef struct codec_qoa_pool_samples {
	/// CODEC_QOA_POOL_SAMPLES_MAGIC.
	uint32_t magic;
	/** What the pool does with it. */
	const struct __codec_qoa_pool_ops *ops;
	/** The samples of its only channel, or of the left one. */
	const void *data;
	/** Those of the right channel, or NULL for a sound of one. */
	const void *right;
	/** The samples of a channel, up to SCSP_SOUND_SAMPLES_MAX. */
	uint32_t samples;
	/** 8 bits signed; 16 bits big-endian, 2-byte aligned, without. */
	bool pcm8b;
} codec_qoa_pool_samples_t;

/// @brief A codec_qoa_pool_samples_t's value: its data, its right channel or NULL, the samples of each and its width.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init(), its config.pcm8b true
/// extern const uint8_t engine_data[];	// 8-bit samples at 22,050 Hz
/// static const codec_qoa_pool_samples_t engine = CODEC_QOA_POOL_SAMPLES(engine_data, NULL, 13000, true);
/// scsp_sound_play_t play = { .loop = true };
/// codec_qoa_pool_pitch_get(22050, &play);
/// (void)codec_qoa_pool_play(effects, 16, &engine, sizeof(engine), &play);
/// @endcode
#define CODEC_QOA_POOL_SAMPLES(data, right, samples, pcm8b) \
	{ CODEC_QOA_POOL_SAMPLES_MAGIC, &__codec_qoa_pool_samples_ops, (data), (right), (samples), (pcm8b) }

/// @brief A sound in the pool: the pool's own.
typedef struct codec_qoa_pool_sound {
	/** The file, NULL for a place of the table with none. */
	const uint8_t *file;
	/** The file's bytes. */
	uint32_t size;
	/** Its first sample in the pool, and each channel's. */
	uint32_t at;
	/** The samples of a channel. */
	uint32_t samples;
	/** The samples of each channel that are decoded and in sound RAM. */
	uint32_t written;
	/** Up to what sample of each channel no old sound is left: written or cleared. */
	uint32_t quiet;
	/** Where the next frame is in the file; 0 for a sound that is samples. */
	uint32_t frame;
	/** The milliseconds until which its room can't be given out, though nothing plays it. */
	uint32_t until;
	/** The same for a key off the pool queued, which codec_qoa_pool_replace() waits for instead. */
	uint32_t released;
	/** The slots, or pairs of them, that play it. */
	uint8_t voices;
	/** 1 or 2. */
	uint8_t channels;
	/** A frame of it couldn't be read: what follows is silence. */
	bool bad;
	/** The pool's pcm8b: its samples in sound RAM are bytes. */
	bool pcm8b;
	/** The file's sample that is the room's first. */
	uint32_t first;
	/** The room's sample where the file goes on from back: samples for a sound that isn't a turned loop. */
	uint32_t turn;
	/** The loop's start a turned loop goes back to, in the file's samples. */
	uint32_t back;
	/** The samples of the open frame's start still to be decoded and dropped. */
	uint32_t skip;
	/** Its decoding, in the open frame. */
	codec_qoa_channel_t qoa[SCSP_SOUND_FEED_CHANNELS_MAX];
} codec_qoa_pool_sound_t;

/// @brief A slot that plays one of the pool's sounds: the pool's own.
typedef struct codec_qoa_pool_voice {
	/** The sound, or NULL. */
	codec_qoa_pool_sound_t *sound;
	/** The samples it plays a second. */
	uint32_t rate;
	/** The sample it was at, at the millisecond since. */
	uint32_t from;
	/** The millisecond from is of. */
	uint32_t since;
	/** While it waits for its beginning: how the slot will play it, loop_start counted from where it starts. */
	scsp_sound_play_t play;
	/** While it waits: the samples of its sound that have to be there. */
	uint32_t need;
	/** While it waits: the play it was part of, whose sounds start together. */
	uint32_t group;
	/** What the slot was given to until then (scsp_sound.c). */
	uint16_t takes;
	/** The same of the next slot, for one of two channels that waits. */
	uint16_t second;
	/** Whether it plays until it's stopped. */
	bool loop;
	/** Whether the slot hasn't been started yet. */
	bool waiting;
} codec_qoa_pool_voice_t;

/// @brief The slices of one sound decoded by a job: the pool's own.
typedef struct codec_qoa_pool_part {
	/** The sound's decoding, brought back when the job is done. */
	codec_qoa_channel_t qoa[SCSP_SOUND_FEED_CHANNELS_MAX];
	/** The sound. */
	codec_qoa_pool_sound_t *sound;
	/** Where its samples are among the job's, the first channel's and then the second's. */
	uint32_t at;
	/** The slices of each channel. */
	uint16_t slices;
	/** The samples of each channel they gave. */
	uint16_t count;
	/** The sound's channels. */
	uint16_t channels;
	/** Whether the job leaves the samples as bytes, each channel's from where its 16-bit ones were. */
	bool pcm8b;
	/** The slices decoded and dropped before them. */
	uint32_t drop;
} codec_qoa_pool_part_t;

/// @brief What a job is given and gives back: the pool's own, in cache lines of its own.
typedef struct codec_qoa_pool_work {
	/** What it decodes. */
	codec_qoa_pool_part_t parts[CODEC_QOA_POOL_PARTS];
	/** How many. */
	uint32_t count;
	/** The decoded samples. */
	int16_t samples[];
} codec_qoa_pool_work_t;

/// @brief One sound's beginning, decoded by a job (config.begins): the pool's own, in cache lines of its own.
typedef struct codec_qoa_pool_begin {
	/** The sound as the job has it, brought back when it's done. */
	codec_qoa_pool_sound_t copy;
	/** The sound, or NULL for one that is free. */
	codec_qoa_pool_sound_t *sound;
	/** The pool's first byte in sound RAM. */
	uint32_t address;
	/** The samples it writes up to, and the sample up to which it leaves no old sound. */
	uint32_t to;
	/** See to. */
	uint32_t quiet_to;
	/** The samples of every channel it decoded, and of silence. */
	uint32_t decoded;
	/** See decoded. */
	uint32_t cleared;
	/** Its job, CPU_JOB_NONE until it is posted. */
	cpu_job_id_t job;
} __aligned(16) codec_qoa_pool_begin_t;

/// @brief How a pool is, set before codec_qoa_pool_init(): CODEC_QOA_POOL_DEFINE() fills it, and a program changes what it
/// wants of it.
typedef struct codec_qoa_pool_config {
	/// The samples of sound RAM, 2 bytes each, or 1 with pcm8b: the longest sound's at least, and enough for all that play
	/// at once.
	uint32_t samples;
	/** The table of the sounds in the pool, and how many it holds. */
	codec_qoa_pool_sound_t *sounds;
	/** The sounds the table holds: with more in the pool, the ones that don't play make way. */
	uint16_t sounds_max;
	/// The slices (CODEC_QOA_SLICE_SAMPLES samples of a channel) an update decodes at most, 2 or more.
	/// codec_qoa_pool_update() reads it at each call, so a program may write another one between two calls (#1225): more
	/// for the sounds that have to start now, less in what is left of a long frame. 2 or more still, for a sound of two
	/// channels takes two; and with a job, never more than work was sized for (CODEC_QOA_POOL_WORK_SIZE() of the first
	/// value, CODEC_QOA_POOL_DEFINE()'s update_slices): the job's samples would be written past it. A sound that gets
	/// less than it plays for long enough falls behind, silent until it is decoded.
	uint16_t slices;
	/** The memory of the job, or NULL when the master decodes in the call. */
	codec_qoa_pool_work_t *work;
	/// CPU_JOB_MASTER decodes in the call. CPU_JOB_SLAVE or CPU_JOB_CPUS decodes by a job, whose samples go to sound RAM
	/// in the next call.
	uint8_t workers;
	/// The milliseconds of a sound decoded by the call that plays it: what the slot plays until the updates have the next
	/// samples there, two frames of the game with a job and one without.
	uint16_t start_ms;
	/// The milliseconds, from where the slot is, that are samples or silence: the longest frame that leaves no old sound.
	uint16_t hold_ms;
	/// NULL, and the call that plays a sound decodes its beginning. Or an array of begins_max of them: the beginnings are
	/// jobs' (see above), with workers CPU_JOB_SLAVE or CPU_JOB_CPUS. Both are read by codec_qoa_pool_init() only.
	codec_qoa_pool_begin_t *begins;
	/// The beginnings that can be out at once, one a sound; a play that needs more is refused with no room. 0 without begins.
	uint16_t begins_max;
	/// The sounds are kept in 8 bits (PCM8B), a byte a sample: see "In 8 bits" above. false, 16 bits, as
	/// CODEC_QOA_POOL_DEFINE() leaves it. Read by codec_qoa_pool_init() only.
	bool pcm8b;
	/// The bytes an update copies at most for the sounds kept as samples, 4 or more; 0, as CODEC_QOA_POOL_DEFINE() leaves
	/// it, is CODEC_QOA_POOL_COPY_BYTES.
	uint32_t copy_bytes;
} codec_qoa_pool_config_t;

/// @brief A pool's figures since its codec_qoa_pool_init().
typedef struct codec_qoa_pool_stats {
	/// The sounds played.
	uint32_t plays;
	/** Those of them that were in the pool whole, with nothing to decode. */
	uint32_t again;
	/// The samples decoded, or copied for a sound that is samples, of every channel.
	uint32_t decoded;
	/** The samples of silence written after what was decoded. */
	uint32_t cleared;
	/// The updates that found a slot past what was decoded of its sound: a gap was heard before each run of them.
	uint32_t late;
	/// The plays refused for want of room.
	uint32_t no_room;
} codec_qoa_pool_stats_t;

/// @brief A pool of sound RAM with the sounds decoded in it. All but config is the pool's own.
typedef struct codec_qoa_pool {
	/** How it is. */
	codec_qoa_pool_config_t config;
	/** Its figures. */
	codec_qoa_pool_stats_t stats;
	/** Its first byte in sound RAM, 0 before codec_qoa_pool_init(). */
	uint32_t address;
	/** The scsp_sound_init() it took it after. */
	uint32_t starts;
	/** The sample the next room is looked for from. */
	uint32_t next;
	/** The milliseconds since codec_qoa_pool_init(), and what is over them. */
	uint32_t ms;
	/** The microseconds over ms. */
	uint32_t us;
	/** What times them. */
	cpu_perf_t perf;
	/** The job that is out. */
	cpu_job_id_t job;
	/** The number of the last play that waited. */
	uint32_t group;
	/** config's begins and begins_max, as codec_qoa_pool_init() took them. */
	codec_qoa_pool_begin_t *begins;
	/** See begins. */
	uint16_t begins_max;
	/** config's pcm8b, as codec_qoa_pool_init() took it. */
	bool pcm8b;
	/** What each slot plays: a sound of two channels is the first slot's. */
	codec_qoa_pool_voice_t voices[SCSP_SLOT_COUNT];
} codec_qoa_pool_t;

/// @brief One sound for codec_qoa_pool_play_together().
typedef struct codec_qoa_pool_play {
	/** The slot, 0 to 31. A sound of two channels takes the next one too. */
	uint8_t slot;
	/** The QOA file, 4-byte aligned, where it stays while the pool has it. */
	const void *file;
	/** The file's bytes. */
	uint32_t size;
	/** How it plays, as scsp_sound_play()'s: codec_qoa_pool_pitch_get() has the pitch of the file's rate. */
	scsp_sound_play_t play;
	/** The sample of the file it is heard from, 0 for its beginning: see "From a sample on" above. */
	uint32_t from;
} codec_qoa_pool_play_t;

#define __CODEC_QOA_POOL_LINE	16
/// @brief Defines a pool with its memory, at file scope: a static codec_qoa_pool_t of that name.
/// @details Its work RAM is 144 bytes a sound, some 2,400 for the pool and the job's table, and 40 a slice. With 32 sounds
/// and 80 slices, 9.8 KB, and 176 more for each of begins; with CPU_JOB_MASTER the job's part isn't used, and a pool filled by hand may leave its work NULL.
/// The memory is the program's .bss, high work RAM. A program short of it fills a pool by hand, all of it in low work RAM
/// (mm/lwram.h), which both SH-2 read:
/// @code{.c}
/// #include <string.h>
/// #include <mm/lwram.h>
///
/// codec_qoa_pool_t * const effects = lwram_malloc(sizeof(codec_qoa_pool_t));
/// memset(effects, 0, sizeof(*effects)); // codec_qoa_pool_init() takes a pool that is all zeros or one it made before
/// effects->config = (codec_qoa_pool_config_t) {
/// 	.samples = 48 * 1024,
/// 	.sounds = lwram_malloc(32 * sizeof(codec_qoa_pool_sound_t)),
/// 	.sounds_max = 32,
/// 	.slices = 80,
/// 	.work = lwram_memalign(16, CODEC_QOA_POOL_WORK_SIZE(80)),
/// 	.workers = CPU_JOB_SLAVE,
/// 	.start_ms = CODEC_QOA_POOL_START_MS,
/// 	.hold_ms = CODEC_QOA_POOL_HOLD_MS,
/// 	.begins = lwram_memalign(16, 8 * sizeof(codec_qoa_pool_begin_t)), // or NULL
/// 	.begins_max = 8                                                   // or 0
/// };
/// (void)codec_qoa_pool_init(effects);
/// @endcode
///
/// @param name The pool's name.
/// @param pool_samples The samples of sound RAM, 2 bytes each: 1 byte with config.pcm8b, set before codec_qoa_pool_init().
/// @param sounds The sounds it can hold at once, whether they play or not.
/// @param update_slices The slices of 20 samples an update decodes at most. 80, 1,600 samples, take 3.8 ms of an SH-2 on
/// the native, and are two sounds at 44,100 Hz, or eight at 11,025, sixty times a second.
/// @param cpus CPU_JOB_MASTER, CPU_JOB_SLAVE or CPU_JOB_CPUS: who decodes.
///
/// ### Example
/// @code{.c}
/// // 96 KB of sound RAM for up to 32 effects, decoded by the slave.
/// CODEC_QOA_POOL_DEFINE(effects, 48 * 1024, 32, 80, CPU_JOB_SLAVE);
/// // The same seconds in 48 KB: in 8 bits, with effects.config.pcm8b = true before codec_qoa_pool_init().
/// @endcode
#define CODEC_QOA_POOL_DEFINE(name, pool_samples, sounds, update_slices, cpus) \
	static_assert((sounds) > 0 && (update_slices) >= 2, "CODEC_QOA_POOL_DEFINE: a sound and 2 slices at least"); \
	static codec_qoa_pool_sound_t __codec_qoa_pool_sounds_##name[sounds]; \
	static uint8_t __codec_qoa_pool_work_##name[CODEC_QOA_POOL_WORK_SIZE(update_slices)] \
	    __aligned(__CODEC_QOA_POOL_LINE); \
	static codec_qoa_pool_t name = { \
		{ (pool_samples), __codec_qoa_pool_sounds_##name, (sounds), (update_slices), \
		(codec_qoa_pool_work_t *)(void *)__codec_qoa_pool_work_##name, (cpus), CODEC_QOA_POOL_START_MS, \
		CODEC_QOA_POOL_HOLD_MS }, \
	}

/// @brief Takes the pool's sound RAM, with no sound in it. After scsp_sound_init(), and again after each one.
/// A pool with begins has its jobs write sound RAM: codec_qoa_pool_forget() of everything before scsp_sound_init().
/// @details Called again with no scsp_sound_init() between, it empties the pool and keeps the sound RAM it took: its slots
/// have to be stopped first, and its bytes of sound RAM (samples, twice that without pcm8b) to be no more than they were.
/// It starts the job system if the pool uses it and
/// the program hasn't (cpu_jobs_init()), and this CPU's time counter (cpu_perf_init()).
///
/// @param pool The pool, its config set.
/// @returns CODEC_QOA_POOL_OK, CODEC_QOA_POOL_ERROR_ARGUMENT, CODEC_QOA_POOL_ERROR_NO_ROOM or CODEC_QOA_POOL_ERROR_SOUND.
///
/// ### Example
/// @code{.c}
/// CODEC_QOA_POOL_DEFINE(effects, 48 * 1024, 32, 80, CPU_JOB_SLAVE);
///
/// void
/// effects_init(void)
/// {
/// 	effects.config.start_ms = 80; // a game of 30 frames a second
/// 	(void)codec_qoa_pool_init(&effects); // after scsp_sound_init()
/// }
/// @endcode
int32_t codec_qoa_pool_init(codec_qoa_pool_t *pool);

/// @brief The pitch that plays a rate at its own speed, into play's oct and fns.
/// @param rate The rate in Hz, from 173 to 384,000: a file's is codec_qoa_info_t's, and satasset's header has it.
/// @param play Where they go. The rest of it is left as it is.
///
/// ### Example
/// @code{.c}
/// scsp_sound_play_t play = { .level = 0 };
/// codec_qoa_pool_pitch_get(22050, &play); // oct -1, fns 0
/// @endcode
void codec_qoa_pool_pitch_get(uint32_t rate, scsp_sound_play_t *play);

/// @brief Plays a QOA sound from memory.
///
/// @param pool The pool.
/// @param slot The slot, 0 to 31. A sound of two channels plays on it and on the next one, a channel at each side; a play
/// on either of them later stops it on both.
/// @param file The QOA file, 4-byte aligned: satasset's array; or a codec_qoa_pool_samples_t, size then its sizeof. It
/// stays where it is, and as it is, while the pool may have it:
/// codec_qoa_pool_forget() before its memory is used for something else.
/// @param size Its bytes.
/// @param play The pitch, the level, the pan and the loop, as scsp_sound_play() takes them. Two channels don't use the
/// pan.
/// @returns CODEC_QOA_POOL_OK, or an error, and then nothing was played.
/// @details The driver is told to start the slot once 160 samples are there; with config.begins, by the update that finds
/// the beginning there. A sound that is in the pool isn't decoded again.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// extern const uint32_t shot[];	// from saturn_add_asset(mygame shot.wav FORMAT qoa CHANNELS 1 RATE 22050)
/// extern const uint32_t shot_size;
/// scsp_sound_play_t play = { .level = 8 };
/// codec_qoa_pool_pitch_get(22050, &play);
/// (void)codec_qoa_pool_play(effects, 16, shot, shot_size, &play);
/// @endcode
int32_t codec_qoa_pool_play(codec_qoa_pool_t *pool, uint8_t slot, const void *file, uint32_t size,
    const scsp_sound_play_t *play);

/// @brief codec_qoa_pool_play() from a sample on.
///
/// @param pool The pool.
/// @param slot As codec_qoa_pool_play()'s.
/// @param file As codec_qoa_pool_play()'s.
/// @param size As codec_qoa_pool_play()'s.
/// @param play As codec_qoa_pool_play()'s, loop_start counted from the file's first sample as ever.
/// @param from The file's sample it is heard from, 0 to the last: see "From a sample on" above.
/// @returns As codec_qoa_pool_play(); CODEC_QOA_POOL_ERROR_ARGUMENT for a from past the sound's end.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// extern const uint32_t engine[];	// a QOA file of one channel at 22,050 Hz
/// extern const uint32_t engine_size;
/// scsp_sound_play_t play = { .loop = true, .loop_start = 4410 };
/// codec_qoa_pool_pitch_get(22050, &play);
/// // It had been heard for 90 fields of 60 a second, inside its first pass of the loop
/// (void)codec_qoa_pool_play_from(effects, 16, engine, engine_size, &play, 90 * 22050 / 60);
/// @endcode
int32_t codec_qoa_pool_play_from(codec_qoa_pool_t *pool, uint8_t slot, const void *file, uint32_t size,
    const scsp_sound_play_t *play, uint32_t from);

/// @brief Plays several QOA sounds that start at the same sample, all of them or none (scsp_sound_play_together()).
///
/// @param pool The pool.
/// @param plays The sounds, each on slots of its own.
/// @param count How many: their slots are SCSP_SOUND_TOGETHER_MAX at most.
/// @returns CODEC_QOA_POOL_OK, or an error, and then nothing was played.
/// @details More of each is decoded before they start than for one alone, 160 samples for each sound of the group. With
/// config.begins, a group that waits takes a beginning for each of its sounds that needs one.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// extern const uint32_t low[], high[];	// two QOA files
/// extern const uint32_t low_size, high_size;
/// const codec_qoa_pool_play_t both[2] = {
/// 	{ .slot = 16, .file = low, .size = low_size, .play = { .oct = -1 } },
/// 	{ .slot = 17, .file = high, .size = high_size, .play = { .oct = -1, .level = 16 } }
/// };
/// (void)codec_qoa_pool_play_together(effects, both, 2);
/// @endcode
int32_t codec_qoa_pool_play_together(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *plays, uint32_t count);

/// @brief Plays a sound in the place of the one a slot plays, waiting for that one's room if it needs it (#1175).
///
/// @param pool The pool.
/// @param play The sound, as codec_qoa_pool_play_together()'s: a QOA file or samples, from a sample on if from says so.
/// @returns As codec_qoa_pool_play_from(). With CODEC_QOA_POOL_ERROR_NO_ROOM the slot's sound was stopped all the same:
/// what else plays leaves no room.
/// @details With room in the pool for the new sound it is codec_qoa_pool_play_from(), and the call costs what that does.
/// Without it, the slot's sound is stopped and the call waits for the driver to take the key off and 6 ms more for its
/// release; then the sound is played. A job of the decoding that is out is waited for too, while the release runs. It
/// waits for the release of every sound stopped or played over in the last 100 ms, so a program that wants the room of
/// two calls codec_qoa_pool_stop() on one and this on the other.
///
/// With config.begins the new sound is heard from the update that finds its beginning there, as any other, and that can
/// be a frame later than with room elsewhere (#1212). The job that brings the beginning writes it into the old sound's
/// room as it decodes, so it is posted only once the release is over: 6.9 ms after the call, against 0.5 with room. On
/// the native emulator, one channel at 44,100 Hz with a start_ms of 50 and a hold_ms of 200, the job takes 12.7 ms (some
/// 7.6 to decode and write the 50 ms, the rest to clear the silence after them): it is done 19.7 ms after the call
/// against 13.3, so a program that calls right after V-blank and updates once a frame has the sound keyed on at the
/// second V-blank instead of the first. Recovering it would take a beginning decoded into work RAM while the release
/// runs and copied after it. //? Not measured on the console.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// extern const uint32_t bang[];	// a QOA file of one channel at 22,050 Hz
/// extern const uint32_t bang_size;
/// codec_qoa_pool_play_t next = { .slot = 16, .file = bang, .size = bang_size };
/// codec_qoa_pool_pitch_get(22050, &next.play);
/// (void)codec_qoa_pool_replace(effects, &next); // whatever slot 16 played, in this same frame
/// @endcode
int32_t codec_qoa_pool_replace(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *play);

/// @brief Decodes, or copies, what comes next of the sounds that play. Once a frame.
/// @param pool The pool.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// for (;;) {
/// 	codec_qoa_pool_update(effects);
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
void codec_qoa_pool_update(codec_qoa_pool_t *pool);

/// @brief Stops the sound a slot plays, if it's one of the pool's.
/// @param pool The pool.
/// @param slot The slot it was played on.
/// @returns CODEC_QOA_POOL_OK, also when it plays none, CODEC_QOA_POOL_ERROR_ARGUMENT, or CODEC_QOA_POOL_ERROR_SOUND, and it
/// goes on.
/// @details What was decoded of it stays in the pool.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// (void)codec_qoa_pool_stop(effects, 16);
/// @endcode
int32_t codec_qoa_pool_stop(codec_qoa_pool_t *pool, uint8_t slot);

/// @brief Changes the pitch of the sound a slot plays, if it's one of the pool's (scsp_sound_changes_set()).
/// @param pool The pool.
/// @param slot The slot it was played on.
/// @param oct The octave, -8 to 7.
/// @param fns The frequency number, 0 to 1023.
/// @returns As codec_qoa_pool_stop().
/// @details With scsp_sound_pitch_set() the pool wouldn't know where the slot is. The level and the pan are
/// scsp_sound_level_set()'s, as any slot's.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// (void)codec_qoa_pool_pitch_set(effects, 16, -1, 512); // half as high again
/// @endcode
int32_t codec_qoa_pool_pitch_set(codec_qoa_pool_t *pool, uint8_t slot, int8_t oct, uint16_t fns);

/// @brief Whether a slot plays one of the pool's sounds, from its play to its end: some 100 ms after its last sample.
/// @param pool The pool.
/// @param slot The slot it was played on.
/// @returns false before a play, after its end or its stop, and once the slot was given to another sound.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// bool shooting = codec_qoa_pool_playing(effects, 16);
/// @endcode
bool codec_qoa_pool_playing(codec_qoa_pool_t *pool, uint8_t slot);

/// @brief Forgets a file: its memory may be used for something else. Slots that play it are stopped.
/// @param pool The pool.
/// @param file The file, or NULL for all of them.
/// @returns As codec_qoa_pool_stop(): with CODEC_QOA_POOL_ERROR_SOUND it isn't forgotten.
///
/// ### Example
/// @code{.c}
/// extern codec_qoa_pool_t *effects;	// after codec_qoa_pool_init()
/// (void)codec_qoa_pool_forget(effects, NULL); // the next level's sounds are loaded over these
/// @endcode
int32_t codec_qoa_pool_forget(codec_qoa_pool_t *pool, const void *file);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_QOA_POOL_H_ */
