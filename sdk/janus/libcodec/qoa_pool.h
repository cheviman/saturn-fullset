/**
 *    Name:         qoa_pool.h
 *    Description:  Sound effects kept in memory as QOA (#1096): decoded into a pool of sound RAM when they are played, the
 *                  beginning at once and the rest while the slot plays, and played with no decoding while they stay there.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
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
// The slot's place is worked out from the time and the pitch: the SCSP tells it for one slot at a time and to 4,096 samples
// (ST-077-R2 p. 89), and the driver uses that for its streams. So a pitch is changed with codec_qoa_pool_pitch_set().
//
// Every call here is the master's, outside interrupt handlers.

/// @brief What the calls return: done.
#define CODEC_QOA_POOL_OK		0
/// @brief A value out of its range, or a sound longer than SCSP_SOUND_SAMPLES_MAX samples or than the pool.
#define CODEC_QOA_POOL_ERROR_ARGUMENT	(-1)
/// @brief The bytes aren't a QOA file of one or two channels.
#define CODEC_QOA_POOL_ERROR_FORMAT	(-2)
/// @brief What plays leaves no room in the pool, or codec_qoa_pool_init() found none in sound RAM.
#define CODEC_QOA_POOL_ERROR_NO_ROOM	(-3)
/// @brief The sound driver took nothing: its queue is full, or it isn't the one the pool was made with
/// (scsp_sound_init() was called after codec_qoa_pool_init(), or never).
#define CODEC_QOA_POOL_ERROR_SOUND	(-4)

/// @brief The sounds an update decodes at most, those with the least time left.
#define CODEC_QOA_POOL_PARTS		8
/// @brief The start_ms and the hold_ms of a pool made with CODEC_QOA_POOL_DEFINE().
#define CODEC_QOA_POOL_START_MS		50
/** Ten fields of a PAL console, twelve of an NTSC one. */
#define CODEC_QOA_POOL_HOLD_MS		200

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
	/** Where the next frame is in the file. */
	uint32_t frame;
	/** The milliseconds until which its room can't be given out, though nothing plays it. */
	uint32_t until;
	/** The slots, or pairs of them, that play it. */
	uint8_t voices;
	/** 1 or 2. */
	uint8_t channels;
	/** A frame of it couldn't be read: what follows is silence. */
	bool bad;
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
	/** What the slot was given to until then (scsp_sound.c). */
	uint16_t takes;
	/** Whether it plays until it's stopped. */
	bool loop;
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
	uint32_t channels;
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

/// @brief How a pool is, set before codec_qoa_pool_init(): CODEC_QOA_POOL_DEFINE() fills it, and a program changes what it
/// wants of it.
typedef struct codec_qoa_pool_config {
	/// The samples of sound RAM, 2 bytes each: the longest sound's at least, and enough for all that play at once.
	uint32_t samples;
	/** The table of the sounds in the pool, and how many it holds. */
	codec_qoa_pool_sound_t *sounds;
	/** The sounds the table holds: with more in the pool, the ones that don't play make way. */
	uint16_t sounds_max;
	/// The slices (CODEC_QOA_SLICE_SAMPLES samples of a channel) an update decodes at most, 2 or more.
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
} codec_qoa_pool_config_t;

/// @brief A pool's figures since its codec_qoa_pool_init().
typedef struct codec_qoa_pool_stats {
	/// The sounds played.
	uint32_t plays;
	/** Those of them that were in the pool whole, with nothing to decode. */
	uint32_t again;
	/// The samples decoded, of every channel.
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
} codec_qoa_pool_play_t;

#define __CODEC_QOA_POOL_LINE	16
#define __CODEC_QOA_POOL_WORK_SIZE(slices) \
	((offsetof(codec_qoa_pool_work_t, samples) + (slices) * CODEC_QOA_SLICE_SAMPLES * sizeof(int16_t) + \
	__CODEC_QOA_POOL_LINE - 1) & ~(size_t)(__CODEC_QOA_POOL_LINE - 1))

/// @brief Defines a pool with its memory, at file scope: a static codec_qoa_pool_t of that name.
/// @details Its work RAM is 132 bytes a sound, some 1,700 for the pool and the job's table, and 40 a slice. With 32 sounds and
/// 80 slices, 9.1 KB; with CPU_JOB_MASTER the job's part isn't used, and a pool filled by hand may leave its work NULL.
///
/// @param name The pool's name.
/// @param pool_samples The samples of sound RAM, 2 bytes each.
/// @param sounds The sounds it can hold at once, whether they play or not.
/// @param update_slices The slices of 20 samples an update decodes at most. 80, 1,600 samples, take 3.8 ms of an SH-2 on
/// the native, and are two sounds at 44,100 Hz, or eight at 11,025, sixty times a second.
/// @param cpus CPU_JOB_MASTER, CPU_JOB_SLAVE or CPU_JOB_CPUS: who decodes.
///
/// ### Example
/// @code{.c}
/// // 96 KB of sound RAM for up to 32 effects, decoded by the slave.
/// CODEC_QOA_POOL_DEFINE(effects, 48 * 1024, 32, 80, CPU_JOB_SLAVE);
/// @endcode
#define CODEC_QOA_POOL_DEFINE(name, pool_samples, sounds, update_slices, cpus) \
	static_assert((sounds) > 0 && (update_slices) >= 2, "CODEC_QOA_POOL_DEFINE: a sound and 2 slices at least"); \
	static codec_qoa_pool_sound_t __codec_qoa_pool_sounds_##name[sounds]; \
	static uint8_t __codec_qoa_pool_work_##name[__CODEC_QOA_POOL_WORK_SIZE(update_slices)] \
	    __aligned(__CODEC_QOA_POOL_LINE); \
	static codec_qoa_pool_t name = { \
		{ (pool_samples), __codec_qoa_pool_sounds_##name, (sounds), (update_slices), \
		(codec_qoa_pool_work_t *)(void *)__codec_qoa_pool_work_##name, (cpus), CODEC_QOA_POOL_START_MS, \
		CODEC_QOA_POOL_HOLD_MS }, \
	}

/// @brief Takes the pool's sound RAM, with no sound in it. After scsp_sound_init(), and again after each one.
/// @details Called again with no scsp_sound_init() between, it empties the pool and keeps the sound RAM it took: its slots
/// have to be stopped first, and its samples to be no more than they were. It starts the job system if the pool uses it and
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
/// @param slot The slot, 0 to 31. A sound of two channels plays on it and on the next one, a channel at each side.
/// @param file The QOA file, 4-byte aligned: satasset's array. It stays where it is, and as it is, while the pool may have it:
/// codec_qoa_pool_forget() before its memory is used for something else.
/// @param size Its bytes.
/// @param play The pitch, the level, the pan and the loop, as scsp_sound_play() takes them. Two channels don't use the
/// pan.
/// @returns CODEC_QOA_POOL_OK, or an error, and then nothing was played.
/// @details The driver is told to start the slot once 160 samples are there. A sound that is in the pool isn't decoded
/// again.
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

/// @brief Plays several QOA sounds that start at the same sample, all of them or none (scsp_sound_play_together()).
///
/// @param pool The pool.
/// @param plays The sounds, each on slots of its own.
/// @param count How many: their slots are SCSP_SOUND_TOGETHER_MAX at most.
/// @returns CODEC_QOA_POOL_OK, or an error, and then nothing was played.
/// @details More of each is decoded before they start than for one alone, 160 samples for each sound of the group.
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

/// @brief Decodes what comes next of the sounds that play. Once a frame.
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
