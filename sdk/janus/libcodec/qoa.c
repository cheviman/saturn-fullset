/**
 *    Name:         qoa.c
 *    Description:  QOA's decoder (#50): see qoa.h. Written from the format's specification (qoaformat.org) and its
 *                  reference decoder (tools/third_party/qoa, MIT, Dominic Szablewski), whose dequantization table
 *                  this is, for the same samples bit for bit.
 *    Version:      0.1.1
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    What is done for the SH-2 and the 68000, which have no fast long shift and multiply 16 bits by 16 faster than
 *    32 by 32:
 *    - The weighted samples and the residual are added before the shift by 13, with the table's residuals already
 *      13 bits up: (sum >> 13) + residual and (sum + (residual << 13)) >> 13 are the same number. With the sum
 *      clamped to the sample's range first, that shift is three bits up and the high half.
 *    - A product takes the weight's low 16 bits, the width a frame's header stores it in. The encoder holds the
 *      weights under that by a penalty, not by a bound, so satasset decodes each file it writes with this code and
 *      with the reference's, whose weights are 32 bits, and refuses one that differs.
 *    - The history doesn't move: its four variables change places from a sample to the next, so a slice's 20
 *      samples are written out.
 *    On the SH-2 the loop over the slices is qoa_sh2.sx's, unless CODEC_QOA_C is defined (the test of one against
 *    the other, sdk/tests/codecs); this file's is every other CPU's.
 */

#include <stdint.h>

#include "qoa.h"

#if defined(__sh__) && !defined(CODEC_QOA_C)
#define QOA_SH2		1
#else
#define QOA_SH2		0
#endif

// The file's first four bytes, "qoaf", and the frame header's fields, channels (8 bits), rate (24), samples (16) and
// the frame's bytes (16), as two big-endian longwords (the specification's frame header).
#define QOA_MAGIC		0x716F6166UL
#define HEADER_CHANNELS_SHIFT	24
#define HEADER_RATE_MASK	0x00FFFFFFUL
#define HEADER_SAMPLES_SHIFT	16
#define HEADER_SIZE_MASK	0x0000FFFFUL

// The predictor's fixed point: 13 bits under the sample (the specification's prediction).
#define PREDICTION_BITS		13
// How far up the clamped sum goes for its sample to be the high half.
#define PREDICTION_UP		(16 - PREDICTION_BITS)
// The clamped sum's bounds: -32768 13 bits up, and 32767 13 bits up with every bit under it set.
#define SUM_MIN			(-((int32_t)1 << (15 + PREDICTION_BITS)))
#define SUM_MAX			(((int32_t)1 << (15 + PREDICTION_BITS)) - 1)
#define SUM_RANGE		((uint32_t)1 << (16 + PREDICTION_BITS))
// The weights move by the residual over 16 (the specification's update).
#define DELTA_SHIFT		4

// A slice: the scale factor's 4 bits, then 20 residuals of 3 bits, read as two runs of 10 residuals in the low 30
// bits of a longword.
#define SCALE_SHIFT		28
#define RUN_FROM_HIGH		2
#define RUN_FROM_LOW		30
#define RESIDUAL_MASK		0x7
#define RESIDUALS		8
#define SCALES			16

// A row of the reference's dequantization table, 13 bits up: the four magnitudes, each with its two signs.
#define UP(r)			((int32_t)(r) * ((int32_t)1 << PREDICTION_BITS))
#define ROW(a, b, c, d)		{ UP(a), UP(-(a)), UP(b), UP(-(b)), UP(c), UP(-(c)), UP(d), UP(-(d)) }

const int32_t __qoa_residuals[SCALES][RESIDUALS] = {
	ROW(   1,    3,    5,     7),
	ROW(   5,   18,   32,    49),
	ROW(  16,   53,   95,   147),
	ROW(  34,  113,  203,   315),
	ROW(  63,  210,  378,   588),
	ROW( 104,  345,  621,   966),
	ROW( 158,  528,  950,  1477),
	ROW( 228,  760, 1368,  2128),
	ROW( 316, 1053, 1895,  2947),
	ROW( 422, 1405, 2529,  3934),
	ROW( 548, 1828, 3290,  5117),
	ROW( 696, 2320, 4176,  6496),
	ROW( 868, 2893, 5207,  8099),
	ROW(1064, 3548, 6386,  9933),
	ROW(1286, 4288, 7718, 12005),
	ROW(1536, 5120, 9216, 14336)
};

