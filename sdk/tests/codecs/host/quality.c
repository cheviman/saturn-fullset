/**
 *    Name:         quality.c
 *    Description:  The codecs test's measure of a decoded sound against its original (#50): the signal to noise
 *                  ratio, and how much of the noise the sound doesn't hide (the noise to mask ratio).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: quality <original.wav> <decoded.wav>
 *    Both are taken to the SCSP's rate by the encoder's own resampler (tools/asset/audio.c), so what a lower rate
 *    lost counts as noise; a mono decoded sound is compared with the original mixed down, since its mix was asked for.
 *    Prints "<SNR dB> <NMR dB> <disturbed %>". Exit: 0, 1 a file can't be read, 2 usage.
 *
 *    The noise to mask ratio is ITU-R BS.1387-1's (PEAQ, basic version) with its parts taken as they are and the ones
 *    it adds for its neural network left out: 2048-point frames half overlapped under a Hann window, the outer and
 *    middle ear's weighting, the power in 109 bands of a quarter Bark from 80 Hz to 18 kHz, the ear's own noise added
 *    to the original's (the threshold of hearing), its spreading over the bands by level, and a mask 3 dB under it up to 12 Bark and a quarter of a dB a band
 *    more from there. NMR is the mean over frames and bands of the noise over the mask, in dB: under 0 the noise is
 *    under the mask on average. A frame is disturbed when any band's noise is 1.5 dB over its mask (the standard's
 *    RelDistFrames). //? It is not PEAQ's grade: no time spreading and no score. What it is for is
 *    putting the candidates in order, which the signal to noise ratio can't do between a codec that keeps the waveform
 *    and one that shapes its noise; whether a setting is heard at all is for the ABX listening.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"

#define PI			3.14159265358979323846
// The standard's frame: 2048 samples at 48 kHz, kept in samples at the SCSP's 44.1 kHz.
#define FFT_BITS		11
#define FFT_SIZE		(1 << FFT_BITS)
#define HOP			(FFT_SIZE / 2)
#define BINS			(FFT_SIZE / 2)
// A quarter of a Bark a band, from 80 Hz to 18 kHz (the basic version's bands).
#define BAND_LOW_HZ		80.0
#define BAND_HIGH_HZ		18000.0
#define BAND_WIDTH		0.25
#define BANDS			109
// The standard takes full scale to be 92 dB SPL, for the spreading's slope.
#define FULL_SCALE_DB		92.0
#define SPREAD_LOW_SLOPE	27.0
#define SPREAD_HIGH_SLOPE	24.0
#define SPREAD_HIGH_HZ		230.0
#define SPREAD_LEVEL		0.2
#define SPREAD_POWER		0.4
// The mask: 3 dB under the excitation up to 12 Bark, then a quarter of a dB a Bark of the band's place.
#define MASK_BARK		12.0
#define MASK_LOW_DB		3.0
#define MASK_HIGH_SLOPE		0.25
#define DISTURBED_DB		1.5
// The ear's own noise, 0.364 * kHz^-0.8 tenths of a Bel times 4: what a sound must pass to be heard at all.
#define EAR_NOISE		(0.4 * 0.364)
#define EAR_NOISE_POWER		(-0.8)
// A frame whose original is under this much of full scale is silence: it has nothing to hide noise with and none
// of it is judged (the standard leaves out frames under 200 of 32768).
#define SILENCE			(200.0 / 32768.0)
// What both ratios are given as with no noise at all.
#define EXACT_DB		999.0
#define POWER_FLOOR		1e-20

static double
bark_of(double hz)
{
	return 7.0 * asinh(hz / 650.0);
}

static double
hz_of(double bark)
{
	return 650.0 * sinh(bark / 7.0);
}

// An in-place radix-2 FFT.
static void
fft(double *re, double *im)
{
	for (unsigned i = 1, j = 0; i < FFT_SIZE; i++) {
		unsigned bit = FFT_SIZE >> 1;

		for (; j & bit; bit >>= 1) {
			j ^= bit;
		}
		j ^= bit;
		if (i < j) {
			const double r = re[i], m = im[i];

			re[i] = re[j];
			im[i] = im[j];
			re[j] = r;
			im[j] = m;
		}
	}
	for (unsigned length = 2; length <= FFT_SIZE; length <<= 1) {
		const double step = -2.0 * PI / length;

		for (unsigned k = 0; k < length / 2; k++) {
			const double c = cos(step * k), s = sin(step * k);

			for (unsigned i = k; i < FFT_SIZE; i += length) {
				const unsigned j = i + length / 2;
				const double r = re[j] * c - im[j] * s;
				const double m = re[j] * s + im[j] * c;

				re[j] = re[i] - r;
				im[j] = im[i] - m;
				re[i] += r;
				im[i] += m;
			}
		}
	}
}

typedef struct {
	double window[FFT_SIZE];
	double ear[BINS];		// the outer and middle ear's weight, of power
	double low[BANDS], high[BANDS];	// each band's edges, in Hz
	double centre[BANDS];		// and its centre, in Bark
	double mask[BANDS];		// the mask under the excitation, as a ratio
	double noise[BANDS];		// the ear's own noise
	double even[BANDS];		// what spreading a flat pattern gives, to take it out again
} Model;

// A pattern spread over the bands: each band's power falls 27 dB a Bark under it, and over it by a slope that is
// gentler the louder it is; the spread powers add up by their 0.4th power.
static void
spread(const Model *m, const double *power, double *out)
{
	double sum[BANDS];

	memset(sum, 0, sizeof(sum));
	for (int j = 0; j < BANDS; j++) {
		const double p = (power[j] > POWER_FLOOR) ? power[j] : POWER_FLOOR;
		const double level = 10.0 * log10(p);
		const double hz = hz_of(m->centre[j]);
		double up = SPREAD_HIGH_SLOPE + SPREAD_HIGH_HZ / hz - SPREAD_LEVEL * level;

		if (up < 0.0) {
			up = 0.0;
		}
		const double down_step = pow(10.0, -SPREAD_LOW_SLOPE * BAND_WIDTH / 10.0);
		const double up_step = pow(10.0, -up * BAND_WIDTH / 10.0);
		// The spread band's total is its own power.
		double total = 1.0;
		double g = 1.0;
		for (int k = j - 1; k >= 0; k--) {
			g *= down_step;
			total += g;
		}
		g = 1.0;
		for (int k = j + 1; k < BANDS; k++) {
			g *= up_step;
			total += g;
		}
		g = p / total;
		sum[j] += pow(g, SPREAD_POWER);
		double side = g;
		for (int k = j - 1; k >= 0; k--) {
			side *= down_step;
			sum[k] += pow(side, SPREAD_POWER);
		}
		side = g;
		for (int k = j + 1; k < BANDS; k++) {
			side *= up_step;
			sum[k] += pow(side, SPREAD_POWER);
		}
	}
	for (int k = 0; k < BANDS; k++) {
		out[k] = pow(sum[k], 1.0 / SPREAD_POWER);
	}
}

static void
model_make(Model *m)
{
	const double bark_low = bark_of(BAND_LOW_HZ);
	const double bark_high = bark_of(BAND_HIGH_HZ);

	for (int i = 0; i < FFT_SIZE; i++) {
		// sqrt(8/3) keeps the windowed frame's power the frame's.
		m->window[i] = sqrt(8.0 / 3.0) * 0.5 * (1.0 - cos(2.0 * PI * i / (FFT_SIZE - 1)));
	}
	for (int k = 0; k < BINS; k++) {
		const double khz = (double)k * AUDIO_SCSP_RATE / FFT_SIZE / 1000.0;
		const double f = (khz > 0.001) ? khz : 0.001;
		const double db = -0.6 * 3.64 * pow(f, -0.8) + 6.5 * exp(-0.6 * (f - 3.3) * (f - 3.3)) - 1e-3 * pow(f, 3.6);

		m->ear[k] = pow(10.0, db / 10.0);
	}
	for (int b = 0; b < BANDS; b++) {
		const double lo = bark_low + b * BAND_WIDTH;
		const double hi = (lo + BAND_WIDTH < bark_high) ? lo + BAND_WIDTH : bark_high;

		m->low[b] = hz_of(lo);
		m->high[b] = hz_of(hi);
		m->centre[b] = (lo + hi) / 2.0;
		m->noise[b] = pow(10.0, EAR_NOISE * pow(hz_of(m->centre[b]) / 1000.0, EAR_NOISE_POWER));
		const double place = b * BAND_WIDTH;
		m->mask[b] = pow(10.0, -((place <= MASK_BARK) ? MASK_LOW_DB : MASK_HIGH_SLOPE * place) / 10.0);
	}
	double flat[BANDS];
	for (int b = 0; b < BANDS; b++) {
		flat[b] = 1.0;
	}
	spread(m, flat, m->even);
}

// The power of a frame's samples in each band, a bin shared between two bands by how much of it is in each.
static void
bands_of(const Model *m, const double *samples, double *power)
{
	double re[FFT_SIZE], im[FFT_SIZE];
	const double bin_hz = (double)AUDIO_SCSP_RATE / FFT_SIZE;
	// A full-scale sine is FULL_SCALE_DB: its power in the spectrum is (N / 4) squared under this window's scale.
	const double scale = pow(10.0, FULL_SCALE_DB / 10.0) / ((double)FFT_SIZE * FFT_SIZE / 4.0);

	for (int i = 0; i < FFT_SIZE; i++) {
		re[i] = samples[i] * m->window[i];
		im[i] = 0.0;
	}
	fft(re, im);
	for (int b = 0; b < BANDS; b++) {
		double sum = 0.0;
		int first = (int)floor(m->low[b] / bin_hz - 0.5);
		const int last = (int)ceil(m->high[b] / bin_hz + 0.5);

		for (int k = (first > 0) ? first : 0; k <= last && k < BINS; k++) {
			const double lo = (k - 0.5) * bin_hz, hi = (k + 0.5) * bin_hz;
			const double from = (lo > m->low[b]) ? lo : m->low[b];
			const double to = (hi < m->high[b]) ? hi : m->high[b];

			if (to > from) {
				sum += (re[k] * re[k] + im[k] * im[k]) * m->ear[k] * (to - from) / bin_hz;
			}
		}
		power[b] = sum * scale;
	}
}

int
main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: quality <original.wav> <decoded.wav>\n");
		return 2;
	}

	Audio original, decoded;
	if (audio_read(argv[1], argv[1], &original) != 0 || audio_read(argv[2], argv[2], &decoded) != 0) {
		return 1;
	}
	if (decoded.channels < original.channels) {
		audio_to_mono(&original);
	}
	if (decoded.channels != original.channels || audio_resample(&original, AUDIO_SCSP_RATE) != 0
		|| audio_resample(&decoded, AUDIO_SCSP_RATE) != 0) {
		fprintf(stderr, "quality: %s: %u channels, the original %u\n", argv[2], decoded.channels, original.channels);
		return 1;
	}

	const unsigned channels = original.channels;
	const unsigned long frames = (decoded.frames < original.frames) ? decoded.frames : original.frames;
	static Model model;
	model_make(&model);

	double signal = 0.0, noise = 0.0;
	for (unsigned long i = 0; i < frames * channels; i++) {
		const double s = original.samples[i];
		const double e = s - decoded.samples[i];

		signal += s * s;
		noise += e * e;
	}

	double ratio_sum = 0.0;
	unsigned long judged = 0, disturbed = 0;
	static double s[FFT_SIZE], e[FFT_SIZE];
	for (unsigned c = 0; c < channels; c++) {
		for (unsigned long at = 0; at + FFT_SIZE <= frames; at += HOP) {
			double power[BANDS], excitation[BANDS], noise_power[BANDS];
			double peak = 0.0;

			for (unsigned long i = 0; i < FFT_SIZE; i++) {
				s[i] = original.samples[(at + i) * channels + c];
				e[i] = s[i] - decoded.samples[(at + i) * channels + c];
				peak = (fabs(s[i]) > peak) ? fabs(s[i]) : peak;
			}
			if (peak < SILENCE) {
				continue;
			}
			bands_of(&model, s, power);
			bands_of(&model, e, noise_power);
			for (int b = 0; b < BANDS; b++) {
				power[b] += model.noise[b];
			}
			spread(&model, power, excitation);

			double frame_sum = 0.0, worst = 0.0;
			for (int b = 0; b < BANDS; b++) {
				const double mask = excitation[b] / model.even[b] * model.mask[b];
				const double ratio = noise_power[b] / mask;

				frame_sum += ratio;
				worst = (ratio > worst) ? ratio : worst;
			}
			ratio_sum += frame_sum / BANDS;
			judged++;
			if (worst > pow(10.0, DISTURBED_DB / 10.0)) {
				disturbed++;
			}
		}
	}

	printf("%.2f %.2f %.1f\n", (noise > 0.0 && signal > 0.0) ? 10.0 * log10(signal / noise) : EXACT_DB,
		(judged != 0 && ratio_sum > 0.0) ? 10.0 * log10(ratio_sum / (double)judged) : -EXACT_DB,
		(judged != 0) ? 100.0 * (double)disturbed / (double)judged : 0.0);
	audio_free(&original);
	audio_free(&decoded);
	return 0;
}
