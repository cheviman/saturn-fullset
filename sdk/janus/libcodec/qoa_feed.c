/**
 *    Name:         qoa_feed.c
 *    Description:  QOA frames decoded into a feed of the sound driver: see qoa_feed.h.
 *    Version:      0.4.0
 *    Created:      22-12-2026 (taken out of stream.c, which had it since #17 and #951)
 *    Modified:     28-12-2026 (0.4.0: a job's even share, #1122);
 *                  27-12-2026 (0.3.0: a piece decoded on the ring's phase for the DMA, #1078);
 *                  26-12-2026 (0.2.0: a feed whose samples go by the SCU's DMA, #1070)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <cpu/cache.h>

#include "drive.h"
#include "qoa_feed.h"

#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX

// The SCSP plays a slot at 44.1 kHz times 2^OCT times (1024 + FNS) / 1024, with OCT from -8 to 7 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define FNS_ONE			1024

// The slices of each channel decoded between two looks for a command's answer, while the master decodes: 160 samples
// of each channel, 0.75 ms for stereo (2.35 us a sample, #50), twice the native's answer time (0.38 ms).
#define ANSWER_SLICES		8

_Static_assert(QOA_FEED_PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES < SCSP_SOUND_RING_BLOCK, "a piece is less than a block");

// With answers, the commands' answers are looked for between two chunks of ANSWER_SLICES while one is out: the
// master's decoding. With none out, the rest is decoded at once: a chunk's calls cost what they save.
static void
_piece_decode(qoa_feed_piece_t *piece, bool answers)
{
	uint32_t counts[CHANNELS_MAX] = { 0 };
	uint32_t slices;

	for (uint32_t at = 0; at < piece->slices; at += slices) {
		slices = piece->slices - at;

		if (answers) {
			// A take is two answers, a chunk each; one started later would be waited for at the update's end.
			__drive_take_allow(piece->slices - at >= 2 * ANSWER_SLICES);
			__drive_step(false);
			if (!__drive_pending()) {
				// The piece's last look: a take from now on would be waited for.
				__drive_take_allow(false);
			} else if (slices > ANSWER_SLICES) {
				slices = ANSWER_SLICES;
			}
		}
		for (uint32_t c = 0; c < piece->channels; c++) {
			counts[c] += codec_qoa_slices_decode(&piece->qoa[c],
			    &piece->samples[piece->first + (c * piece->slices + at) * CODEC_QOA_SLICE_SAMPLES], slices);
		}
	}
	piece->count = counts[0];
}

// The job. The job system purges the piece's own fields from this CPU's cache; the slices, which the master wrote into
// the client's buffer, are for the job to purge (cpu/job.h). The channels' are together, the first's first.
static void
_piece_job(void *arg)
{
	qoa_feed_piece_t * const piece = arg;

	cpu_cache_area_purge((void *)(uintptr_t)piece->qoa[0].slice, piece->slices * piece->qoa[0].stride);
	_piece_decode(piece, false);
}

// Writes what is left of the decoded piece to the feed. False when there is no room for all of it yet.
static bool
_piece_write(qoa_feed_t *decoder)
{
	const qoa_feed_piece_t * const piece = decoder->piece;
	const uint32_t left = piece->count - decoder->done;

	if (left == 0) {
		return true;
	}

	const uint32_t from = piece->first + decoder->done;
	const int16_t * const samples[CHANNELS_MAX] = {
		&piece->samples[from],
		&piece->samples[piece->slices * CODEC_QOA_SLICE_SAMPLES + from]
	};

	const uint32_t written = scsp_sound_feed_write(decoder->feed, samples, left);

	decoder->done += written;
	decoder->written += written;
	return decoder->done == piece->count;
}

// A piece was decoded.
static void
_piece_decoded(qoa_feed_t *decoder)
{
	const uint32_t count = decoder->piece->count;

	// What the client asked to skip isn't heard.
	decoder->done = (decoder->skip < count) ? decoder->skip : count;
	decoder->skip -= decoder->done;
	decoder->left -= count;
	if (decoder->left == 0) {
		decoder->source->close(decoder->owner);
	}
}

// ---------- The calls ----------

void
__qoa_feed_reset(qoa_feed_t *decoder)
{
	decoder->left = 0;
	decoder->skip = 0;
	decoder->done = 0;
	decoder->job = CPU_JOB_NONE;
	decoder->written = 0;
	decoder->piece->count = 0;
}

void
__qoa_feed_decode(qoa_feed_t *decoder, uint32_t slices)
{
	qoa_feed_piece_t * const piece = decoder->piece;

	if (decoder->job != CPU_JOB_NONE) {
		if (!cpu_jobs_done(decoder->job)) {
			return;
		}
		decoder->job = CPU_JOB_NONE;
		_piece_decoded(decoder);
	}

	while (_piece_write(decoder) && slices != 0) {
		const uint32_t room = scsp_sound_feed_room_get(decoder->feed) / CODEC_QOA_SLICE_SAMPLES;

		if (room == 0) {
			return;
		}
		if (decoder->left == 0) {
			decoder->left = decoder->source->open(decoder->owner, piece);
			if (decoder->left == 0) {
				return;
			}
		}

		uint32_t count = (decoder->left + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

		count = (slices < count) ? slices : count;
		count = (room < count) ? room : count;
		count = (count < decoder->slices_max) ? count : decoder->slices_max;
		slices -= count;
		piece->slices = count;
		piece->first = 0;
		if (decoder->feed->dma) {
			// The piece before goes from here to sound RAM: over by now, but for an update that decodes two.
			scsp_sound_feed_dma_wait();
			// The DMA takes only samples on the same word of a longword here and in the ring (scsp_sound_feed_dma_set()).
			// Everything before is in the ring, so the first of these that is heard goes to offset, and a sample
			// left clear before them puts it on that word (#1078). A silence put in before it's written begins a
			// block, which is even: then this piece may go by the CPU, and the next one is right again.
			piece->first = (uint16_t)((decoder->feed->offset + decoder->skip) & 1);
		}

		if (decoder->workers == CPU_JOB_MASTER) {
			_piece_decode(piece, true);
			_piece_decoded(decoder);
			continue;
		}

		const uint32_t fields = offsetof(qoa_feed_piece_t, samples);
		const cpu_job_t job = {
			.run = _piece_job,
			.arg = piece,
			.arg_size = fields,
			.out = piece,
			.out_size = fields +
			    (piece->first + piece->channels * count * CODEC_QOA_SLICE_SAMPLES) * sizeof(int16_t),
			.where = decoder->workers
		};

		// Nothing of the piece before is left: until this one is done there is nothing to write.
		piece->count = 0;
		decoder->done = 0;
		decoder->job = cpu_jobs_post(&job);
		return;
	}
}

bool
__qoa_feed_idle(const qoa_feed_t *decoder)
{
	return decoder->job == CPU_JOB_NONE && decoder->done == decoder->piece->count;
}

void
__qoa_feed_wait(qoa_feed_t *decoder)
{
	if (decoder->job != CPU_JOB_NONE) {
		cpu_jobs_job_wait(decoder->job);
		decoder->job = CPU_JOB_NONE;
	}
}

// FNS rounded half up, 1024 being the next octave's 0 (ST-077-R2 p. 73-74): as satasset works them out
// (tools/asset/pcm.c).
void
__qoa_feed_pitch(uint32_t rate, scsp_sound_play_t *play)
{
	int32_t oct = 0;

	for (; rate < SCSP_RATE; rate *= 2) {
		oct--;
	}

	uint32_t fns = (FNS_ONE * (rate - SCSP_RATE) * 2 + SCSP_RATE) / (2 * SCSP_RATE);

	if (fns == FNS_ONE) {
		fns = 0;
		oct++;
	}
	play->oct = (int8_t)oct;
	play->fns = (uint16_t)fns;
}

uint32_t
__qoa_feed_slices(uint32_t rate, uint32_t updates, bool more)
{
	const uint32_t samples = (rate + updates - 1) / updates;
	const uint32_t slices = (samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	const uint32_t wanted = more ? 2 * slices : slices;

	return (wanted < QOA_FEED_PIECE_SLICES) ? wanted : QOA_FEED_PIECE_SLICES;
}

uint32_t
__qoa_feed_slices_job(uint32_t rate, uint32_t updates, bool more)
{
	const uint32_t frame = CODEC_QOA_FRAME_SAMPLES / CODEC_QOA_SLICE_SAMPLES;
	const uint32_t calls = CODEC_QOA_FRAME_SAMPLES * updates / rate;
	const uint32_t parts = (calls > 1) ? calls : 1;
	const uint32_t slices = (frame + parts - 1) / parts;
	const uint32_t wanted = more ? 2 * slices : slices;

	return (wanted < QOA_FEED_PIECE_SLICES) ? wanted : QOA_FEED_PIECE_SLICES;
}