// Whole slices of the channel: qoa_sh2.sx's on the SH-2, which reads the table above.
extern void __qoa_slices_decode(codec_qoa_channel_t *qoa, int16_t *out, uint32_t slices);

// The format is big-endian, as the SH-2 and the 68000 are: there a longword is read whole, elsewhere byte by byte.
static inline uint32_t
_long_read(const uint8_t *p)
{
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
	return *(const uint32_t *)(const void *)p;
#else
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
#endif
}

static inline int32_t
_word_read(const uint8_t *p)
{
	return (int16_t)(uint16_t)((p[0] << 8) | p[1]);
}

#if !QOA_SH2
// Adds delta to a weight, or takes it away when the weight's sample is negative (the specification's update).
static inline int32_t
_weight_update(int32_t weight, int32_t delta, int32_t sample)
{
	return (sample < 0) ? weight - delta : weight + delta;
}
#endif

int32_t
codec_qoa_info_get(const void *file, uint32_t size, codec_qoa_info_t *info)
{
	const uint8_t * const bytes = file;

	if (size < CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE || _long_read(bytes) != QOA_MAGIC) {
		return CODEC_QOA_ERROR;
	}

	const uint32_t frame = _long_read(bytes + CODEC_QOA_FILE_HEADER_SIZE);

	info->samples = _long_read(bytes + 4);
	info->rate = frame & HEADER_RATE_MASK;
	info->channels = frame >> HEADER_CHANNELS_SHIFT;

	if (info->samples == 0 || info->rate == 0 || info->channels == 0) {
		return CODEC_QOA_ERROR;
	}

	return CODEC_QOA_FILE_HEADER_SIZE;
}

