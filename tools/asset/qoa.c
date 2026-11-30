/**
 *    Name:         qoa.c
 *    Description:  satasset's qoa format (#50): any audio file (a WAV, or through ffmpeg an MP3, an Ogg, a FLAC,
 *                  the sound of an MP4...) into a QOA file: resampled to the rate the Saturn plays, lowered to the
 *                  rate and the channels asked for, encoded, and measured against what went in.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset qoa <input> <output.qoa> <output.h> <symbol> [--rate <hz>] [--channels 1|2]
 *                        [--wav <decoded.wav>] [--pcm <encoded.wav>]
 *           --rate      the most the sound's rate may be: it is resampled down to it. Default 44100, the SCSP's
 *                       own rate; a source below the rate keeps its own (nothing is gained by raising it).
 *           --channels  the most channels: 1 mixes a stereo source down. Default 2.
 *           --wav       what the Saturn will decode, as a 16-bit WAV: for listening against the source.
 *           --pcm       what was encoded, as a 16-bit WAV: the source at the rate and the channels it was lowered
 *                       to, before QOA. The other side of a listening test at that setting.
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 *
 *    What it writes (<SYMBOL> the symbol uppercased): the QOA file, as the format defines it (qoaformat.org; 3.2
 *    bits a sample: 64-bit slices of 20 samples, a frame of 256 slices a channel with the predictor's state at
 *    its start), for the build to link into the program or put on the disc; and the header: <SYMBOL>_RATE,
 *    _CHANNELS, _SAMPLES (a channel's), _SIZE (the file's bytes), the _OCT and _FNS that play the decoded samples
 *    at their rate, and the two symbols a linked file has, <symbol> and <symbol>_end.
 *    On stdout, one line: the rate, the channels, the size, the bit rate, and how far the decoded sound is from the
 *    resampled source: the signal to noise ratio over the whole sound, and over its worst 20 ms.
 *
 *    The encoder is QOA's reference one (third_party/qoa, MIT). The resampler and the readers are audio.c's. Each
 *    file is decoded twice, by the reference decoder and by libcodec's (sdk/janus/libcodec/qoa.c, the one the Saturn
 *    runs), and one the two don't decode to the same samples is refused: libcodec keeps the predictor's weights
 *    to 16 bits in its products, and the encoder holds them under that by a penalty, not by a bound.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "audio.h"
#include "pcm.h"
#include "qoa.h"
#include "../third_party/qoa/qoa.h"
#include "../../sdk/janus/libcodec/qoa.h"

// The arguments before the options: the format, the input, the two outputs and the symbol.
#define QOA_ARGS			6
// The lowest rate a slot plays a sample at its own: the lowest octave, OCT -8 (ST-077-R2 p. 73), as pcm.c.
#define RATE_MIN			((AUDIO_SCSP_RATE + 255) / 256)
// The window the worst signal to noise ratio is looked for in, and the level under which a window is silence and
// has no ratio worth the name: 60 dB under full scale.
#define SNR_WINDOWS_A_SECOND		50
#define SNR_SILENCE_POWER		(32768.0 * 32768.0 * 1e-6)
// What a ratio is given as when there is no noise at all.
#define SNR_EXACT_DB			999.0
#define BITS_A_BYTE			8
#define SYMBOL_MAX			256
#define PATH_MAX_LENGTH			4096

static int
usage(void)
{
	fprintf(stderr, "usage: satasset qoa <input> <output.qoa> <output.h> <symbol> [--rate <hz>] [--channels 1|2] "
		"[--wav <decoded.wav>] [--pcm <encoded.wav>]\n");
	return 2;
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

static int
is_c_identifier(const char *s)
{
	if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || *s == '_')) {
		return 0;
	}
	for (; *s; s++) {
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_')) {
			return 0;
		}
	}
	return 1;
}

// The signal to noise ratio of decoded against source, in decibels, over all the samples and over the worst
// window that is not silence.
static void
snr_of(const int16_t *source, const short *decoded, unsigned long frames, unsigned channels, uint32_t rate,
	double *whole_db, double *worst_db)
{
	const unsigned long window = (rate / SNR_WINDOWS_A_SECOND > 0) ? rate / SNR_WINDOWS_A_SECOND : 1;
	double signal = 0.0;
	double noise = 0.0;

	*worst_db = SNR_EXACT_DB;
	for (unsigned long first = 0; first < frames; first += window) {
		const unsigned long last = (first + window < frames) ? first + window : frames;
		double w_signal = 0.0;
		double w_noise = 0.0;

		for (unsigned long i = first * channels; i < last * channels; i++) {
			const double s = source[i];
			const double e = s - decoded[i];
			w_signal += s * s;
			w_noise += e * e;
		}
		signal += w_signal;
		noise += w_noise;
		if (w_signal / (double)((last - first) * channels) > SNR_SILENCE_POWER && w_noise > 0.0) {
			const double db = 10.0 * log10(w_signal / w_noise);
			if (db < *worst_db) {
				*worst_db = db;
			}
		}
	}
	*whole_db = (noise > 0.0 && signal > 0.0) ? 10.0 * log10(signal / noise) : SNR_EXACT_DB;
}

// Whether libcodec decodes the file to the reference decoder's samples.
static int
libcodec_agrees(const unsigned char *bytes, unsigned int size, const short *decoded, unsigned long frames, unsigned channels)
{
	codec_qoa_info_t info;
	const int32_t first = codec_qoa_info_get(bytes, size, &info);
	unsigned long done = 0;
	uint32_t at = (uint32_t)first;

	if (first == CODEC_QOA_ERROR || info.samples != frames || info.channels != channels) {
		return 0;
	}
	while (done < frames) {
		int16_t samples[CODEC_QOA_FRAME_SAMPLES];
		uint32_t count = 0;
		int32_t frame_size = 0;

		for (unsigned c = 0; c < channels; c++) {
			codec_qoa_channel_t channel;

			frame_size = codec_qoa_frame_begin(&channel, bytes + at, size - at, c);
			if (frame_size == CODEC_QOA_ERROR) {
				return 0;
			}
			count = codec_qoa_slices_decode(&channel, samples, CODEC_QOA_FRAME_SLICES);
			if (count == 0 || count > frames - done) {
				return 0;
			}
			for (uint32_t i = 0; i < count; i++) {
				if (samples[i] != decoded[(size_t)(done + i) * channels + c]) {
					return 0;
				}
			}
		}
		at += (uint32_t)frame_size;
		done += count;
	}
	return 1;
}

int
qoa_main(int argc, char **argv)
{
	if (argc < QOA_ARGS) {
		return usage();
	}
	const char *input = argv[2];
	const char *output = argv[3];
	const char *output_h = argv[4];
	const char *symbol = argv[5];
	const char *wav_path = NULL;
	const char *pcm_path = NULL;
	long rate_most = AUDIO_SCSP_RATE;
	long channels_most = AUDIO_CHANNELS_MAX;

	for (int i = QOA_ARGS; i < argc; i++) {
		if (i + 1 >= argc) {
			return usage();
		}
		if (strcmp(argv[i], "--rate") == 0) {
			rate_most = strtol(argv[++i], NULL, 10);
		} else if (strcmp(argv[i], "--channels") == 0) {
			channels_most = strtol(argv[++i], NULL, 10);
		} else if (strcmp(argv[i], "--wav") == 0) {
			wav_path = argv[++i];
		} else if (strcmp(argv[i], "--pcm") == 0) {
			pcm_path = argv[++i];
		} else {
			return usage();
		}
	}
	if (!is_c_identifier(symbol) || strlen(symbol) > SYMBOL_MAX) {
		fprintf(stderr, "satasset: '%s' is not a C identifier\n", symbol);
		return 2;
	}
	if (rate_most < RATE_MIN || rate_most > AUDIO_SCSP_RATE) {
		fprintf(stderr, "satasset: --rate %ld: a slot plays %d to %d Hz at a sample's own rate (ST-077-R2 p. 73)\n",
			rate_most, RATE_MIN, AUDIO_SCSP_RATE);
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
	const uint32_t source_rate = audio.rate;
	const unsigned source_channels = audio.channels;

	if (audio.channels > (unsigned)channels_most) {
		audio_to_mono(&audio);
	}
	// Down to the most asked for, never up: a source under it has nothing above its own half rate to keep.
	const uint32_t rate = (audio.rate > (uint32_t)rate_most) ? (uint32_t)rate_most : audio.rate;
	if (rate < RATE_MIN) {
		fprintf(stderr, "satasset: %s: %lu Hz is under the %d Hz a slot plays at a sample's own rate\n", input,
			(unsigned long)rate, RATE_MIN);
		audio_free(&audio);
		return 1;
	}
	if (audio_resample(&audio, rate) != 0) {
		audio_free(&audio);
		return 1;
	}

	unsigned long clipped = 0;
	int16_t *pcm = audio_to_pcm16(&audio, &clipped);
	if (!pcm) {
		fprintf(stderr, "satasset: out of memory\n");
		audio_free(&audio);
		return 1;
	}
	if (clipped != 0) {
		fprintf(stderr, "satasset: %s: warning: %lu samples past full scale were held at it\n", input, clipped);
	}

	qoa_desc desc;
	memset(&desc, 0, sizeof(desc));
	desc.channels = audio.channels;
	desc.samplerate = rate;
	desc.samples = (unsigned int)audio.frames;
	unsigned int size = 0;
	unsigned char *bytes = qoa_encode(pcm, &desc, &size);
	if (!bytes) {
		fprintf(stderr, "satasset: %s: QOA could not encode it\n", input);
		free(pcm);
		audio_free(&audio);
		return 1;
	}

	// What the Saturn will decode, by the format's own decoder, against what was encoded.
	qoa_desc decoded_desc;
	short *decoded = qoa_decode(bytes, (int)size, &decoded_desc);
	if (!decoded || decoded_desc.samples != desc.samples) {
		fprintf(stderr, "satasset: %s: the QOA file does not decode to its own samples\n", input);
		return 1;
	}
	if (!libcodec_agrees(bytes, size, decoded, audio.frames, audio.channels)) {
		fprintf(stderr, "satasset: %s: libcodec doesn't decode this sound as QOA's own decoder does\n", input);
		return 1;
	}
	double whole_db, worst_db;
	snr_of(pcm, decoded, audio.frames, audio.channels, rate, &whole_db, &worst_db);
	if (wav_path && audio_wav_write(wav_path, decoded, audio.frames, audio.channels, rate) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", wav_path);
		return 1;
	}
	if (pcm_path && audio_wav_write(pcm_path, pcm, audio.frames, audio.channels, rate) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", pcm_path);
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
	unsigned oct, fns;
	pcm_pitch_of(rate, &oct, &fns);

	// Binary mode, so the header is the same bytes on every platform.
	FILE *fh = fopen(output_h, "wb");
	if (!fh) {
		fprintf(stderr, "satasset: %s: cannot write\n", output_h);
		return 1;
	}
	fprintf(fh, "/* Generated by satasset from %s (qoa): the build writes it again, do not edit. */\n", base_name(input));
	fprintf(fh, "#ifndef %s_H\n#define %s_H\n\n#include <stdint.h>\n\n", upper, upper);
	fprintf(fh, "#define %s_RATE %lu\n", upper, (unsigned long)rate);
	fprintf(fh, "#define %s_CHANNELS %u\n", upper, audio.channels);
	fprintf(fh, "#define %s_SAMPLES %lu\n", upper, audio.frames);
	fprintf(fh, "#define %s_SIZE %u\n", upper, size);
	fprintf(fh, "#define %s_OCT 0x%X\n", upper, oct);
	fprintf(fh, "#define %s_FNS %u\n", upper, fns);
	fprintf(fh, "\n/* The QOA file, %s_SIZE bytes, linked into the program as it is. */\n", upper);
	fprintf(fh, "extern const uint8_t %s[];\nextern const uint8_t %s_end[];\n\n#endif\n", symbol, symbol);
	if (fclose(fh) != 0) {
		fprintf(stderr, "satasset: %s: cannot write\n", output_h);
		return 1;
	}

	const double seconds = (double)audio.frames / rate;
	printf("satasset: %s: qoa, %lu Hz %s (from %lu Hz %s), %lu samples, %.2f s, %u bytes, %.1f kbps, SNR %.1f dB, "
		"worst 20 ms %.1f dB\n", base_name(input), (unsigned long)rate, (audio.channels == 2) ? "stereo" : "mono",
		(unsigned long)source_rate, (source_channels == 2) ? "stereo" : (source_channels == 1) ? "mono" : "mixed down",
		audio.frames, seconds, size, size * (double)BITS_A_BYTE / seconds / 1000.0, whole_db, worst_db);

	free(decoded);
	free(bytes);
	free(pcm);
	audio_free(&audio);
	return 0;
}
