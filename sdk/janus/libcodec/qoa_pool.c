/**
 *    Name:         qoa_pool.c
 *    Description:  Sound effects kept in memory as QOA, decoded into a pool of sound RAM as they play: see qoa_pool.h.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/job.h>
#include <cpu/perf.h>
#include <scsp.h>

#include "qoa_feed.h"
#include "qoa_pool.h"

#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX

// Sound RAM as the SH-2 reaches it, cache-through (SCU User's Manual, Figure 1.5, "Sound Region"), and Janus's own calls of
// the driver's SH-2 side: scsp-internal.h has them, which isn't a public header.
#define SOUND_RAM(x)		(0x25A00000UL + (x))
extern uint32_t __scsp_sound_take(uint32_t bytes);
extern uint32_t __scsp_sound_starts(void);
extern uint16_t __scsp_sound_takes(uint8_t slot);

// A slot at OCT 0 and FNS 0 plays 44,100 samples a second, and FNS is over 1024 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define FNS_ONE			1024
#define OCT_MIN			(-8)
#define OCT_MAX			7

#define MS			1000

// The slices decoded at a time before a slot starts, for each sound of its group, and between two looks at who needs them
// most: 160 samples, 3.6 ms at a slot's 44,100 Hz, are decoded and written in some 0.5 ms.
#define CHUNK_SLICES		8
#define CHUNK_SAMPLES		(CHUNK_SLICES * CODEC_QOA_SLICE_SAMPLES)

// What the room of a sound is kept after its last sample, or after the call that stops it. The driver takes a command in
// some 0.2 ms (sdk/tests/qoa_pool.py), later with others before it; a key off's release reads on for up to 2,048 samples,
// 46 ms (sdk/tests/audio_stream.py's TAIL); and the time here is worked out, not read.
#define AFTER_MS		100

// A room's samples: even, so that a sound begins on a longword and is written by longwords.
#define ROOM_ALIGN		2

// ---------- Sound RAM ----------

// Two samples at a time: on the console a longword written there takes 33.80 cycles and a word 18.54 (docs/decisions.md,
// #117). The address is a longword's: a room starts at one, and only a sound's last slice has an odd number of samples.
static void
_copy(uint32_t address, const int16_t *samples, uint32_t count)
{
	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);
	const uint32_t *from = (const uint32_t *)(const void *)samples;

	for (uint32_t n = count / 2; n != 0; n--) {
		*to++ = *from++;
	}
	if ((count & 1) != 0) {
		*(volatile int16_t *)to = samples[count - 1];
	}
}

static void
_clear(uint32_t address, uint32_t count)
{
	if ((address & 2) != 0 && count != 0) {
		*(volatile uint16_t *)SOUND_RAM(address) = 0;
		address += 2;
		count--;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	for (uint32_t n = count / 2; n != 0; n--) {
		*to++ = 0;
	}
	if ((count & 1) != 0) {
		*(volatile uint16_t *)to = 0;
	}
}

// Where a sample of a channel is in sound RAM.
static uint32_t
_address(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound, uint32_t channel, uint32_t sample)
{
	const uint32_t room = (sound->samples + ROOM_ALIGN - 1) & ~(uint32_t)(ROOM_ALIGN - 1);

	return pool->address + (sound->at + channel * room + sample) * sizeof(int16_t);
}

// Leaves no old sound before the sample to.
static void
_quiet(codec_qoa_pool_t *pool, codec_qoa_pool_sound_t *sound, uint32_t to)
{
	if (to > sound->samples) {
		to = sound->samples;
	}
	if (sound->quiet < sound->written) {
		sound->quiet = sound->written;
	}
	if (to <= sound->quiet) {
		return;
	}
	for (uint32_t c = 0; c < sound->channels; c++) {
		_clear(_address(pool, sound, c, sound->quiet), to - sound->quiet);
	}
	pool->stats.cleared += sound->channels * (to - sound->quiet);
	sound->quiet = to;
}

// ---------- The time ----------

// The milliseconds since codec_qoa_pool_init().
static uint32_t
_now(codec_qoa_pool_t *pool)
{
	cpu_perf_stop(&pool->perf);
	pool->us += cpu_perf_us_get(&pool->perf);
	cpu_perf_clear(&pool->perf);
	cpu_perf_start(&pool->perf);

	pool->ms += pool->us / MS;
	pool->us %= MS;
	return pool->ms;
}

// The samples a slot plays a second at a pitch.
static uint32_t
_rate(int8_t oct, uint16_t fns)
{
	const uint32_t rate = SCSP_RATE * (FNS_ONE + (uint32_t)fns) / FNS_ONE;

	return (oct < 0) ? (rate >> -oct) : (rate << oct);
}

// The samples played in so many milliseconds.
static uint32_t
_samples_in(uint32_t rate, uint32_t ms)
{
	return rate / MS * ms + rate % MS * ms / MS;
}

// The sample a voice is at, or the sound's length once it has played it all: in a loop, all of it is there by then.
static uint32_t
_voice_at(const codec_qoa_pool_voice_t *voice, uint32_t now)
{
	const uint32_t left = voice->sound->samples - voice->from;
	const uint32_t passed = now - voice->since;

	// First without the product, which fits in 32 bits only for what is less than the sound.
	if (passed >= left * MS / voice->rate) {
		return voice->sound->samples;
	}
	return voice->from + voice->rate * passed / MS;
}

// ---------- The voices ----------

// The slot no longer plays it from until on: its room is kept until then.
static void
_voice_free(codec_qoa_pool_voice_t *voice, uint32_t until)
{
	if (voice->sound == NULL) {
		return;
	}
	voice->sound->voices--;
	if ((int32_t)(until - voice->sound->until) > 0) {
		voice->sound->until = until;
	}
	voice->sound = NULL;
}

// Frees the voices that ended, and those whose slot was given to a sound that isn't the pool's.
static void
_voices_look(codec_qoa_pool_t *pool, uint32_t now)
{
	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

		if (voice->sound == NULL) {
			continue;
		}
		if (voice->takes != __scsp_sound_takes((uint8_t)slot)) {
			_voice_free(voice, now + AFTER_MS);
		} else if (!voice->loop && now - voice->since >= AFTER_MS &&
		    _voice_at(voice, now - AFTER_MS) == voice->sound->samples) {
			_voice_free(voice, now);
		}
	}
}

// ---------- The decoding ----------

// Opens the sound's next frame when the one before is done. False when there is nothing more to decode.
static bool
_frame_open(codec_qoa_pool_sound_t *sound)
{
	if (sound->bad || sound->written >= sound->samples) {
		return false;
	}
	if (sound->qoa[0].samples != 0) {
		return true;
	}

	int32_t bytes = CODEC_QOA_ERROR;

	for (uint32_t c = 0; c < sound->channels; c++) {
		bytes = (sound->frame < sound->size) ? codec_qoa_frame_begin(&sound->qoa[c], sound->file + sound->frame,
		    sound->size - sound->frame, c) : CODEC_QOA_ERROR;
		if (bytes == CODEC_QOA_ERROR) {
			sound->bad = true;
			return false;
		}
	}
	sound->frame += (uint32_t)bytes;
	return true;
}

// Writes count samples of each channel after what is written, and no more than the sound has.
static void
_write(codec_qoa_pool_t *pool, codec_qoa_pool_sound_t *sound, const int16_t *samples, uint32_t apart, uint32_t count)
{
	if (count > sound->samples - sound->written) {
		count = sound->samples - sound->written;
	}
	for (uint32_t c = 0; c < sound->channels; c++) {
		_copy(_address(pool, sound, c, sound->written), &samples[c * apart], count);
	}
	sound->written += count;
	pool->stats.decoded += sound->channels * count;
}

// Decodes up to CHUNK_SLICES of each channel here, and writes them. The slices of all channels it decoded.
static uint32_t
_chunk(codec_qoa_pool_t *pool, codec_qoa_pool_sound_t *sound, uint32_t slices)
{
	int16_t samples[CHANNELS_MAX * CHUNK_SAMPLES] __aligned(4);
	uint32_t count = 0;

	if (!_frame_open(sound)) {
		return 0;
	}
	if (slices > CHUNK_SLICES) {
		slices = CHUNK_SLICES;
	}
	for (uint32_t c = 0; c < sound->channels; c++) {
		count = codec_qoa_slices_decode(&sound->qoa[c], &samples[c * CHUNK_SAMPLES], slices);
	}
	_write(pool, sound, samples, CHUNK_SAMPLES, count);
	return sound->channels * slices;
}

// Decodes here until so many samples of each channel are written, or all there are.
static void
_decode_to(codec_qoa_pool_t *pool, codec_qoa_pool_sound_t *sound, uint32_t samples)
{
	while (sound->written < samples && _chunk(pool, sound, CHUNK_SLICES) != 0) {
	}
}

// ---------- The job ----------

static void
_job(void *arg)
{
	codec_qoa_pool_work_t * const work = arg;

	for (uint32_t i = 0; i < work->count; i++) {
		codec_qoa_pool_part_t * const part = &work->parts[i];

		// The job system purges the work's own fields from this CPU's cache; the file's slices are for the job to purge
		// (cpu/job.h). The channels' are together, the first's first.
		cpu_cache_area_purge((void *)(uintptr_t)part->qoa[0].slice, part->slices * part->qoa[0].stride);
		for (uint32_t c = 0; c < part->channels; c++) {
			part->count = (uint16_t)codec_qoa_slices_decode(&part->qoa[c],
			    &work->samples[part->at + c * part->slices * CODEC_QOA_SLICE_SAMPLES], part->slices);
		}
	}
}

// Writes what the job decoded, once it's done, or when it's waited for. False while it's out.
static bool
_job_collect(codec_qoa_pool_t *pool, bool wait)
{
	codec_qoa_pool_work_t * const work = pool->config.work;

	if (pool->job == CPU_JOB_NONE) {
		return true;
	}
	if (wait) {
		cpu_jobs_job_wait(pool->job);
	} else if (!cpu_jobs_done(pool->job)) {
		return false;
	}
	pool->job = CPU_JOB_NONE;

	for (uint32_t i = 0; i < work->count; i++) {
		const codec_qoa_pool_part_t * const part = &work->parts[i];

		for (uint32_t c = 0; c < part->channels; c++) {
			part->sound->qoa[c] = part->qoa[c];
		}
		_write(pool, part->sound, &work->samples[part->at], part->slices * CODEC_QOA_SLICE_SAMPLES, part->count);
	}
	return true;
}

// Whether the job that is out has the sound: its state here is behind until the job is brought back.
static bool
_in_job(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound)
{
	for (uint32_t i = 0; pool->job != CPU_JOB_NONE && i < pool->config.work->count; i++) {
		if (pool->config.work->parts[i].sound == sound) {
			return true;
		}
	}
	return false;
}

// ---------- What is decoded next ----------

// A sound that plays and isn't whole, and the milliseconds from the first of its slots to what is still to be written.
typedef struct need {
	codec_qoa_pool_sound_t *sound;
	int32_t left;
	uint32_t rate;
} need_t;

// The sounds that need decoding, those with the least time left first, up to CODEC_QOA_POOL_PARTS. Each gets its silence
// here too.
static uint32_t
_needs(codec_qoa_pool_t *pool, need_t *needs, uint32_t now)
{
	uint32_t count = 0;
	bool late = false;

	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		const codec_qoa_pool_voice_t * const voice = &pool->voices[slot];
		codec_qoa_pool_sound_t * const sound = voice->sound;

		if (sound == NULL || sound->written == sound->samples) {
			continue;
		}

		const uint32_t at = _voice_at(voice, now);

		_quiet(pool, sound, sound->bad ? sound->samples : at + _samples_in(voice->rate, pool->config.hold_ms));
		if (sound->bad) {
			continue;
		}
		late = late || at > sound->written;

		const need_t need = {
			.sound = sound,
			.left = ((int32_t)sound->written - (int32_t)at) * MS / (int32_t)voice->rate,
			.rate = voice->rate
		};
		uint32_t i = 0;

		// A sound that several slots play counts by the one that is nearest its end.
		while (i < count && needs[i].sound != sound) {
			i++;
		}
		if (i == count) {
			if (count < CODEC_QOA_POOL_PARTS) {
				count++;
			} else if (needs[--i].left <= need.left) {
				continue;
			}
		} else if (needs[i].left <= need.left) {
			continue;
		}
		for (; i > 0 && needs[i - 1].left > need.left; i--) {
			needs[i] = needs[i - 1];
		}
		needs[i] = need;
	}
	if (late) {
		pool->stats.late++;
	}
	return count;
}

// The update's slices decoded here, a chunk at a time for whoever has the least time left.
static void
_decode_here(codec_qoa_pool_t *pool, need_t *needs, uint32_t count)
{
	uint32_t slices = pool->config.slices;

	while (count != 0) {
		need_t * const need = &needs[0];
		const uint32_t before = need->sound->written;

		if (slices < need->sound->channels) {
			return;
		}

		const uint32_t done = _chunk(pool, need->sound, slices / need->sound->channels);

		slices -= done;
		need->left += (int32_t)((need->sound->written - before) * MS / need->rate);

		if (done == 0 || need->sound->written == need->sound->samples) {
			count--;
			for (uint32_t i = 0; i < count; i++) {
				needs[i] = needs[i + 1];
			}
			continue;
		}
		// It goes back to its place among the rest.
		for (uint32_t i = 0; i + 1 < count && needs[i].left > needs[i + 1].left; i++) {
			const need_t next = needs[i + 1];

			needs[i + 1] = needs[i];
			needs[i] = next;
		}
	}
}

// The update's slices given out in a job, shared among the sounds: what one doesn't need goes to those after it.
static void
_decode_job(codec_qoa_pool_t *pool, const need_t *needs, uint32_t count)
{
	codec_qoa_pool_work_t * const work = pool->config.work;
	uint32_t slices = pool->config.slices;
	uint32_t at = 0;

	work->count = 0;
	for (uint32_t i = 0; i < count; i++) {
		codec_qoa_pool_sound_t * const sound = needs[i].sound;

		if (!_frame_open(sound)) {
			continue;
		}

		const uint32_t frame = (sound->qoa[0].samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
		// Rounded up, so that the first ones get theirs when there are fewer slices than sounds.
		const uint32_t share = (slices / sound->channels + count - i - 1) / (count - i);
		const uint32_t some = (share < frame) ? share : frame;

		if (some == 0) {
			continue;
		}

		codec_qoa_pool_part_t * const part = &work->parts[work->count++];

		for (uint32_t c = 0; c < sound->channels; c++) {
			part->qoa[c] = sound->qoa[c];
		}
		part->sound = sound;
		part->channels = sound->channels;
		part->at = at;
		part->slices = (uint16_t)some;
		part->count = 0;
		at += sound->channels * some * CODEC_QOA_SLICE_SAMPLES;
		slices -= sound->channels * some;
	}
	if (work->count == 0) {
		return;
	}

	const cpu_job_t job = {
		.run = _job,
		.arg = work,
		.arg_size = offsetof(codec_qoa_pool_work_t, samples),
		.out = work,
		.out_size = offsetof(codec_qoa_pool_work_t, samples) + at * sizeof(int16_t),
		.where = pool->config.workers
	};

	// With no place among the jobs nothing was taken: the next update asks again.
	pool->job = cpu_jobs_post(&job);
}

// ---------- The room ----------

// Whether a sound's room can't be given out: it plays, it may still, or a job reads its state.
static bool
_in_use(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound, uint32_t now)
{
	return sound->voices != 0 || (int32_t)(sound->until - now) > 0 || _in_job(pool, sound);
}

static uint32_t
_room(const codec_qoa_pool_sound_t *sound)
{
	return sound->channels * ((sound->samples + ROOM_ALIGN - 1) & ~(uint32_t)(ROOM_ALIGN - 1));
}

// A place in the table and room for so many samples, over sounds that aren't in use, or NULL. The room is looked for from
// where the last one ended, so the sounds that make way are the ones that came first.
static codec_qoa_pool_sound_t *
_take(codec_qoa_pool_t *pool, uint32_t room, uint32_t now)
{
	codec_qoa_pool_sound_t * const sounds = pool->config.sounds;
	const uint32_t sounds_max = pool->config.sounds_max;
	uint32_t at = pool->next;
	uint32_t turns = 0;

	for (uint32_t i = 0; i < sounds_max;) {
		if (at + room > pool->config.samples) {
			// Past the end twice, all of it was looked at.
			if (++turns == 2) {
				return NULL;
			}
			at = 0;
			i = 0;
			continue;
		}

		const codec_qoa_pool_sound_t * const other = &sounds[i++];

		if (other->file != NULL && other->at < at + room && at < other->at + _room(other) &&
		    _in_use(pool, other, now)) {
			at = other->at + _room(other);
			i = 0;
		}
	}

	codec_qoa_pool_sound_t *place = NULL;
	codec_qoa_pool_sound_t *idle = NULL;

	// What it covers goes. With all of the table taken, so does the sound that is next in the pool's circle.
	for (uint32_t i = 0; i < sounds_max; i++) {
		codec_qoa_pool_sound_t * const other = &sounds[i];

		if (other->file == NULL || (other->at < at + room && at < other->at + _room(other))) {
			place = other;
		} else if (!_in_use(pool, other, now) && (idle == NULL ||
		    (other->at + pool->config.samples - at) % pool->config.samples <
		    (idle->at + pool->config.samples - at) % pool->config.samples)) {
			idle = other;
		}
	}
	if (place == NULL) {
		place = idle;
	}
	if (place == NULL) {
		return NULL;
	}
	for (uint32_t i = 0; i < sounds_max; i++) {
		if (sounds[i].file != NULL && sounds[i].at < at + room && at < sounds[i].at + _room(&sounds[i])) {
			sounds[i].file = NULL;
		}
	}
	pool->next = at + room;
	place->at = at;
	return place;
}

static codec_qoa_pool_sound_t *
_find(const codec_qoa_pool_t *pool, const void *file, uint32_t size)
{
	for (uint32_t i = 0; i < pool->config.sounds_max; i++) {
		codec_qoa_pool_sound_t * const sound = &pool->config.sounds[i];

		if (sound->file == file && sound->size == size) {
			return sound;
		}
	}
	return NULL;
}

// The play's sound, in the pool from before or put there now with nothing decoded.
static int32_t
_sound_get(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *play, codec_qoa_pool_sound_t **out, uint32_t now)
{
	codec_qoa_info_t info;

	if (play->file == NULL || ((uintptr_t)play->file % CODEC_QOA_ALIGN) != 0 ||
	    play->size == 0) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	codec_qoa_pool_sound_t *sound = _find(pool, play->file, play->size);

	if (sound != NULL) {
		*out = sound;
		return CODEC_QOA_POOL_OK;
	}

	const int32_t frame = codec_qoa_info_get(play->file, play->size, &info);

	if (frame == CODEC_QOA_ERROR || info.channels < 1 || info.channels > CHANNELS_MAX || info.samples == 0) {
		return CODEC_QOA_POOL_ERROR_FORMAT;
	}

	const uint32_t room = info.channels * ((info.samples + ROOM_ALIGN - 1) & ~(uint32_t)(ROOM_ALIGN - 1));

	if (info.samples > SCSP_SOUND_SAMPLES_MAX || room > pool->config.samples) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	sound = _take(pool, room, now);
	if (sound == NULL) {
		pool->stats.no_room++;
		return CODEC_QOA_POOL_ERROR_NO_ROOM;
	}

	sound->file = play->file;
	sound->size = play->size;
	sound->samples = info.samples;
	sound->written = 0;
	sound->quiet = 0;
	sound->frame = (uint32_t)frame;
	sound->until = now;
	sound->voices = 0;
	sound->channels = (uint8_t)info.channels;
	sound->bad = false;
	sound->qoa[0].samples = 0;
	*out = sound;

	if (!_frame_open(sound)) {
		sound->file = NULL;
		return CODEC_QOA_POOL_ERROR_FORMAT;
	}
	return CODEC_QOA_POOL_OK;
}

// ---------- The calls ----------

static bool
_ready(const codec_qoa_pool_t *pool)
{
	return pool != NULL && pool->address != 0 && pool->starts == __scsp_sound_starts();
}

int32_t
codec_qoa_pool_init(codec_qoa_pool_t *pool)
{
	if (pool == NULL) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	const codec_qoa_pool_config_t * const config = &pool->config;
	const bool jobs = (config->workers != CPU_JOB_MASTER);

	if (config->samples == 0 || config->samples > SCSP_SOUND_RAM_SIZE / sizeof(int16_t) || config->sounds == NULL ||
	    config->sounds_max == 0 || config->slices < CHANNELS_MAX || config->workers == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0 || (jobs && config->work == NULL)) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	if (!scsp_sound_loaded()) {
		return CODEC_QOA_POOL_ERROR_SOUND;
	}
	// A job of before still writes its samples to work.
	if (pool->address != 0 && pool->job != CPU_JOB_NONE) {
		cpu_jobs_job_wait(pool->job);
	}

	if (!_ready(pool)) {
		pool->address = __scsp_sound_take((config->samples * sizeof(int16_t) + 3) & ~(uint32_t)3);
		pool->starts = __scsp_sound_starts();
		if (pool->address == 0) {
			return CODEC_QOA_POOL_ERROR_NO_ROOM;
		}
	}

	if (jobs && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	if (!cpu_perf_counting()) {
		cpu_perf_init();
	}
	for (uint32_t i = 0; i < config->sounds_max; i++) {
		config->sounds[i].file = NULL;
	}
	for (uint32_t i = 0; i < SCSP_SLOT_COUNT; i++) {
		pool->voices[i].sound = NULL;
	}
	pool->stats = (codec_qoa_pool_stats_t) { 0 };
	pool->next = 0;
	pool->ms = 0;
	pool->us = 0;
	pool->job = CPU_JOB_NONE;
	cpu_perf_clear(&pool->perf);
	cpu_perf_start(&pool->perf);
	return CODEC_QOA_POOL_OK;
}

void
codec_qoa_pool_pitch_get(uint32_t rate, scsp_sound_play_t *play)
{
	__qoa_feed_pitch(rate, play);
}

int32_t
codec_qoa_pool_play_together(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *plays, uint32_t count)
{
	codec_qoa_pool_sound_t *sounds[SCSP_SOUND_TOGETHER_MAX];
	scsp_sound_sample_t samples[SCSP_SOUND_TOGETHER_MAX];
	scsp_sound_part_t parts[SCSP_SOUND_TOGETHER_MAX];
	bool whole[SCSP_SOUND_TOGETHER_MAX];
	uint32_t slots = 0;
	uint32_t held = 0;
	int32_t result = CODEC_QOA_POOL_OK;

	if (!_ready(pool)) {
		return CODEC_QOA_POOL_ERROR_SOUND;
	}
	if (plays == NULL || count == 0 || count > SCSP_SOUND_TOGETHER_MAX) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	for (uint32_t i = 0; i < count; i++) {
		if (plays[i].play.oct < OCT_MIN || plays[i].play.oct > OCT_MAX || plays[i].play.fns >= FNS_ONE) {
			return CODEC_QOA_POOL_ERROR_ARGUMENT;
		}
	}

	uint32_t now = _now(pool);

	(void)_job_collect(pool, false);
	_voices_look(pool, now);

	// Each sound's place first. The ones that have theirs are held, so the next one's room isn't theirs.
	for (; held < count; held++) {
		codec_qoa_pool_sound_t *sound;

		result = _sound_get(pool, &plays[held], &sound, now);
		if (result != CODEC_QOA_POOL_OK) {
			break;
		}
		sounds[held] = sound;
		sound->voices++;
		whole[held] = (sound->written == sound->samples);

		for (uint32_t c = 0; c < sound->channels; c++) {
			if (slots == SCSP_SOUND_TOGETHER_MAX || plays[held].slot + c >= SCSP_SLOT_COUNT) {
				result = CODEC_QOA_POOL_ERROR_ARGUMENT;
				break;
			}
			samples[slots] = (scsp_sound_sample_t) {
				.address = _address(pool, sound, c, 0),
				.length = sound->samples
			};
			parts[slots].slot = (uint8_t)(plays[held].slot + c);
			parts[slots].sample = &samples[slots];
			parts[slots].play = plays[held].play;
			if (sound->channels == CHANNELS_MAX) {
				parts[slots].play.pan = (c == 0) ? SCSP_SOUND_FEED_PAN_LEFT : SCSP_SOUND_FEED_PAN_RIGHT;
			}
			slots++;
		}
		if (result != CODEC_QOA_POOL_OK) {
			held++;
			break;
		}
	}

	if (result == CODEC_QOA_POOL_OK) {
		for (uint32_t i = 0; i < count; i++) {
			if (!whole[i] && sounds[i]->written < CHUNK_SAMPLES * count) {
				if (_in_job(pool, sounds[i])) {
					(void)_job_collect(pool, true);
				}
				_decode_to(pool, sounds[i], CHUNK_SAMPLES * count);
			}
		}

		const int32_t error = (slots == 1) ? scsp_sound_play(parts[0].slot, parts[0].sample, &parts[0].play) :
		    scsp_sound_play_together(parts, slots);

		if (error != SCSP_SOUND_OK) {
			result = (error == SCSP_SOUND_ERROR_ARGUMENT) ? CODEC_QOA_POOL_ERROR_ARGUMENT : CODEC_QOA_POOL_ERROR_SOUND;
		}
	}
	for (uint32_t i = 0; i < held; i++) {
		sounds[i]->voices--;
	}
	if (result != CODEC_QOA_POOL_OK) {
		return result;
	}

	now = _now(pool);
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t slot = plays[i].slot;
		codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

		_voice_free(voice, now + AFTER_MS);
		if (sounds[i]->channels == CHANNELS_MAX) {
			_voice_free(&pool->voices[slot + 1], now + AFTER_MS);
		}
		sounds[i]->voices++;
		*voice = (codec_qoa_pool_voice_t) {
			.sound = sounds[i],
			.rate = _rate(plays[i].play.oct, plays[i].play.fns),
			.since = now,
			.takes = __scsp_sound_takes(slot),
			.loop = plays[i].play.loop
		};
		pool->stats.plays++;
		if (whole[i]) {
			pool->stats.again++;
		}
	}

	// The slots play: what they have grows for all of them in turn, up to start_ms, and then the silence after it.
	for (bool more = true; more;) {
		more = false;
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t start = _samples_in(pool->voices[plays[i].slot].rate, pool->config.start_ms);

			if (sounds[i]->written < start && !sounds[i]->bad && sounds[i]->written < sounds[i]->samples) {
				if (_in_job(pool, sounds[i])) {
					(void)_job_collect(pool, true);
				}
				more = (_chunk(pool, sounds[i], CHUNK_SLICES) != 0) || more;
			}
		}
	}
	for (uint32_t i = 0; i < count; i++) {
		if (sounds[i]->written < sounds[i]->samples) {
			_quiet(pool, sounds[i], sounds[i]->bad ? sounds[i]->samples :
			    _samples_in(pool->voices[plays[i].slot].rate, pool->config.hold_ms));
		}
	}
	return CODEC_QOA_POOL_OK;
}

int32_t
codec_qoa_pool_play(codec_qoa_pool_t *pool, uint8_t slot, const void *file, uint32_t size,
    const scsp_sound_play_t *play)
{
	if (play == NULL) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	const codec_qoa_pool_play_t one = { .slot = slot, .file = file, .size = size, .play = *play };

	return codec_qoa_pool_play_together(pool, &one, 1);
}

void
codec_qoa_pool_update(codec_qoa_pool_t *pool)
{
	need_t needs[CODEC_QOA_POOL_PARTS];

	if (!_ready(pool)) {
		return;
	}

	const bool collected = _job_collect(pool, false);
	const uint32_t now = _now(pool);

	_voices_look(pool, now);

	const uint32_t count = _needs(pool, needs, now);

	if (!collected || count == 0) {
		return;
	}
	if (pool->config.workers == CPU_JOB_MASTER) {
		_decode_here(pool, needs, count);
	} else {
		_decode_job(pool, needs, count);
	}
}

int32_t
codec_qoa_pool_stop(codec_qoa_pool_t *pool, uint8_t slot)
{
	if (pool == NULL || slot >= SCSP_SLOT_COUNT) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	if (!codec_qoa_pool_playing(pool, slot)) {
		return CODEC_QOA_POOL_OK;
	}

	const uint32_t channels = pool->voices[slot].sound->channels;

	// The second first: refused after the first, the sound would go on with one side.
	for (uint32_t c = channels; c-- > 0;) {
		if (scsp_sound_stop((uint8_t)(slot + c)) != SCSP_SOUND_OK) {
			return CODEC_QOA_POOL_ERROR_SOUND;
		}
	}
	_voice_free(&pool->voices[slot], pool->ms + AFTER_MS);
	return CODEC_QOA_POOL_OK;
}

int32_t
codec_qoa_pool_pitch_set(codec_qoa_pool_t *pool, uint8_t slot, int8_t oct, uint16_t fns)
{
	if (pool == NULL || slot >= SCSP_SLOT_COUNT || oct < OCT_MIN || oct > OCT_MAX || fns >= FNS_ONE) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	if (!codec_qoa_pool_playing(pool, slot)) {
		return CODEC_QOA_POOL_OK;
	}

	codec_qoa_pool_voice_t * const voice = &pool->voices[slot];
	const scsp_sound_change_t changes[CHANNELS_MAX] = {
		{ .slot = slot, .pitch = true, .oct = oct, .fns = fns },
		{ .slot = (uint8_t)(slot + 1), .pitch = true, .oct = oct, .fns = fns }
	};

	if (scsp_sound_changes_set(changes, voice->sound->channels) != SCSP_SOUND_OK) {
		return CODEC_QOA_POOL_ERROR_SOUND;
	}
	voice->from = _voice_at(voice, pool->ms);
	voice->since = pool->ms;
	voice->rate = _rate(oct, fns);
	return CODEC_QOA_POOL_OK;
}

bool
codec_qoa_pool_playing(codec_qoa_pool_t *pool, uint8_t slot)
{
	if (!_ready(pool) || slot >= SCSP_SLOT_COUNT) {
		return false;
	}
	_voices_look(pool, _now(pool));
	return pool->voices[slot].sound != NULL;
}

int32_t
codec_qoa_pool_forget(codec_qoa_pool_t *pool, const void *file)
{
	if (!_ready(pool)) {
		return CODEC_QOA_POOL_OK;
	}
	// What a job reads isn't the pool's to give back until it's done.
	(void)_job_collect(pool, true);

	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		const codec_qoa_pool_sound_t * const sound = pool->voices[slot].sound;

		if (sound != NULL && (file == NULL || sound->file == file)) {
			const int32_t result = codec_qoa_pool_stop(pool, (uint8_t)slot);

			if (result != CODEC_QOA_POOL_OK) {
				return result;
			}
		}
	}
	for (uint32_t i = 0; i < pool->config.sounds_max; i++) {
		codec_qoa_pool_sound_t * const sound = &pool->config.sounds[i];

		// The room stays taken until its slots are quiet, under a name no file has.
		if (sound->file != NULL && (file == NULL || sound->file == file)) {
			sound->size = 0;
		}
	}
	return CODEC_QOA_POOL_OK;
}
