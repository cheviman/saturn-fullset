/**
 *    Name:         qoa_pool.c
 *    Description:  Sound effects kept in memory as QOA, decoded into a pool of sound RAM as they play: see qoa_pool.h.
 *    Version:      0.5.2
 *    Created:      27-12-2026
 *    Modified:     29-12-2026 (0.5.2: codec_qoa_pool_replace() waits for a job while the release runs, #1212);
 *                  29-12-2026 (0.5.1: a sound of two channels that loses a slot gives up the other, #1194);
 *                  29-12-2026 (0.5.0: a play that takes the place of a slot's sound, #1175);
 *                  29-12-2026 (0.4.0: sounds kept as samples, #1169);
 *                  29-12-2026 (0.3.0: the sounds kept in 8 bits, half the sound RAM, #1160);
 *                  29-12-2026 (0.2.0: a play from a sample on, and the beginning left to the job, #1148);
 *                  27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/frt.h>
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

// What the room of a sound is kept after its last sample, or after the call that stops it or plays over it, when the call
// only queues: the driver takes a command in some 0.2 ms (sdk/tests/qoa_pool.py), later with others before it, and the
// time here is worked out, not read. It is far more than the key off needs (RELEASE_US).
#define AFTER_MS		100

// How long a slot goes on reading once the driver has keyed it off, which codec_qoa_pool_replace() waits for in place of
// AFTER_MS. The driver gives its slots the fastest release, RR 1FH (driver.c's slot_start(); ST-077-R2 p. 41): on the
// console the attenuation moves a step each quarter of a sample at that rate (docs/decisions.md, #202), so its 1,024
// steps are 256 samples of the SCSP's 44,100 Hz, 5.8 ms. It is that at any pitch: the driver leaves KRS 0, which adds
// nothing below OCT 0 and only quickens above it. From 3FFH on the slot accesses no memory (ST-077-R2 p. 20). The rest up
// to 6 ms is the sample that takes the KYONEX. //? No console run has watched a slot's memory accesses end: the figure
// is the envelope's.
#define RELEASE_US		6000

// A channel's room is a multiple of these bytes, so that a sound begins on a longword and is written by longwords.
#define ROOM_ALIGN_BYTES	4

// A 16-bit sample's high byte is the 8-bit one: what is below it is dropped.
#define PCM8B_SHIFT		8

// The bytes of the widest sample of two channels: what an update has to be able to copy to get anywhere.
#define COPY_BYTES_MIN		(CHANNELS_MAX * sizeof(int16_t))

// ---------- Sounds kept as samples ----------

// What the pool does with them, reached through the sound's codec_qoa_pool_samples_t, so that a program that has none
// links none of it. They are near the end of the file.
struct need;

struct __codec_qoa_pool_ops {
	int32_t (*info)(const codec_qoa_pool_samples_t *source, bool pcm8b, codec_qoa_info_t *info);
	uint32_t (*chunk)(uint32_t base, codec_qoa_pool_sound_t *sound, uint32_t samples, uint32_t *copied);
	uint32_t (*update)(codec_qoa_pool_t *pool, struct need *needs, uint32_t count);
};

// The descriptor of a sound that is samples: one whose frame is 0, which no QOA sound's is.
static inline const codec_qoa_pool_samples_t *
_source(const codec_qoa_pool_sound_t *sound)
{
	return (const codec_qoa_pool_samples_t *)(const void *)sound->file;
}

// ---------- The sizes ----------

// The bytes of so many samples in sound RAM. A choice between the two and not a shift by the width: the SH-2 shifts by a
// count it doesn't know with a call.
static inline uint32_t
_bytes(uint32_t samples, bool pcm8b)
{
	return pcm8b ? samples : samples * (uint32_t)sizeof(int16_t);
}

// The samples of room a channel of so many takes.
static inline uint32_t
_room_samples(uint32_t samples, bool pcm8b)
{
	const uint32_t align = pcm8b ? ROOM_ALIGN_BYTES : ROOM_ALIGN_BYTES / sizeof(int16_t);

	return (samples + align - 1) & ~(align - 1);
}

// The samples of a channel as bytes, in the memory they are in, 4-byte aligned: each one's high byte, the first of the
// two on the big-endian SH-2. Four at a time, a longword written for two read: a byte at a time, each a write to work
// RAM, costs a fifth more of a job's time. No byte is written over a sample that is still to be read. This and the two
// calls below that write bytes to sound RAM stay out of line: inlined, they grow the code a 16-bit pool runs.
static __noinline void
_narrow(int16_t *samples, uint32_t count)
{
	typedef uint32_t __attribute__((__may_alias__)) longword_t;

	const longword_t *from = (const longword_t *)(const void *)samples;
	longword_t *to = (longword_t *)(void *)samples;

	for (uint32_t n = count / 4; n != 0; n--, from += 2) {
		const uint32_t first = from[0];
		const uint32_t second = from[1];

		*to++ = (first & 0xFF000000UL) | ((first << PCM8B_SHIFT) & 0x00FF0000UL) |
		    ((second >> 16) & 0x0000FF00UL) | ((second >> PCM8B_SHIFT) & 0x000000FFUL);
	}

	int8_t * const bytes = (int8_t *)samples;

	for (uint32_t i = count & ~(uint32_t)3; i < count; i++) {
		bytes[i] = (int8_t)(samples[i] >> PCM8B_SHIFT);
	}
}

// ---------- Sound RAM ----------

// The SH-2 writes sound RAM by words and longwords only, never by bytes (ST-077-R2 3.1, caution (1), p. 19): a piece of
// 8-bit samples that begins or ends inside a word writes it whole.

// count bytes from a byte address. What is before the first in its word stays, read from sound RAM; what is after the
// last isn't written yet, and becomes silence.
static __noinline void
_copy8(uint32_t address, const uint8_t *samples, uint32_t count)
{
	if ((address & 1) != 0 && count != 0) {
		volatile uint16_t * const word = (volatile uint16_t *)SOUND_RAM(address - 1);

		*word = (uint16_t)((*word & 0xFF00) | *samples++);
		address++;
		count--;
	}
	if ((address & 2) != 0 && count >= 2) {
		*(volatile uint16_t *)SOUND_RAM(address) = (uint16_t)((samples[0] << 8) | samples[1]);
		samples += 2;
		address += 2;
		count -= 2;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	if (((uintptr_t)samples & 3) == 0) {
		const uint32_t *from = (const uint32_t *)(const void *)samples;

		for (uint32_t n = count / 4; n != 0; n--) {
			*to++ = *from++;
		}
		samples = (const uint8_t *)from;
	} else {
		for (uint32_t n = count / 4; n != 0; n--, samples += 4) {
			*to++ = ((uint32_t)samples[0] << 24) | ((uint32_t)samples[1] << 16) | ((uint32_t)samples[2] << 8) |
			    samples[3];
		}
	}

	volatile uint16_t *word = (volatile uint16_t *)to;

	if ((count & 2) != 0) {
		*word++ = (uint16_t)((samples[0] << 8) | samples[1]);
		samples += 2;
	}
	if ((count & 1) != 0) {
		*word = (uint16_t)(samples[0] << 8);
	}
}

// count bytes of silence from a byte address: what is before them in the first word stays, and past them nothing is
// written yet.
static __noinline void
_clear8(uint32_t address, uint32_t count)
{
	if ((address & 1) != 0 && count != 0) {
		*(volatile uint16_t *)SOUND_RAM(address - 1) &= 0xFF00;
		address++;
		count--;
	}
	if ((address & 2) != 0 && count >= 2) {
		*(volatile uint16_t *)SOUND_RAM(address) = 0;
		address += 2;
		count -= 2;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	for (uint32_t n = count / 4; n != 0; n--) {
		*to++ = 0;
	}

	volatile uint16_t *word = (volatile uint16_t *)to;

	if ((count & 2) != 0) {
		*word++ = 0;
	}
	if ((count & 1) != 0) {
		*word = 0;
	}
}

// Two samples at a time: on the console a longword written there takes 33.80 cycles and a word 18.54 (docs/decisions.md,
// #117). The address is a longword's for a room's start and after whole slices; after a turned loop's join, or a from's
// dropped samples, neither it nor the samples need be, and the SH-2 reads and writes a longword only at one.
static void
_copy(uint32_t address, const int16_t *samples, uint32_t count)
{
	if ((address & 2) != 0 && count != 0) {
		*(volatile int16_t *)SOUND_RAM(address) = *samples++;
		address += 2;
		count--;
	}

	volatile uint32_t *to = (volatile uint32_t *)SOUND_RAM(address);

	if (((uintptr_t)samples & 2) == 0) {
		const uint32_t *from = (const uint32_t *)(const void *)samples;

		for (uint32_t n = count / 2; n != 0; n--) {
			*to++ = *from++;
		}
	} else {
		const uint16_t *from = (const uint16_t *)samples;

		for (uint32_t n = count / 2; n != 0; n--, from += 2) {
			*to++ = ((uint32_t)from[0] << 16) | from[1];
		}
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

// Where a sample of a channel is in sound RAM, in a pool that starts at base.
static uint32_t
_address(uint32_t base, const codec_qoa_pool_sound_t *sound, uint32_t channel, uint32_t sample)
{
	const uint32_t room = _room_samples(sound->samples, sound->pcm8b);

	return base + _bytes(sound->at + channel * room + sample, sound->pcm8b);
}

// Leaves no old sound before the sample to.
static void
_quiet(uint32_t base, codec_qoa_pool_sound_t *sound, uint32_t to, uint32_t *cleared)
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
	if (sound->pcm8b) {
		for (uint32_t c = 0; c < sound->channels; c++) {
			_clear8(_address(base, sound, c, sound->quiet), to - sound->quiet);
		}
	} else {
		for (uint32_t c = 0; c < sound->channels; c++) {
			_clear(_address(base, sound, c, sound->quiet), to - sound->quiet);
		}
	}
	*cleared += sound->channels * (to - sound->quiet);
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

// _voice_free() for a voice whose slots, all of them, the call has queued a key off or a new play for: its room is held
// only for the driver to take that, which codec_qoa_pool_replace() can wait for.
static void
_voice_over(codec_qoa_pool_voice_t *voice, uint32_t now)
{
	codec_qoa_pool_sound_t * const sound = voice->sound;

	if (sound == NULL) {
		return;
	}
	if ((int32_t)(now + AFTER_MS - sound->released) > 0) {
		sound->released = now + AFTER_MS;
	}
	_voice_free(voice, now);
}

// A key off that has to be queued: with the queue full, it waits for the driver to take what is there.
static void
_key_off(uint32_t slot)
{
	while (scsp_sound_stop((uint8_t)slot) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
}

// Frees the voices that ended, and those whose slot was given to a sound that isn't the pool's. A sound of two channels
// that was given one slot only stops on the other too (#1194): its room is given out, and a slot left alone would go on
// reading it.
static void
_voices_look(codec_qoa_pool_t *pool, uint32_t now)
{
	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

		if (voice->sound == NULL) {
			continue;
		}

		const bool stereo = (voice->sound->channels == CHANNELS_MAX);
		const bool first = (voice->takes != __scsp_sound_takes((uint8_t)slot));
		const bool second = stereo && voice->second != __scsp_sound_takes((uint8_t)(slot + 1));

		if (first || second) {
			// One that waits was never started.
			if (stereo && !voice->waiting && first != second) {
				_key_off(first ? slot + 1 : slot);
			}
			_voice_free(voice, now + AFTER_MS);
		} else if (!voice->waiting && !voice->loop && now - voice->since >= AFTER_MS &&
		    _voice_at(voice, now - AFTER_MS) == voice->sound->samples) {
			_voice_free(voice, now);
		}
	}
}

// ---------- The decoding ----------

// The file's sample the decoding goes on from: the frame that has it, and what of that frame comes before it (every
// frame but the last is CODEC_QOA_FRAME_SAMPLES, the format's specification).
static void
_seek(codec_qoa_pool_sound_t *sound, uint32_t sample)
{
	sound->frame = CODEC_QOA_FILE_HEADER_SIZE +
	    sample / CODEC_QOA_FRAME_SAMPLES * CODEC_QOA_FRAME_SIZE((uint32_t)sound->channels);
	sound->skip = sample % CODEC_QOA_FRAME_SAMPLES;
	sound->qoa[0].samples = 0;
}

// Opens the sound's next frame when the one before is done. False when there is nothing more to decode. A job purges
// what it is going to read from its CPU's cache (cpu/job.h).
static bool
_frame_open(codec_qoa_pool_sound_t *sound, bool purge)
{
	if (sound->bad || sound->written >= sound->samples) {
		return false;
	}
	if (sound->qoa[0].samples != 0) {
		return true;
	}

	int32_t bytes = CODEC_QOA_ERROR;

	if (purge && sound->frame < sound->size) {
		const uint32_t frame = CODEC_QOA_FRAME_SIZE((uint32_t)sound->channels);
		const uint32_t left = sound->size - sound->frame;

		cpu_cache_area_purge((void *)(uintptr_t)(sound->file + sound->frame), (frame < left) ? frame : left);
	}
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

// Writes what was decoded after what is written: not the samples a from leaves out, and no more than the part of the
// file the room is at has. At a turned loop's join the decoding goes back to the loop's start. The channels are apart
// samples of 16 bits from each other; in an 8-bit pool each one's bytes are where its 16-bit samples began (_narrow()).
static void
_write(uint32_t base, codec_qoa_pool_sound_t *sound, const int16_t *samples, uint32_t apart, uint32_t count,
    uint32_t *decoded)
{
	const uint32_t dropped = (count < sound->skip) ? count : sound->skip;
	const uint32_t end = (sound->written < sound->turn) ? sound->turn : sound->samples;

	sound->skip -= dropped;
	count -= dropped;
	if (count > end - sound->written) {
		count = end - sound->written;
	}
	if (count == 0) {
		return;
	}
	if (sound->pcm8b) {
		for (uint32_t c = 0; c < sound->channels; c++) {
			_copy8(_address(base, sound, c, sound->written), (const uint8_t *)&samples[c * apart] + dropped, count);
		}
	} else {
		for (uint32_t c = 0; c < sound->channels; c++) {
			_copy(_address(base, sound, c, sound->written), &samples[c * apart + dropped], count);
		}
	}
	sound->written += count;
	*decoded += sound->channels * count;
	if (sound->written == sound->turn && sound->turn < sound->samples) {
		_seek(sound, sound->back);
	}
}

// Decodes up to CHUNK_SLICES of each channel on this CPU, and writes them: or, while a from has whole slices to drop,
// decodes those. The slices of all channels it decoded.
static uint32_t
_chunk(uint32_t base, codec_qoa_pool_sound_t *sound, uint32_t slices, uint32_t *decoded, bool purge)
{
	int16_t samples[CHANNELS_MAX * CHUNK_SAMPLES] __aligned(4);
	uint32_t count = 0;

	if (slices > CHUNK_SLICES) {
		slices = CHUNK_SLICES;
	}
	if (sound->frame == 0) {
		return (_source(sound)->ops->chunk(base, sound, slices * CODEC_QOA_SLICE_SAMPLES, decoded) != 0) ?
		    sound->channels : 0;
	}
	if (!_frame_open(sound, purge)) {
		return 0;
	}

	const uint32_t drop = sound->skip / CODEC_QOA_SLICE_SAMPLES;

	if (drop != 0 && slices > drop) {
		slices = drop;
	}
	for (uint32_t c = 0; c < sound->channels; c++) {
		count = codec_qoa_slices_decode(&sound->qoa[c], &samples[c * CHUNK_SAMPLES], slices);
	}
	// Not what a from drops whole.
	if (sound->pcm8b && count > sound->skip) {
		for (uint32_t c = 0; c < sound->channels; c++) {
			_narrow(&samples[c * CHUNK_SAMPLES], count);
		}
	}
	_write(base, sound, samples, CHUNK_SAMPLES, count, decoded);
	return sound->channels * slices;
}

// Decodes here until so many samples of the room are written, or all there are.
static void
_decode_to(codec_qoa_pool_t *pool, codec_qoa_pool_sound_t *sound, uint32_t samples)
{
	while (sound->written < samples &&
	    _chunk(pool->address, sound, CHUNK_SLICES, &pool->stats.decoded, false) != 0) {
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
		cpu_cache_area_purge((void *)(uintptr_t)part->qoa[0].slice,
		    (part->drop + part->slices) * part->qoa[0].stride);
		for (uint32_t c = 0; c < part->channels; c++) {
			// What a from leaves out, decoded where the slices go after it.
			for (uint32_t left = part->drop; left != 0;) {
				const uint32_t some = (left < part->slices) ? left : part->slices;

				(void)codec_qoa_slices_decode(&part->qoa[c],
				    &work->samples[part->at + c * part->slices * CODEC_QOA_SLICE_SAMPLES], some);
				left -= some;
			}
			part->count = (uint16_t)codec_qoa_slices_decode(&part->qoa[c],
			    &work->samples[part->at + c * part->slices * CODEC_QOA_SLICE_SAMPLES], part->slices);
			if (part->pcm8b) {
				_narrow(&work->samples[part->at + c * part->slices * CODEC_QOA_SLICE_SAMPLES], part->count);
			}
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
		part->sound->skip -= part->drop * CODEC_QOA_SLICE_SAMPLES;
		_write(pool->address, part->sound, &work->samples[part->at], part->slices * CODEC_QOA_SLICE_SAMPLES,
		    part->count, &pool->stats.decoded);
	}
	return true;
}

// ---------- The beginnings ----------

// A sound's beginning on the job's CPU: decoded, written to sound RAM, and the silence after it.
static void
_begin_run(void *arg)
{
	codec_qoa_pool_begin_t * const begin = arg;
	codec_qoa_pool_sound_t * const sound = &begin->copy;

	// The open frame's slices, if the sound had one.
	if (sound->qoa[0].samples != 0) {
		cpu_cache_area_purge((void *)(uintptr_t)sound->qoa[0].slice,
		    (sound->qoa[0].samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES * sound->qoa[0].stride);
	}
	while (sound->written < begin->to && _chunk(begin->address, sound, CHUNK_SLICES, &begin->decoded, true) != 0) {
	}
	if (sound->written < sound->samples) {
		_quiet(begin->address, sound, sound->bad ? sound->samples : begin->quiet_to, &begin->cleared);
	}
}

static void
_begin_post(const codec_qoa_pool_t *pool, codec_qoa_pool_begin_t *begin)
{
	const cpu_job_t job = {
		.run = _begin_run,
		.arg = begin,
		.arg_size = offsetof(codec_qoa_pool_begin_t, job),
		.out = begin,
		.out_size = offsetof(codec_qoa_pool_begin_t, job),
		.where = pool->config.workers
	};

	// With no place among the jobs nothing was taken: the next call asks again.
	begin->job = cpu_jobs_post(&job);
}

// Brings back the sounds whose beginnings are done, and posts those that couldn't be. With wait, all of them.
static void
_begins_collect(codec_qoa_pool_t *pool, bool wait)
{
	for (uint32_t i = 0; i < pool->begins_max; i++) {
		codec_qoa_pool_begin_t * const begin = &pool->begins[i];
		codec_qoa_pool_sound_t * const sound = begin->sound;

		if (sound == NULL) {
			continue;
		}
		if (begin->job == CPU_JOB_NONE) {
			if (!wait) {
				_begin_post(pool, begin);
				continue;
			}
			// After another scsp_sound_init() that room isn't the pool's.
			if (pool->starts != __scsp_sound_starts()) {
				begin->sound = NULL;
				continue;
			}
			_begin_run(begin);
		} else if (wait) {
			cpu_jobs_job_wait(begin->job);
		} else if (!cpu_jobs_done(begin->job)) {
			continue;
		}

		// Not its voices nor its until, which are the calls'.
		for (uint32_t c = 0; c < sound->channels; c++) {
			sound->qoa[c] = begin->copy.qoa[c];
		}
		sound->written = begin->copy.written;
		sound->quiet = begin->copy.quiet;
		sound->frame = begin->copy.frame;
		sound->skip = begin->copy.skip;
		sound->bad = begin->copy.bad;
		pool->stats.decoded += begin->decoded;
		pool->stats.cleared += begin->cleared;
		begin->sound = NULL;
		begin->job = CPU_JOB_NONE;
	}
}

// Whether a beginning that is out has the sound.
static bool
_in_begin(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound)
{
	for (uint32_t i = 0; i < pool->begins_max; i++) {
		if (pool->begins[i].sound == sound) {
			return true;
		}
	}
	return false;
}

// Whether a job that is out has the sound: its state here is behind until the job is brought back.
static bool
_in_job(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound)
{
	for (uint32_t i = 0; pool->job != CPU_JOB_NONE && i < pool->config.work->count; i++) {
		if (pool->config.work->parts[i].sound == sound) {
			return true;
		}
	}
	return _in_begin(pool, sound);
}

// ---------- The starts ----------

// The slot's parts of a voice's sound, from sample on, added to what starts together.
static bool
_parts_add(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound, uint32_t slot, uint32_t from,
    const scsp_sound_play_t *play, scsp_sound_sample_t *samples, scsp_sound_part_t *parts, uint32_t *count)
{
	for (uint32_t c = 0; c < sound->channels; c++) {
		if (*count == SCSP_SOUND_TOGETHER_MAX || slot + c >= SCSP_SLOT_COUNT) {
			return false;
		}
		samples[*count] = (scsp_sound_sample_t) {
			.address = _address(pool->address, sound, c, from),
			.length = sound->samples - from,
			.pcm8b = sound->pcm8b
		};
		parts[*count].slot = (uint8_t)(slot + c);
		parts[*count].sample = &samples[*count];
		parts[*count].play = *play;
		if (sound->channels == CHANNELS_MAX) {
			parts[*count].play.pan = (c == 0) ? SCSP_SOUND_FEED_PAN_LEFT : SCSP_SOUND_FEED_PAN_RIGHT;
		}
		(*count)++;
	}
	return true;
}

static int32_t
_parts_play(const scsp_sound_part_t *parts, uint32_t count)
{
	return (count == 1) ? scsp_sound_play(parts[0].slot, parts[0].sample, &parts[0].play) :
	    scsp_sound_play_together(parts, count);
}

// Whether a voice that waits has its beginning.
static bool
_begun(const codec_qoa_pool_t *pool, const codec_qoa_pool_voice_t *voice)
{
	const codec_qoa_pool_sound_t * const sound = voice->sound;

	return !_in_begin(pool, sound) && (sound->bad || sound->written >= voice->need);
}

// Starts the plays that waited and have all their beginnings. One the driver takes nothing of waits for the next update.
static void
_starts(codec_qoa_pool_t *pool, uint32_t now)
{
	if (pool->begins_max == 0) {
		return;
	}
	for (uint32_t first = 0; first < SCSP_SLOT_COUNT; first++) {
		if (pool->voices[first].sound == NULL || !pool->voices[first].waiting) {
			continue;
		}

		scsp_sound_sample_t samples[SCSP_SOUND_TOGETHER_MAX];
		scsp_sound_part_t parts[SCSP_SOUND_TOGETHER_MAX];
		const uint32_t group = pool->voices[first].group;
		uint32_t count = 0;
		bool ready = true;

		// Looked at from its first slot: from a later one, the ones before it would be left out.
		for (uint32_t slot = 0; ready && slot < first; slot++) {
			const codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

			ready = voice->sound == NULL || !voice->waiting || voice->group != group;
		}

		for (uint32_t slot = first; ready && slot < SCSP_SLOT_COUNT; slot++) {
			const codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

			if (voice->sound != NULL && voice->waiting && voice->group == group) {
				ready = _begun(pool, voice) &&
				    _parts_add(pool, voice->sound, slot, voice->from, &voice->play, samples, parts, &count);
			}
		}
		if (!ready || _parts_play(parts, count) != SCSP_SOUND_OK) {
			continue;
		}
		for (uint32_t slot = first; slot < SCSP_SLOT_COUNT; slot++) {
			codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

			if (voice->sound == NULL || !voice->waiting || voice->group != group) {
				continue;
			}
			voice->waiting = false;
			voice->since = now;
			voice->takes = __scsp_sound_takes((uint8_t)slot);
			if (voice->sound->channels == CHANNELS_MAX) {
				voice->second = __scsp_sound_takes((uint8_t)(slot + 1));
			}
			// An update's job may be writing it: what it brings goes over the silence.
			if (voice->sound->written < voice->sound->samples) {
				_quiet(pool->address, voice->sound, voice->sound->bad ? voice->sound->samples :
				    voice->from + _samples_in(voice->rate, pool->config.hold_ms), &pool->stats.cleared);
			}
		}
	}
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

		if (sound == NULL || sound->written == sound->samples || _in_begin(pool, sound)) {
			continue;
		}
		// Nor one that waits for the others of its play and has its own beginning: its slot reads nothing yet.
		if (voice->waiting && sound->written >= voice->need) {
			continue;
		}

		// One that waits, and has no beginning of its own out, is decoded here too: its slot is where it will start.
		const uint32_t at = voice->waiting ? voice->from : _voice_at(voice, now);

		if (!voice->waiting) {
			_quiet(pool->address, sound, sound->bad ? sound->samples :
			    at + _samples_in(voice->rate, pool->config.hold_ms), &pool->stats.cleared);
		}
		if (sound->bad) {
			continue;
		}
		late = late || (!voice->waiting && at > sound->written);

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

// The first of the needs got some samples, from before on: it goes back to its place among the rest, or out of them when
// there is nothing more for it. How many are left.
static uint32_t
_needs_next(need_t *needs, uint32_t count, uint32_t before, uint32_t done)
{
	need_t * const need = &needs[0];

	need->left += (int32_t)((need->sound->written - before) * MS / need->rate);

	if (done == 0 || need->sound->written == need->sound->samples) {
		count--;
		for (uint32_t i = 0; i < count; i++) {
			needs[i] = needs[i + 1];
		}
		return count;
	}
	for (uint32_t i = 0; i + 1 < count && needs[i].left > needs[i + 1].left; i++) {
		const need_t next = needs[i + 1];

		needs[i + 1] = needs[i];
		needs[i] = next;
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

		const uint32_t done = _chunk(pool->address, need->sound, slices / need->sound->channels, &pool->stats.decoded,
		    false);

		slices -= done;
		count = _needs_next(needs, count, before, done);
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

		if (!_frame_open(sound, false)) {
			continue;
		}

		// What a from leaves out of the frame takes none of the job's slices, only its time.
		const uint32_t drop = sound->skip / CODEC_QOA_SLICE_SAMPLES;
		const uint32_t frame = (sound->qoa[0].samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES - drop;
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
		part->pcm8b = sound->pcm8b;
		part->at = at;
		part->slices = (uint16_t)some;
		part->count = 0;
		part->drop = drop;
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

// ---------- The samples ----------

static int32_t
_samples_info(const codec_qoa_pool_samples_t *source, bool pcm8b, codec_qoa_info_t *info)
{
	if (source->data == NULL || source->samples == 0 ||
	    (!source->pcm8b && (((uintptr_t)source->data | (uintptr_t)source->right) & 1) != 0)) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	if (source->pcm8b != pcm8b) {
		return CODEC_QOA_POOL_ERROR_FORMAT;
	}
	info->samples = source->samples;
	info->channels = (source->right != NULL) ? CHANNELS_MAX : 1;
	return CODEC_QOA_POOL_OK;
}

// Copies up to so many samples of each channel after what is written, and no more than the part of the sound the room is
// at has: a turned loop's room goes on from back (shape_t). How many it copied.
static uint32_t
_samples_chunk(uint32_t base, codec_qoa_pool_sound_t *sound, uint32_t samples, uint32_t *copied)
{
	const codec_qoa_pool_samples_t * const source = _source(sound);

	if (sound->written >= sound->samples) {
		return 0;
	}

	const bool turned = (sound->written >= sound->turn);
	const uint32_t at = turned ? sound->back + (sound->written - sound->turn) : sound->first + sound->written;
	const uint32_t left = (turned ? sound->samples : sound->turn) - sound->written;
	const uint32_t count = (samples < left) ? samples : left;

	for (uint32_t c = 0; c < sound->channels; c++) {
		const void * const data = (c == 0) ? source->data : source->right;
		const uint32_t address = _address(base, sound, c, sound->written);

		if (sound->pcm8b) {
			_copy8(address, (const uint8_t *)data + at, count);
		} else {
			_copy(address, (const int16_t *)data + at, count);
		}
	}
	sound->written += count;
	*copied += sound->channels * count;
	return count;
}

// The sounds that are samples among an update's needs, copied here, a chunk at a time for whoever has the least time
// left, up to copy_bytes. The others stay, in their order: how many.
static uint32_t
_samples_update(codec_qoa_pool_t *pool, need_t *needs, uint32_t count)
{
	need_t copies[CODEC_QOA_POOL_PARTS];
	uint32_t copies_count = 0;
	uint32_t others = 0;
	uint32_t bytes = (pool->config.copy_bytes != 0) ? pool->config.copy_bytes : CODEC_QOA_POOL_COPY_BYTES;

	for (uint32_t i = 0; i < count; i++) {
		if (needs[i].sound->frame == 0) {
			copies[copies_count++] = needs[i];
		} else {
			needs[others++] = needs[i];
		}
	}
	while (copies_count != 0) {
		codec_qoa_pool_sound_t * const sound = copies[0].sound;
		const uint32_t before = sound->written;
		const uint32_t width = _bytes(sound->channels, sound->pcm8b);
		const uint32_t room = bytes / width;

		if (room == 0) {
			break;
		}

		const uint32_t done = _samples_chunk(pool->address, sound, (room < CHUNK_SAMPLES) ? room : CHUNK_SAMPLES,
		    &pool->stats.decoded);

		bytes -= done * width;
		copies_count = _needs_next(copies, copies_count, before, done);
	}
	return others;
}

const struct __codec_qoa_pool_ops __codec_qoa_pool_samples_ops = {
	.info = _samples_info,
	.chunk = _samples_chunk,
	.update = _samples_update
};

// ---------- The room ----------

// Whether a sound's room can't be given out: it plays, it may still, or a job reads its state.
static bool
_in_use(const codec_qoa_pool_t *pool, const codec_qoa_pool_sound_t *sound, uint32_t now)
{
	return sound->voices != 0 || (int32_t)(sound->until - now) > 0 || (int32_t)(sound->released - now) > 0 ||
	    _in_job(pool, sound);
}

static uint32_t
_room(const codec_qoa_pool_sound_t *sound)
{
	return sound->channels * _room_samples(sound->samples, sound->pcm8b);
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

// A play's sound as the slot will have it.
typedef struct shape {
	uint32_t first;		// the file's sample that is the room's first
	uint32_t turn;		// where a turned loop's room goes back to back, else samples
	uint32_t back;
	uint32_t samples;	// the room's samples of a channel
	uint32_t from;		// the file's sample that is heard first
	uint32_t loop_start;	// for the slot, from where it starts
} shape_t;

static int32_t
_shape(const codec_qoa_pool_play_t *play, uint32_t samples, shape_t *shape)
{
	const uint32_t last = samples - 1;
	const uint32_t loop_start = play->play.loop ? play->play.loop_start : 0;
	uint32_t from = play->from;

	if (from >= samples || loop_start >= samples) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	// A loop's last sample is its first again (ST-077-R2 p. 38).
	if (play->play.loop && from == last && from != 0) {
		from = loop_start;
	}

	// Whole slices before it are left out, so what is written stays on the slices' and the longwords' bounds.
	const uint32_t first = from - from % CODEC_QOA_SLICE_SAMPLES;

	*shape = (shape_t) { .first = first, .from = from, .samples = samples - first, .turn = samples - first };
	if (play->play.loop && from > loop_start) {
		// [first, last) and then [loop_start, from]: from where it starts, one whole turn of the loop, and its first
		// sample again.
		shape->turn = last - first;
		shape->back = loop_start;
		shape->samples = shape->turn + (from + 1 - loop_start);
	} else if (play->play.loop) {
		shape->loop_start = loop_start - from;
	}
	return CODEC_QOA_POOL_OK;
}

static codec_qoa_pool_sound_t *
_find(const codec_qoa_pool_t *pool, const void *file, uint32_t size, const shape_t *shape)
{
	const bool turned = (shape->turn < shape->samples);

	for (uint32_t i = 0; i < pool->config.sounds_max; i++) {
		codec_qoa_pool_sound_t * const sound = &pool->config.sounds[i];

		if (sound->file != file || sound->size != size || (sound->turn < sound->samples) != turned) {
			continue;
		}
		if (turned) {
			if (sound->first == shape->first && sound->turn == shape->turn && sound->back == shape->back &&
			    sound->samples == shape->samples) {
				return sound;
			}
		} else if (sound->first <= shape->from && shape->from - sound->first <= sound->written + CODEC_QOA_SLICE_SAMPLES) {
			// Not one that would have to be decoded up to it.
			return sound;
		}
	}
	return NULL;
}

// The play's sound, in the pool from before or put there now with nothing decoded, and how the slot plays it.
static int32_t
_sound_get(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *play, codec_qoa_pool_sound_t **out, shape_t *shape,
    uint32_t now)
{
	codec_qoa_info_t info;

	if (play->file == NULL || ((uintptr_t)play->file % CODEC_QOA_ALIGN) != 0 ||
	    play->size == 0) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	const codec_qoa_pool_samples_t * const source = play->file;
	const bool samples = (play->size == sizeof(*source) && source->magic == CODEC_QOA_POOL_SAMPLES_MAGIC);

	if (samples) {
		if (source->ops == NULL) {
			return CODEC_QOA_POOL_ERROR_FORMAT;
		}

		const int32_t error = source->ops->info(source, pool->pcm8b, &info);

		if (error != CODEC_QOA_POOL_OK) {
			return error;
		}
	} else if (codec_qoa_info_get(play->file, play->size, &info) == CODEC_QOA_ERROR || info.channels < 1 ||
	    info.channels > CHANNELS_MAX || info.samples == 0) {
		return CODEC_QOA_POOL_ERROR_FORMAT;
	}
	if (info.samples > SCSP_SOUND_SAMPLES_MAX) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	const int32_t result = _shape(play, info.samples, shape);

	if (result != CODEC_QOA_POOL_OK) {
		return result;
	}

	codec_qoa_pool_sound_t *sound = _find(pool, play->file, play->size, shape);

	if (sound != NULL) {
		*out = sound;
		return CODEC_QOA_POOL_OK;
	}

	const uint32_t room = info.channels * _room_samples(shape->samples, pool->pcm8b);

	if (room > pool->config.samples) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	sound = _take(pool, room, now);
	if (sound == NULL) {
		pool->stats.no_room++;
		return CODEC_QOA_POOL_ERROR_NO_ROOM;
	}

	sound->file = play->file;
	sound->size = play->size;
	sound->samples = shape->samples;
	sound->written = 0;
	sound->quiet = 0;
	sound->until = now;
	sound->released = now;
	sound->voices = 0;
	sound->channels = (uint8_t)info.channels;
	sound->bad = false;
	sound->pcm8b = pool->pcm8b;
	sound->first = shape->first;
	sound->turn = shape->turn;
	sound->back = shape->back;
	*out = sound;
	if (samples) {
		sound->frame = 0;
		sound->skip = 0;
		sound->qoa[0].samples = 0;
		return CODEC_QOA_POOL_OK;
	}
	_seek(sound, shape->first);

	// The first frame's header is looked at here, so that a file cut short is refused by the play.
	if (!_frame_open(sound, false)) {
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

	if (config->samples == 0 || config->samples > SCSP_SOUND_RAM_SIZE ||
	    _bytes(config->samples, config->pcm8b) > SCSP_SOUND_RAM_SIZE || config->sounds == NULL ||
	    config->sounds_max == 0 || config->slices < CHANNELS_MAX || config->workers == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0 || (jobs && config->work == NULL) ||
	    (config->copy_bytes != 0 && config->copy_bytes < COPY_BYTES_MIN) ||
	    (config->begins_max != 0 && (!jobs || config->begins == NULL))) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}
	if (!scsp_sound_loaded()) {
		return CODEC_QOA_POOL_ERROR_SOUND;
	}
	// The jobs of before still write their samples to work, and to sound RAM.
	if (pool->address != 0) {
		if (pool->job != CPU_JOB_NONE) {
			cpu_jobs_job_wait(pool->job);
		}
		_begins_collect(pool, true);
	}

	if (!_ready(pool)) {
		pool->address = __scsp_sound_take((_bytes(config->samples, config->pcm8b) + 3) & ~(uint32_t)3);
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
	pool->pcm8b = config->pcm8b;
	pool->begins = config->begins;
	pool->begins_max = config->begins_max;
	for (uint32_t i = 0; i < pool->begins_max; i++) {
		pool->begins[i].sound = NULL;
		pool->begins[i].job = CPU_JOB_NONE;
	}
	pool->group = 0;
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

// The voice a slot gets for a play, not started yet.
static codec_qoa_pool_voice_t
_voice_make(const codec_qoa_pool_play_t *play, codec_qoa_pool_sound_t *sound, const shape_t *shape, uint32_t now)
{
	codec_qoa_pool_voice_t voice = {
		.sound = sound,
		.rate = _rate(play->play.oct, play->play.fns),
		.from = shape->from - sound->first,
		.since = now,
		.play = play->play,
		.loop = play->play.loop
	};

	voice.play.loop_start = shape->loop_start;
	return voice;
}

// The samples of a voice's sound that have to be there before its slot starts, when a job brings them.
static uint32_t
_begin_to(const codec_qoa_pool_t *pool, const codec_qoa_pool_voice_t *voice, uint32_t count)
{
	const uint32_t start = _samples_in(voice->rate, pool->config.start_ms);
	const uint32_t least = CHUNK_SAMPLES * count;
	const uint32_t to = voice->from + ((start > least) ? start : least);

	return (to < voice->sound->samples) ? to : voice->sound->samples;
}

// Frees the slots a play takes, and gives them its voices. A sound of two channels that loses one of its slots to the
// call stops on the other too (#1194).
static void
_voices_set(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *plays, const codec_qoa_pool_voice_t *voices,
    const bool *whole, uint32_t count, uint32_t now)
{
	bool taken[SCSP_SLOT_COUNT] = { false };

	// All of the call's first: a slot one of its sounds has been queued on isn't keyed off for what another takes.
	for (uint32_t i = 0; i < count; i++) {
		for (uint32_t c = 0; c < voices[i].sound->channels; c++) {
			taken[plays[i].slot + c] = true;
		}
	}
	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

		if (voice->sound == NULL) {
			continue;
		}

		const bool stereo = (voice->sound->channels == CHANNELS_MAX);

		if (!taken[slot] && !(stereo && taken[slot + 1])) {
			continue;
		}
		// One that waits is never heard: the later play has it.
		if (voice->waiting) {
			_voice_free(voice, now);
			continue;
		}
		if (stereo && !taken[slot]) {
			_key_off(slot);
		}
		if (stereo && !taken[slot + 1]) {
			_key_off(slot + 1);
		}
		_voice_over(voice, now);
	}
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t slot = plays[i].slot;
		codec_qoa_pool_voice_t * const voice = &pool->voices[slot];

		voices[i].sound->voices++;
		*voice = voices[i];
		voice->takes = __scsp_sound_takes(slot);
		if (voices[i].sound->channels == CHANNELS_MAX) {
			voice->second = __scsp_sound_takes((uint8_t)(slot + 1));
		}
		pool->stats.plays++;
		if (whole[i]) {
			pool->stats.again++;
		}
	}
}

// A play whose beginnings are jobs': the slots get their voices, silent until the update that finds them all there.
static int32_t
_play_waiting(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *plays, codec_qoa_pool_voice_t *voices,
    const bool *whole, uint32_t count, uint32_t now)
{
	bool begins[SCSP_SOUND_TOGETHER_MAX];
	uint32_t wanted = 0;
	uint32_t places = 0;

	// A job each for the sounds that are short and that nothing else is decoding.
	for (uint32_t i = 0; i < count; i++) {
		codec_qoa_pool_sound_t * const sound = voices[i].sound;

		begins[i] = sound->written < voices[i].need && !sound->bad && !_in_job(pool, sound);
		for (uint32_t slot = 0; begins[i] && slot < SCSP_SLOT_COUNT; slot++) {
			begins[i] = pool->voices[slot].sound != sound;
		}
		for (uint32_t j = 0; begins[i] && j < i; j++) {
			begins[i] = voices[j].sound != sound;
		}
		wanted += begins[i];
	}
	for (uint32_t i = 0; i < pool->begins_max; i++) {
		places += (pool->begins[i].sound == NULL);
	}
	if (wanted > places) {
		pool->stats.no_room++;
		return CODEC_QOA_POOL_ERROR_NO_ROOM;
	}
	// What the pool plays on these slots stops now: its room may be given out while the new one waits.
	for (uint32_t i = 0; i < count; i++) {
		for (uint32_t c = 0; c < voices[i].sound->channels; c++) {
			const uint32_t slot = plays[i].slot + c;
			const codec_qoa_pool_voice_t * const here = &pool->voices[slot];
			const codec_qoa_pool_voice_t * const before = (slot != 0) ? &pool->voices[slot - 1] : here;
			const bool heard = (here->sound != NULL && !here->waiting) ||
			    (before->sound != NULL && !before->waiting && before->sound->channels == CHANNELS_MAX);

			if (heard && scsp_sound_stop((uint8_t)slot) != SCSP_SOUND_OK) {
				return CODEC_QOA_POOL_ERROR_SOUND;
			}
		}
	}

	pool->group++;
	for (uint32_t i = 0; i < count; i++) {
		voices[i].waiting = true;
		voices[i].group = pool->group;
	}
	_voices_set(pool, plays, voices, whole, count, now);

	uint32_t place = 0;

	for (uint32_t i = 0; i < count; i++) {
		codec_qoa_pool_sound_t * const sound = voices[i].sound;
		uint32_t to = voices[i].need;
		uint32_t quiet_to = voices[i].from + _samples_in(voices[i].rate, pool->config.hold_ms);

		if (!begins[i]) {
			continue;
		}
		// Several of the group may have the sound: what the one that asks most does.
		for (uint32_t j = i + 1; j < count; j++) {
			if (voices[j].sound == sound) {
				const uint32_t quiet = voices[j].from + _samples_in(voices[j].rate, pool->config.hold_ms);

				to = (voices[j].need > to) ? voices[j].need : to;
				quiet_to = (quiet > quiet_to) ? quiet : quiet_to;
			}
		}
		while (pool->begins[place].sound != NULL) {
			place++;
		}

		codec_qoa_pool_begin_t * const begin = &pool->begins[place];

		begin->copy = *sound;
		begin->sound = sound;
		begin->address = pool->address;
		begin->to = to;
		begin->quiet_to = quiet_to;
		begin->decoded = 0;
		begin->cleared = 0;
		_begin_post(pool, begin);
	}
	return CODEC_QOA_POOL_OK;
}

int32_t
codec_qoa_pool_play_together(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *plays, uint32_t count)
{
	codec_qoa_pool_sound_t *sounds[SCSP_SOUND_TOGETHER_MAX];
	codec_qoa_pool_voice_t voices[SCSP_SOUND_TOGETHER_MAX];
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

	const bool deferred = (pool->begins_max != 0);
	uint32_t now = _now(pool);

	// With the beginnings left to jobs, the call writes no samples: the update brings the other job back.
	if (deferred) {
		_begins_collect(pool, false);
	} else {
		(void)_job_collect(pool, false);
	}
	_voices_look(pool, now);

	// Each sound's place first. The ones that have theirs are held, so the next one's room isn't theirs.
	for (; held < count; held++) {
		codec_qoa_pool_sound_t *sound;
		shape_t shape;

		result = _sound_get(pool, &plays[held], &sound, &shape, now);
		if (result != CODEC_QOA_POOL_OK) {
			break;
		}
		sounds[held] = sound;
		sound->voices++;
		whole[held] = (sound->written == sound->samples);
		voices[held] = _voice_make(&plays[held], sound, &shape, now);

		if (!_parts_add(pool, sound, plays[held].slot, voices[held].from, &voices[held].play, samples, parts, &slots)) {
			result = CODEC_QOA_POOL_ERROR_ARGUMENT;
			held++;
			break;
		}
	}
	// Two of them on one slot: said here, as the driver would, since a play that waits asks it later.
	for (uint32_t i = 1; result == CODEC_QOA_POOL_OK && i < slots; i++) {
		for (uint32_t j = 0; j < i; j++) {
			if (parts[i].slot == parts[j].slot) {
				result = CODEC_QOA_POOL_ERROR_ARGUMENT;
			}
		}
	}

	bool waits = false;

	if (result == CODEC_QOA_POOL_OK && deferred) {
		for (uint32_t i = 0; i < count; i++) {
			voices[i].need = _begin_to(pool, &voices[i], count);
			// Samples are copied here, begins or not: no job is theirs.
			if (sounds[i]->frame == 0) {
				_decode_to(pool, sounds[i], voices[i].need);
			}
			waits = waits || _in_begin(pool, sounds[i]) || (sounds[i]->written < voices[i].need && !sounds[i]->bad);
		}
	}
	if (result == CODEC_QOA_POOL_OK && !waits) {
		for (uint32_t i = 0; !deferred && i < count; i++) {
			const uint32_t least = voices[i].from + CHUNK_SAMPLES * count;

			if (!whole[i] && sounds[i]->written < least) {
				if (_in_job(pool, sounds[i])) {
					(void)_job_collect(pool, true);
				}
				_decode_to(pool, sounds[i], least);
			}
		}

		const int32_t error = _parts_play(parts, slots);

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
	if (waits) {
		return _play_waiting(pool, plays, voices, whole, count, now);
	}
	for (uint32_t i = 0; i < count; i++) {
		voices[i].since = now;
	}
	_voices_set(pool, plays, voices, whole, count, now);

	// The slots play: what they have grows for all of them in turn, up to start_ms, and then the silence after it. With
	// the beginnings left to jobs, they have it.
	for (bool more = !deferred; more;) {
		more = false;
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t start = voices[i].from + _samples_in(voices[i].rate, pool->config.start_ms);

			if (sounds[i]->written < start && !sounds[i]->bad && sounds[i]->written < sounds[i]->samples) {
				if (_in_job(pool, sounds[i])) {
					(void)_job_collect(pool, true);
				}
				more = (_chunk(pool->address, sounds[i], CHUNK_SLICES, &pool->stats.decoded, false) != 0) || more;
			}
		}
	}
	for (uint32_t i = 0; i < count; i++) {
		if (sounds[i]->written < sounds[i]->samples) {
			_quiet(pool->address, sounds[i], sounds[i]->bad ? sounds[i]->samples :
			    voices[i].from + _samples_in(voices[i].rate, pool->config.hold_ms), &pool->stats.cleared);
		}
	}
	return CODEC_QOA_POOL_OK;
}

int32_t
codec_qoa_pool_play_from(codec_qoa_pool_t *pool, uint8_t slot, const void *file, uint32_t size,
    const scsp_sound_play_t *play, uint32_t from)
{
	if (play == NULL) {
		return CODEC_QOA_POOL_ERROR_ARGUMENT;
	}

	const codec_qoa_pool_play_t one = { .slot = slot, .file = file, .size = size, .play = *play, .from = from };

	return codec_qoa_pool_play_together(pool, &one, 1);
}

int32_t
codec_qoa_pool_play(codec_qoa_pool_t *pool, uint8_t slot, const void *file, uint32_t size,
    const scsp_sound_play_t *play)
{
	return codec_qoa_pool_play_from(pool, slot, file, size, play, 0);
}

void
codec_qoa_pool_update(codec_qoa_pool_t *pool)
{
	need_t needs[CODEC_QOA_POOL_PARTS];

	if (!_ready(pool)) {
		return;
	}

	_begins_collect(pool, false);

	const bool collected = _job_collect(pool, false);
	const uint32_t now = _now(pool);

	_voices_look(pool, now);
	_starts(pool, now);

	uint32_t count = _needs(pool, needs, now);

	// What is samples is copied whether or not a job is out.
	for (uint32_t i = 0; i < count; i++) {
		if (needs[i].sound->frame == 0) {
			count = _source(needs[i].sound)->ops->update(pool, needs, count);
			break;
		}
	}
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

	// One that waits was never started.
	if (pool->voices[slot].waiting) {
		_voice_free(&pool->voices[slot], pool->ms);
		return CODEC_QOA_POOL_OK;
	}

	const uint32_t channels = pool->voices[slot].sound->channels;

	// The second first: refused after the first, the sound would go on with one side.
	for (uint32_t c = channels; c-- > 0;) {
		if (scsp_sound_stop((uint8_t)(slot + c)) != SCSP_SOUND_OK) {
			return CODEC_QOA_POOL_ERROR_SOUND;
		}
	}
	_voice_over(&pool->voices[slot], pool->ms);
	return CODEC_QOA_POOL_OK;
}

// Whether there are rooms held for key offs the pool has queued. If so it returns once the driver has taken them, and
// since is when: their releases run from there, whatever the master does meanwhile.
static bool
_release_started(codec_qoa_pool_t *pool, uint32_t *since)
{
	const uint32_t now = _now(pool);
	bool held = false;

	for (uint32_t i = 0; i < pool->config.sounds_max; i++) {
		const codec_qoa_pool_sound_t * const sound = &pool->config.sounds[i];

		held = held || (sound->file != NULL && (int32_t)(sound->released - now) > 0);
	}
	if (!held) {
		return false;
	}
	scsp_sound_sync();
	*since = cpu_perf_count_get();
	return true;
}

// Waits for what is left of the releases that started at since, and gives the held rooms back.
static void
_release_wait(codec_qoa_pool_t *pool, uint32_t since)
{
	const cpu_perf_clock_t clock = cpu_perf_clock_get();
	const uint8_t div = cpu_frt_clock_div_get();

	while (cpu_perf_ticks_us(cpu_perf_count_get() - since, div, clock) < RELEASE_US) {
	}

	const uint32_t after = _now(pool);

	for (uint32_t i = 0; i < pool->config.sounds_max; i++) {
		pool->config.sounds[i].released = after;
	}
}

int32_t
codec_qoa_pool_replace(codec_qoa_pool_t *pool, const codec_qoa_pool_play_t *play)
{
	if (!_ready(pool)) {
		return CODEC_QOA_POOL_ERROR_SOUND;
	}

	const uint32_t no_room = pool->stats.no_room;
	int32_t result = codec_qoa_pool_play_together(pool, play, 1);

	// With room elsewhere, the play itself takes the slot from what it plays.
	if (result != CODEC_QOA_POOL_ERROR_NO_ROOM) {
		return result;
	}
	// The slot may be the second one of a sound of two channels, which is the one before's.
	if (play->slot != 0 && play->slot < SCSP_SLOT_COUNT) {
		const codec_qoa_pool_voice_t * const before = &pool->voices[play->slot - 1];

		if (before->sound != NULL && before->sound->channels == CHANNELS_MAX) {
			result = codec_qoa_pool_stop(pool, (uint8_t)(play->slot - 1));
			if (result != CODEC_QOA_POOL_OK) {
				return result;
			}
		}
	}
	result = codec_qoa_pool_stop(pool, play->slot);
	if (result != CODEC_QOA_POOL_OK) {
		return result;
	}
	uint32_t since = 0;
	const bool held = _release_started(pool, &since);

	// A job that is out holds its sounds' rooms, a stopped one's too. It is waited for while the release runs (#1212):
	// what it writes into a stopped sound's room is that sound's own samples.
	(void)_job_collect(pool, true);
	_begins_collect(pool, true);
	if (held) {
		_release_wait(pool, since);
	}
	// What was refused above is this play, not one more.
	pool->stats.no_room = no_room;
	return codec_qoa_pool_play_together(pool, play, 1);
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

	if (voice->waiting) {
		voice->play.oct = oct;
		voice->play.fns = fns;
		voice->rate = _rate(oct, fns);
		return CODEC_QOA_POOL_OK;
	}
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
	_begins_collect(pool, true);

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
