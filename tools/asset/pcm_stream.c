/**
 *    Name:         pcm_stream.c
 *    Description:  satasset's pcmfile format (#1265): an audio file as the samples codec/stream.h plays from the disc
 *                  with nothing to decode, in the layout of sdk/janus/libcodec/pcm_file.h.
 *
 *                  satasset pcmfile <input> <output> <output.h> <symbol> [--bits 8|16] [--rate <hz>] [--channels 1|2]
 *                  [--wav <decoded.wav>]
 *
 *                  The sound is raised to full scale before it is cut to 8 or 16 bits, so that what the cut loses is
 *                  as far under the sound as it can be, and the file says the slot's TL that takes it back to its
 *                  level: the raise is a whole number of TL's steps, so what is heard is the source's level. The
 *                  header says <SYMBOL>_RATE, _CHANNELS, _SAMPLES, _SIZE, _BITS and _LEVEL. The resampler and the
 *                  readers are audio.c's.
 *    Version:      0.1.0
 *    Created:      31-12-2026
 *    Modified:     31-12-2026
 *    Author:       Sebastian Toyos
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "pcm_stream.h"
#include "symbol.h"
#include "../../sdk/janus/libcodec/pcm_file.h"

// The arguments before the options: the format, the input, the two outputs and the symbol.
#define STREAM_ARGS		6
#define SYMBOL_MAX		256
#define PATH_MAX_LENGTH		4096
#define BITS_DEFAULT		8
// The slot's TL: 8 bits of attenuation, the bits' weights 0.4, 0.8, 1.5, 3, 6, 12, 24 and 48 dB (ST-077-R2 p. 72),
// so 16 of its steps halve the amplitude.
#define TL_HALF			16.0
#define TL_MAX			255

static int
usage(void)
{
	fprintf(stderr, "usage: satasset pcmfile <input> <output> <output.h> <symbol> [--bits 8|16] [--rate <hz>] "
		"[--channels 1|2] [--wav <decoded.wav>]\n");
	return 2;
}

static void
put32(unsigned char *at, uint32_t value)
{
	at[0] = (unsigned char)(value >> 24);
	at[1] = (unsigned char)(value >> 16);
	at[2] = (unsigned char)(value >> 8);
	at[3] = (unsigned char)value;
}

static const char *
base_name(const char *path)
{
	const char *base = path;

	for (const char *p = path; *p; p++) {
		if (*p == '/' || *p == '\\') {
			base = p + 1;
		}
	}
	return base;
}

int
pcm_stream_main(int argc, char **argv)
{
	if (argc < STREAM_ARGS) {
		return usage();
	}
	const char *input = argv[2];
	const char *output = argv[3];
	const char *output_h = argv[4];
	const char *symbol = argv[5];
	const char *wav_path = NULL;
	long bits = BITS_DEFAULT;
	long rate_most = AUDIO_SCSP_RATE;
	long channels_most = AUDIO_CHANNELS_MAX;

	for (int i = STREAM_ARGS; i < argc; i++) {
		if (i + 1 >= argc) {
			return usage();
		}
		if (strcmp(argv[i], "--bits") == 0) {
			bits = strtol(argv[++i], NULL, 10);
		} else if (strcmp(argv[i], "--rate") == 0) {
			rate_most = strtol(argv[++i], NULL, 10);
		} else if (strcmp(argv[i], "--channels") == 0) {
			channels_most = strtol(argv[++i], NULL, 10);
		} else if (strcmp(argv[i], "--wav") == 0) {
			wav_path = argv[++i];
		} else {
			return usage();
		}
	}
	if (symbol_refused(symbol)) {
		return 2;
	}
	if (strlen(symbol) > SYMBOL_MAX) {
		fprintf(stderr, "satasset: '%s': symbol too long\n", symbol);
		return 2;
	}
	if (bits != 8 && bits != 16) {
		fprintf(stderr, "satasset: --bits %ld: 8 or 16\n", bits);
		return 2;
	}
	if (rate_most < AUDIO_RATE_MIN || rate_most > AUDIO_SCSP_RATE) {
		fprintf(stderr, "satasset: --rate %ld: a slot plays %d to %d Hz at a sample's own rate (ST-077-R2 p. 73)\n",
			rate_most, AUDIO_RATE_MIN, AUDIO_SCSP_RATE);
		return 2;
	}
	if (channels_most < 1 || channels_most > AUDIO_CHANNELS_MAX) {
		fprintf(stderr, "satasset: --channels %ld: 1 or %d\n", channels_most, AUDIO_CHANNELS_MAX);
		return 2;
	}

	// What ffmpeg decodes goes beside the output, in the build's folder, and is removed once read.
	char work_path[PATH_MAX_LENGTH];
	if (snprintf(work_path, sizeof(work_path), "%s.decoded.wav", output) >= (int)sizeof(work_path)) {
		fprintf(stderr, "satasset: %s: the path is too long\n", output);
		return 1;
	}

	Audio audio;
	if (audio_read(input, work_path, &audio) != 0) {
		return 1;
	}
	if (audio.frames == 0) {
		fprintf(stderr, "satasset: %s: no sound in it\n", input);
		audio_free(&audio);
		return 1;
	}
	if (audio.channels > (unsigned)channels_most) {
		audio_to_mono(&audio);
	}
	const uint32_t rate = (audio.rate > (uint32_t)rate_most) ? (uint32_t)rate_most : audio.rate;
	if (audio_resample(&audio, rate) != 0) {
		audio_free(&audio);
		return 1;
	}

	const unsigned channels = audio.channels;
	const size_t count = (size_t)audio.frames * channels;
	const double one = (bits == 8) ? 128.0 : 32768.0;
	const long high = (bits == 8) ? INT8_MAX : INT16_MAX;
	const long low = -high - 1;
	double peak = 0.0;

	for (size_t i = 0; i < count; i++) {
		const double value = fabs((double)audio.samples[i]);

		peak = (value > peak) ? value : peak;
	}
	// The steps of TL the peak is under full scale by: none for silence, or for a sound already over it.
	long level = 0;
	if (peak > 0.0) {
		level = (long)floor(TL_HALF * log2(((double)high / one) / peak));
		level = (level < 0) ? 0 : ((level > TL_MAX) ? TL_MAX : level);
	}
	const double gain = pow(2.0, (double)level / TL_HALF);

	const uint32_t sample_size = (uint32_t)bits / 8;
	const uint32_t unit = PCM_FILE_SECTOR_SIZE / sample_size;
	const size_t units = (audio.frames - 1) / unit + 1;
	const size_t size = (size_t)PCM_FILE_SECTOR_SIZE * (1 + units * channels);
	unsigned char *bytes = calloc(size, 1);
	int16_t *heard = wav_path ? malloc(count * sizeof(*heard)) : NULL;

	if (!bytes || (wav_path && !heard)) {
		fprintf(stderr, "satasset: out of memory\n");
		return 1;
	}

	put32(&bytes[PCM_FILE_MAGIC_AT], (uint32_t)PCM_FILE_MAGIC);
	bytes[PCM_FILE_VERSION_AT] = PCM_FILE_VERSION;
	bytes[PCM_FILE_BITS_AT] = (unsigned char)bits;
	bytes[PCM_FILE_CHANNELS_AT] = (unsigned char)channels;
	bytes[PCM_FILE_LEVEL_AT] = (unsigned char)level;
	put32(&bytes[PCM_FILE_RATE_AT], rate);
	put32(&bytes[PCM_FILE_SAMPLES_AT], (uint32_t)audio.frames);

	unsigned long clipped = 0;
	for (size_t frame = 0; frame < audio.frames; frame++) {
		for (unsigned c = 0; c < channels; c++) {
			long value = lround((double)audio.samples[frame * channels + c] * gain * one);

			if (value > high || value < low) {
				value = (value > high) ? high : low;
				clipped++;
			}
			// A sector of each channel in turn, after the header's.
			unsigned char *at = &bytes[PCM_FILE_SECTOR_SIZE * (1 + (frame / unit) * channels + c) +
				(frame % unit) * sample_size];

			if (bits == 8) {
				at[0] = (unsigned char)value;
			} else {
				at[0] = (unsigned char)((uint16_t)value >> 8);
				at[1] = (unsigned char)value;
			}
			if (heard) {
				heard[frame * channels + c] = (int16_t)lround((double)((bits == 8) ? value * 256 : value) / gain);
			}
		}
	}
	if (clipped != 0) {
		fprintf(stderr, "satasset: %s: warning: %lu samples past full scale were held at it\n", input, clipped);
	}
	if (wav_path && audio_wav_write(wav_path, heard, audio.frames, channels, rate) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", wav_path);
		return 1;
	}

	FILE *f = fopen(output, "wb");
	if (!f || fwrite(bytes, 1, size, f) != size || fclose(f) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", output);
		return 1;
	}

	char upper[SYMBOL_MAX + 1];
	size_t n = 0;
	for (; symbol[n]; n++) {
		upper[n] = (symbol[n] >= 'a' && symbol[n] <= 'z') ? (char)(symbol[n] - 'a' + 'A') : symbol[n];
	}
	upper[n] = '\0';

	// Binary mode, so the header is the same bytes on every platform.
	FILE *fh = fopen(output_h, "wb");
	if (!fh) {
		fprintf(stderr, "satasset: %s: cannot write\n", output_h);
		return 1;
	}
	fprintf(fh, "/* Generated by satasset from %s (pcmfile): the build writes it again, do not edit. */\n",
		base_name(input));
	fprintf(fh, "#ifndef %s_H\n#define %s_H\n\n", upper, upper);
	fprintf(fh, "#define %s_RATE %lu\n", upper, (unsigned long)rate);
	fprintf(fh, "#define %s_CHANNELS %u\n", upper, channels);
	fprintf(fh, "#define %s_SAMPLES %lu\n", upper, audio.frames);
	fprintf(fh, "#define %s_SIZE %lu\n", upper, (unsigned long)size);
	fprintf(fh, "#define %s_BITS %ld\n", upper, bits);
	fprintf(fh, "#define %s_LEVEL %ld\n\n#endif\n", upper, level);
	if (fclose(fh) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", output_h);
		return 1;
	}

	const double seconds = (double)audio.frames / rate;
	printf("satasset: %s: pcmfile, %lu Hz %s, %ld bits, %lu samples, %.2f s, %lu bytes, %.1f KB a second, raised "
		"%.1f dB (TL %ld)\n", base_name(input), (unsigned long)rate, (channels == 2) ? "stereo" : "mono", bits,
		audio.frames, seconds, (unsigned long)size, (double)size / seconds / 1024.0, 20.0 * log10(gain), level);

	free(heard);
	free(bytes);
	audio_free(&audio);
	return 0;
}