int32_t
codec_qoa_frame_begin(codec_qoa_channel_t *qoa, const void *frame, uint32_t size, uint32_t channel)
{
	const uint8_t * const bytes = frame;

	if (size < CODEC_QOA_FRAME_HEADER_SIZE) {
		return CODEC_QOA_ERROR;
	}

	const uint32_t channels = _long_read(bytes) >> HEADER_CHANNELS_SHIFT;
	const uint32_t lengths = _long_read(bytes + 4);
	const uint32_t samples = lengths >> HEADER_SAMPLES_SHIFT;
	const uint32_t frame_size = lengths & HEADER_SIZE_MASK;
	const uint32_t slices = (samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	const uint32_t slices_at = CODEC_QOA_FRAME_HEADER_SIZE + channels * CODEC_QOA_PREDICTOR_SIZE;

	if (channel >= channels || samples == 0 || slices > CODEC_QOA_FRAME_SLICES || frame_size > size ||
	    frame_size < slices_at + slices * channels * CODEC_QOA_SLICE_SIZE) {
		return CODEC_QOA_ERROR;
	}
	// The size is the file's word for where the next frame is: past an odd one, or 2 bytes past a longword, the next
	// frame's first longword is an address error on the SH-2 (SH7604 hardware manual, table 4.6, p. 71). The same answer
	// on every CPU, so satasset refuses what the Saturn would (#369).
	if (frame_size % CODEC_QOA_ALIGN != 0) {
		return CODEC_QOA_ERROR;
	}

	// The predictor: the four samples before the frame, the oldest first, then their weights, 16 bits each.
	const uint8_t * const predictor = bytes + CODEC_QOA_FRAME_HEADER_SIZE + channel * CODEC_QOA_PREDICTOR_SIZE;

	for (uint32_t i = 0; i < CODEC_QOA_PREDICTOR_LENGTH; i++) {
		qoa->history[i] = _word_read(predictor + 2 * i);
		qoa->weights[i] = _word_read(predictor + 2 * (CODEC_QOA_PREDICTOR_LENGTH + i));
	}

	qoa->slice = bytes + slices_at + channel * CODEC_QOA_SLICE_SIZE;
	qoa->stride = channels * CODEC_QOA_SLICE_SIZE;
	qoa->samples = samples;

	return (int32_t)frame_size;
}

#if !QOA_SH2
// One sample. a to d are its history, the oldest first; the new sample takes a's place, so the next one's history is
// b, c, d, a. shift is where the sample's residual is in the run. The sums wrap as 32 bits do, as the reference's.
#define SAMPLE(a, b, c, d, shift) \
	do { \
		const int32_t residual = residuals[(run >> (shift)) & RESIDUAL_MASK]; \
		const int32_t delta = residual >> (PREDICTION_BITS + DELTA_SHIFT); \
		uint32_t wide = (uint32_t)residual; \
		wide += (uint32_t)((int32_t)(int16_t)a * (int16_t)w0); \
		wide += (uint32_t)((int32_t)(int16_t)b * (int16_t)w1); \
		wide += (uint32_t)((int32_t)(int16_t)c * (int16_t)w2); \
		wide += (uint32_t)((int32_t)(int16_t)d * (int16_t)w3); \
		int32_t sum = (int32_t)wide; \
		if (wide - (uint32_t)SUM_MIN >= SUM_RANGE) { \
			sum = (sum < 0) ? SUM_MIN : SUM_MAX; \
		} \
		w0 = _weight_update(w0, delta, a); \
		w1 = _weight_update(w1, delta, b); \
		w2 = _weight_update(w2, delta, c); \
		w3 = _weight_update(w3, delta, d); \
		a = (int16_t)(((uint32_t)sum << PREDICTION_UP) >> 16); \
		*out++ = (int16_t)a; \
	} while (0)

void
__qoa_slices_decode(codec_qoa_channel_t *qoa, int16_t *out, uint32_t slices)
{
	const uint8_t *slice = qoa->slice;
	const uint32_t stride = qoa->stride;
	int32_t h0 = qoa->history[0];
	int32_t h1 = qoa->history[1];
	int32_t h2 = qoa->history[2];
	int32_t h3 = qoa->history[3];
	int32_t w0 = qoa->weights[0];
	int32_t w1 = qoa->weights[1];
	int32_t w2 = qoa->weights[2];
	int32_t w3 = qoa->weights[3];

	for (; slices != 0; slices--) {
		const uint32_t high = _long_read(slice);
		const uint32_t low = _long_read(slice + 4);
		const int32_t * const residuals = __qoa_residuals[high >> SCALE_SHIFT];
		uint32_t run = (high << RUN_FROM_HIGH) | (low >> RUN_FROM_LOW);

		slice += stride;

		SAMPLE(h0, h1, h2, h3, 27);
		SAMPLE(h1, h2, h3, h0, 24);
		SAMPLE(h2, h3, h0, h1, 21);
		SAMPLE(h3, h0, h1, h2, 18);
		SAMPLE(h0, h1, h2, h3, 15);
		SAMPLE(h1, h2, h3, h0, 12);
		SAMPLE(h2, h3, h0, h1, 9);
		SAMPLE(h3, h0, h1, h2, 6);
		SAMPLE(h0, h1, h2, h3, 3);
		SAMPLE(h1, h2, h3, h0, 0);

		run = low;

		SAMPLE(h2, h3, h0, h1, 27);
		SAMPLE(h3, h0, h1, h2, 24);
		SAMPLE(h0, h1, h2, h3, 21);
		SAMPLE(h1, h2, h3, h0, 18);
		SAMPLE(h2, h3, h0, h1, 15);
		SAMPLE(h3, h0, h1, h2, 12);
		SAMPLE(h0, h1, h2, h3, 9);
		SAMPLE(h1, h2, h3, h0, 6);
		SAMPLE(h2, h3, h0, h1, 3);
		SAMPLE(h3, h0, h1, h2, 0);
	}

	qoa->slice = slice;
	qoa->history[0] = h0;
	qoa->history[1] = h1;
	qoa->history[2] = h2;
	qoa->history[3] = h3;
	qoa->weights[0] = w0;
	qoa->weights[1] = w1;
	qoa->weights[2] = w2;
	qoa->weights[3] = w3;
}
#endif

uint32_t
codec_qoa_slices_decode(codec_qoa_channel_t *qoa, int16_t *out, uint32_t slices)
{
	const uint32_t whole = qoa->samples / CODEC_QOA_SLICE_SAMPLES;

	if (slices <= whole) {
		__qoa_slices_decode(qoa, out, slices);
		qoa->samples -= slices * CODEC_QOA_SLICE_SAMPLES;
		return slices * CODEC_QOA_SLICE_SAMPLES;
	}

	// The sound's last slice, when it has fewer samples: out has room for those only.
	const uint32_t samples = qoa->samples;
	const uint32_t rest = samples - whole * CODEC_QOA_SLICE_SAMPLES;

	__qoa_slices_decode(qoa, out, whole);
	if (rest != 0) {
		int16_t last[CODEC_QOA_SLICE_SAMPLES];

		__qoa_slices_decode(qoa, last, 1);
		for (uint32_t i = 0; i < rest; i++) {
			out[whole * CODEC_QOA_SLICE_SAMPLES + i] = last[i];
		}
	}
	qoa->samples = 0;

	return samples;
}
