/**
 *    Name:         audio.c
 *    Description:  satasset's audio input (#50): see audio.h. The WAV reader, the hand-off to ffmpeg for every
 *                  other format, the resampler and the conversion to 16-bit PCM.
 *    Version:      0.2.2
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (the kernel's reach named in audio.h, #974); 05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Written from the RIFF/WAVE format and from the Kaiser window's design formulas (J. F. Kaiser, "Nonrecursive
 *    digital filter design using the I0-sinh window function", 1974); no other converter's or resampler's code was
 *    read. ffmpeg is run as a program, when it is there: none of its code is in this tool.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "audio.h"

// A RIFF chunk: 4 bytes of id and 4 of little-endian size; the file starts with "RIFF", its size and "WAVE" (the
// RIFF/WAVE format).
#define RIFF_HEADER_SIZE		12
#define CHUNK_HEADER_SIZE		8
// The fmt chunk: its fields up to bits a sample, and where the extensible form puts its sub-format.
#define FMT_MIN_SIZE			16
#define FMT_EXT_SIZE			40
#define FMT_GUID_OFFSET			24
// The format tags: integer PCM, IEEE float, and the extensible form whose sub-format's first two bytes are one of
// those two tags (the rest of the GUID is fixed).
#define WAVE_FORMAT_PCM			1
#define WAVE_FORMAT_IEEE_FLOAT		3
#define WAVE_FORMAT_EXTENSIBLE		0xFFFE
static const uint8_t SUBFORMAT_GUID_TAIL[14] = {
	0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71
};
// A WAV's 8-bit samples are unsigned around 128; the wider ones are two's complement.
#define PCM8_BIAS			128
#define BYTE_BITS			8
// The WAV this tool writes: 16-bit PCM, its fmt chunk FMT_MIN_SIZE bytes, 44 bytes before the samples.
#define WAV_OUT_BITS			16
#define WAV_OUT_HEADER			44
// 16-bit PCM's full scale.
#define PCM16_MAX			32767
#define PCM16_MIN			(-32768)
#define PCM16_SCALE			32768.0

// The resampler. The kernel is a sinc under a Kaiser window, ZERO_CROSSINGS of the sinc each side at the lower of
// the two rates; ATTENUATION_DB is how far down the window holds what is past the band, and the two give the
// width of the band's edge (resample_design). The kernel is tabulated once per phase when the two rates' ratio
// has few enough of them (48000 to 44100 has 147), and no more than the samples that come out: a table with phases
// that no sample uses only takes memory and time. The taps are the same numbers either way. audio.h's
// AUDIO_RATE_MAX says how large the table can be.
#define RESAMPLE_ZERO_CROSSINGS		AUDIO_RESAMPLE_REACH
#define RESAMPLE_ATTENUATION_DB		90.0
#define RESAMPLE_PHASES_MAX		4096
// Kaiser's formulas: the window's shape for an attenuation over 50 dB, and the edge's width in radians a sample
// for a window of that many intervals.
#define KAISER_BETA_SLOPE		0.1102
#define KAISER_BETA_OFFSET		8.7
#define KAISER_WIDTH_OFFSET		7.95
#define KAISER_WIDTH_SLOPE		2.285
// The modified Bessel function's series is summed until a term is this small beside the sum.
#define BESSEL_EPSILON			1e-12
#define PI				3.14159265358979323846

// The longest command line given to ffmpeg, this tool's bound.
#define COMMAND_MAX			4096

static uint16_t
le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t
le32(const uint8_t *p)
{
	return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
}

// The whole file in memory, or NULL.
static uint8_t *
file_read(const char *path, unsigned long *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	uint8_t *buf = NULL;
	if (fseek(f, 0, SEEK_END) == 0) {
		long length = ftell(f);
		if (length >= 0 && fseek(f, 0, SEEK_SET) == 0) {
			buf = malloc((size_t)length + 1);
			if (buf && fread(buf, 1, (size_t)length, f) != (size_t)length) {
				free(buf);
				buf = NULL;
			}
			*size = (unsigned long)length;
		}
	}
	fclose(f);
	return buf;
}

// What a WAV's reader may answer.
typedef enum {
	WAV_READ,		// the samples are in audio
	WAV_NOT_ONE,		// not a WAV, or a WAV in a coding this reader doesn't have: for ffmpeg
	WAV_TOO_MANY_CHANNELS,	// PCM with more channels than are kept: for ffmpeg to mix down
	WAV_BROKEN		// a WAV that can't be right: reported, nobody else is asked
} WavResult;

// Reads a WAV of integer PCM (8, 16, 24 or 32 bits) or float PCM (32 or 64 bits) from the file's bytes.
static WavResult
wav_parse(const char *path, const uint8_t *buf, unsigned long size, Audio *audio)
{
	if (size < RIFF_HEADER_SIZE || memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
		return WAV_NOT_ONE;
	}

	int have_fmt = 0;
	unsigned tag = 0;
	unsigned channels = 0;
	unsigned bits = 0;
	unsigned block = 0;
	uint32_t rate = 0;
	const uint8_t *data = NULL;
	unsigned long data_size = 0;

	unsigned long off = RIFF_HEADER_SIZE;
	while (off + CHUNK_HEADER_SIZE <= size && data == NULL) {
		const uint8_t *id = buf + off;
		unsigned long csize = le32(buf + off + 4);
		off += CHUNK_HEADER_SIZE;
		if (memcmp(id, "data", 4) == 0) {
			// A data chunk that says more than the file holds is cut to the file: programs that write a WAV
			// to a pipe leave its sizes at their largest.
			if (csize > size - off) {
				csize = size - off;
			}
			data = buf + off;
			data_size = csize;
			break;
		}
		if (csize > size - off) {
			fprintf(stderr, "satasset: %s: truncated %.4s chunk\n", path, (const char *)id);
			return WAV_BROKEN;
		}
		if (memcmp(id, "fmt ", 4) == 0) {
			if (csize < FMT_MIN_SIZE) {
				fprintf(stderr, "satasset: %s: fmt chunk too short\n", path);
				return WAV_BROKEN;
			}
			tag = le16(buf + off);
			channels = le16(buf + off + 2);
			rate = le32(buf + off + 4);
			block = le16(buf + off + 12);
			bits = le16(buf + off + 14);
			if (tag == WAVE_FORMAT_EXTENSIBLE) {
				if (csize < FMT_EXT_SIZE
					|| memcmp(buf + off + FMT_GUID_OFFSET + 2, SUBFORMAT_GUID_TAIL, sizeof(SUBFORMAT_GUID_TAIL)) != 0) {
					return WAV_NOT_ONE;
				}
				tag = le16(buf + off + FMT_GUID_OFFSET);
			}
			have_fmt = 1;
		}
		// Chunks are word aligned: an odd one has a pad byte after it.
		off += csize + (csize & 1);
	}

	if (!have_fmt || data == NULL) {
		fprintf(stderr, "satasset: %s: a WAV without its %s chunk\n", path, have_fmt ? "data" : "fmt");
		return WAV_BROKEN;
	}
	const int is_float = (tag == WAVE_FORMAT_IEEE_FLOAT);
	if (tag != WAVE_FORMAT_PCM && !is_float) {
		return WAV_NOT_ONE;
	}
	if (is_float ? (bits != 32 && bits != 64) : (bits != 8 && bits != 16 && bits != 24 && bits != 32)) {
		return WAV_NOT_ONE;
	}
	const unsigned bytes = bits / BYTE_BITS;
	if (channels == 0 || rate == 0 || block != channels * bytes) {
		fprintf(stderr, "satasset: %s: %u channels, %lu Hz, block align %u: not a WAV's\n", path, channels,
			(unsigned long)rate, block);
		return WAV_BROKEN;
	}
	if (rate < AUDIO_RATE_MIN || rate > AUDIO_RATE_MAX) {
		fprintf(stderr, "satasset: %s: %lu Hz is not a rate this tool reads, %d to %d Hz (tools/asset/audio.h)\n", path,
			(unsigned long)rate, AUDIO_RATE_MIN, AUDIO_RATE_MAX);
		return WAV_BROKEN;
	}
	if (channels > AUDIO_CHANNELS_MAX) {
		return WAV_TOO_MANY_CHANNELS;
	}

	const unsigned long frames = data_size / block;
	float *samples = malloc(((size_t)frames * channels + 1) * sizeof(float));
	if (!samples) {
		fprintf(stderr, "satasset: out of memory\n");
		return WAV_BROKEN;
	}
	for (unsigned long i = 0; i < frames * channels; i++) {
		const uint8_t *p = data + (size_t)i * bytes;
		double v;
		if (is_float && bits == 32) {
			float f;
			uint32_t u = le32(p);
			memcpy(&f, &u, sizeof(f));
			v = f;
		} else if (is_float) {
			double d;
			uint64_t u = (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
			memcpy(&d, &u, sizeof(d));
			v = d;
		} else if (bits == 8) {
			v = ((int)p[0] - PCM8_BIAS) / 128.0;
		} else if (bits == 16) {
			v = (int16_t)le16(p) / 32768.0;
		} else if (bits == 24) {
			// The top byte carries the sign.
			const int32_t s = (int32_t)(p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((p[2] & 0x80) ? 0xFF000000u : 0));
			v = s / 8388608.0;
		} else {
			v = (int32_t)le32(p) / 2147483648.0;
		}
		// Before the conversion to float, whose result is undefined past a float's largest, as the one to 16 bits is
		// for a sample that isn't a number.
		if (!isfinite(v) || fabs(v) > AUDIO_SAMPLE_MAX) {
			fprintf(stderr, "satasset: %s: sample %lu of channel %lu %s\n", path, i / channels, i % channels,
				isfinite(v) ? "is past 2^31 times full scale" : "isn't a finite number");
			free(samples);
			return WAV_BROKEN;
		}
		samples[i] = (float)v;
	}
	audio->rate = rate;
	audio->channels = channels;
	audio->frames = frames;
	audio->samples = samples;
	return WAV_READ;
}

// A path as one argument of a command line the system's shell reads, or 0 when it has a character that the quotes
// don't keep whole: there are no such file names in a game's sources, and guessing an escape is how a path runs as
// a command.
static int
shell_quote(const char *path, char *out, size_t size)
{
#ifdef _WIN32
	// cmd.exe: double quotes; a double quote ends them and a percent sign opens a variable inside them.
	const char quote = '"';
	const char *refused = "\"%";
#else
	// The POSIX shell: inside single quotes only a single quote means anything.
	const char quote = '\'';
	const char *refused = "'";
#endif
	if (strpbrk(path, refused) != NULL || strlen(path) + 3 > size) {
		return 0;
	}
	snprintf(out, size, "%c%s%c", quote, path, quote);
	return 1;
}

#ifdef _WIN32
#define NULL_DEVICE "NUL"
#else
#define NULL_DEVICE "/dev/null"
#endif

// Has ffmpeg decode path into a float WAV at work_path, mixed to stereo when it has more channels. Returns 0, or 1
// with the reason on stderr.
static int
ffmpeg_decode(const char *path, const char *work_path, int to_stereo)
{
	char input[COMMAND_MAX / 3];
	char output[COMMAND_MAX / 3];
	char command[COMMAND_MAX];

	if (system("ffmpeg -version > " NULL_DEVICE " 2>&1") != 0) {
		fprintf(stderr, "satasset: %s: not a WAV this tool reads, and there is no ffmpeg on PATH to decode it: "
			"install ffmpeg, or convert the file to a WAV\n", path);
		return 1;
	}
	if (!shell_quote(path, input, sizeof(input)) || !shell_quote(work_path, output, sizeof(output))) {
		fprintf(stderr, "satasset: %s: a name ffmpeg can't be given (a quote or a percent sign in it, or too long)\n", path);
		return 1;
	}
	// -vn: the sound alone of a file with pictures. pcm_f32le: float, so nothing is rounded before the resampler.
	snprintf(command, sizeof(command), "ffmpeg -v error -nostdin -y -i %s -vn%s -c:a pcm_f32le -f wav %s", input,
		to_stereo ? " -ac 2" : "", output);
	if (system(command) != 0) {
		fprintf(stderr, "satasset: %s: ffmpeg could not decode it\n", path);
		remove(work_path);
		return 1;
	}
	return 0;
}

int
audio_read(const char *path, const char *work_path, Audio *audio)
{
	unsigned long size = 0;
	uint8_t *buf = file_read(path, &size);

	memset(audio, 0, sizeof(*audio));
	if (!buf) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	WavResult result = wav_parse(path, buf, size, audio);
	free(buf);
	if (result == WAV_READ) {
		return 0;
	}
	if (result == WAV_BROKEN) {
		return 1;
	}

	// Not a WAV this tool reads: ffmpeg decodes it, and what it writes is one.
	if (ffmpeg_decode(path, work_path, result == WAV_TOO_MANY_CHANNELS) != 0) {
		return 1;
	}
	buf = file_read(work_path, &size);
	if (buf) {
		result = wav_parse(work_path, buf, size, audio);
		free(buf);
		// A file of more than two channels that was not a WAV: decoded again, mixed down.
		if (result == WAV_TOO_MANY_CHANNELS && ffmpeg_decode(path, work_path, 1) == 0) {
			buf = file_read(work_path, &size);
			result = buf ? wav_parse(work_path, buf, size, audio) : WAV_BROKEN;
			free(buf);
		}
	} else {
		result = WAV_BROKEN;
	}
	remove(work_path);
	if (result != WAV_READ) {
		fprintf(stderr, "satasset: %s: what ffmpeg decoded could not be read\n", path);
		return 1;
	}
	return 0;
}

// The modified Bessel function of the first kind, order 0: the Kaiser window's own function, by its series.
static double
bessel_i0(double x)
{
	double sum = 1.0;
	double term = 1.0;

	for (int k = 1; term > sum * BESSEL_EPSILON; k++) {
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
	}
	return sum;
}

// The resampler's kernel for a pair of rates.
typedef struct {
	double cutoff;		// the band's -6 dB point, as a fraction of the input's half rate
	double half_width;	// the window's reach each side, in input samples
	double beta;		// the Kaiser window's shape
	double i0_beta;
	int half;		// taps each side of the centre one
} Kernel;

// Where the band ends. The window's reach is ZERO_CROSSINGS of the sinc at the lower rate, so its length in input
// samples grows when the output is the lower one; the edge's width follows from the length and the attenuation
// (Kaiser), and the -6 dB point is put half an edge inside the lower rate's half, so the edge ends at that half:
// what would fold back is ATTENUATION_DB down.
static void
resample_design(uint32_t in_rate, uint32_t out_rate, Kernel *k)
{
	const double scale = (out_rate < in_rate) ? (double)out_rate / in_rate : 1.0;

	k->half_width = RESAMPLE_ZERO_CROSSINGS / scale;
	k->half = (int)ceil(k->half_width);
	k->beta = KAISER_BETA_SLOPE * (RESAMPLE_ATTENUATION_DB - KAISER_BETA_OFFSET);
	k->i0_beta = bessel_i0(k->beta);
	const double edge = (RESAMPLE_ATTENUATION_DB - KAISER_WIDTH_OFFSET) / (KAISER_WIDTH_SLOPE * 2.0 * k->half_width) / PI;
	k->cutoff = scale - edge / 2.0;
}

// The kernel at t input samples from its centre.
static double
kernel_at(const Kernel *k, double t)
{
	const double r = t / k->half_width;
	if (r <= -1.0 || r >= 1.0) {
		return 0.0;
	}
	const double x = PI * k->cutoff * t;
	const double sinc = (fabs(x) < 1e-9) ? 1.0 : sin(x) / x;
	return k->cutoff * sinc * bessel_i0(k->beta * sqrt(1.0 - r * r)) / k->i0_beta;
}

// One phase's taps: the kernel at each input sample around an output sample that falls frac of a sample past an
// input one, scaled so they add up to 1 and a steady level comes out as it went in.
static void
phase_taps(const Kernel *k, double frac, double *taps)
{
	double sum = 0.0;

	for (int i = -k->half; i <= k->half; i++) {
		taps[i + k->half] = kernel_at(k, i - frac);
		sum += taps[i + k->half];
	}
	for (int i = 0; i <= 2 * k->half; i++) {
		taps[i] /= sum;
	}
}

static uint32_t
gcd32(uint32_t a, uint32_t b)
{
	while (b != 0) {
		const uint32_t t = a % b;
		a = b;
		b = t;
	}
	return a;
}

int
audio_resample(Audio *audio, uint32_t rate)
{
	if (audio->rate == rate || audio->frames == 0) {
		audio->rate = rate;
		return 0;
	}

	Kernel kernel;
	resample_design(audio->rate, rate, &kernel);

	// Output sample n falls at input position n * step_num / step_den: the two rates over their common divisor.
	const uint32_t divisor = gcd32(audio->rate, rate);
	const uint64_t step_num = audio->rate / divisor;
	const uint64_t step_den = rate / divisor;
	const unsigned long out_frames = (unsigned long)(((uint64_t)audio->frames * step_den + step_num - 1) / step_num);
	const int count = 2 * kernel.half + 1;
	const unsigned channels = audio->channels;

	float *out = malloc(((size_t)out_frames * channels + 1) * sizeof(float));
	// Every phase's taps when there are few phases, or one phase's worked out again at each output sample.
	const int tabulated = (step_den <= RESAMPLE_PHASES_MAX && step_den <= out_frames);
	double *table = malloc((size_t)(tabulated ? step_den : 1) * (size_t)count * sizeof(double));
	// Each channel's samples one after the other, so a tap's sample is the next one in memory: 96 and 192 kHz take two
	// and four times the taps of 48 kHz (#17).
	float *planes = malloc(((size_t)audio->frames * channels + 1) * sizeof(float));
	if (!out || !table || !planes) {
		fprintf(stderr, "satasset: out of memory\n");
		free(out);
		free(table);
		free(planes);
		return 1;
	}
	for (unsigned c = 0; c < channels; c++) {
		for (unsigned long f = 0; f < audio->frames; f++) {
			planes[(size_t)c * audio->frames + f] = audio->samples[(size_t)f * channels + c];
		}
	}
	// Nothing reads the interleaved samples from here on: freed now, the copy takes no more memory than they did.
	free(audio->samples);
	audio->samples = NULL;
	if (tabulated) {
		for (uint64_t phase = 0; phase < step_den; phase++) {
			phase_taps(&kernel, (double)phase / (double)step_den, table + (size_t)phase * (size_t)count);
		}
	}

	for (unsigned long n = 0; n < out_frames; n++) {
		const uint64_t position = (uint64_t)n * step_num;
		const int64_t centre = (int64_t)(position / step_den);
		const uint64_t phase = position % step_den;
		const double *taps = table;

		if (tabulated) {
			taps = table + (size_t)phase * (size_t)count;
		} else {
			phase_taps(&kernel, (double)phase / (double)step_den, table);
		}
		// Past either end the sound is silence: the taps there are left out, which adds the others in the same order as
		// a test at each tap did, so the sums are the same numbers (#17).
		const int64_t first = centre - kernel.half;
		const int from = (first < 0) ? (int)-first : 0;
		int to = count;
		if (first + count > (int64_t)audio->frames) {
			to = (int)((int64_t)audio->frames - first);
		}
		// Stereo's two sums in the same pass over the taps: each is still added in its own order, and the processor
		// can work on the two at once.
		if (channels == 2) {
			const float *left = planes;
			const float *right = planes + audio->frames;
			double sum_left = 0.0;
			double sum_right = 0.0;
			for (int i = from; i < to; i++) {
				sum_left += taps[i] * left[first + i];
				sum_right += taps[i] * right[first + i];
			}
			out[(size_t)n * 2] = (float)sum_left;
			out[(size_t)n * 2 + 1] = (float)sum_right;
			continue;
		}
		for (unsigned c = 0; c < channels; c++) {
			const float *plane = planes + (size_t)c * audio->frames;
			double sum = 0.0;
			for (int i = from; i < to; i++) {
				sum += taps[i] * plane[first + i];
			}
			out[(size_t)n * channels + c] = (float)sum;
		}
	}

	free(planes);
	free(table);
	audio->samples = out;
	audio->frames = out_frames;
	audio->rate = rate;
	return 0;
}

void
audio_to_mono(Audio *audio)
{
	if (audio->channels == 1) {
		return;
	}
	for (unsigned long n = 0; n < audio->frames; n++) {
		double sum = 0.0;
		for (unsigned c = 0; c < audio->channels; c++) {
			sum += audio->samples[(size_t)n * audio->channels + c];
		}
		audio->samples[n] = (float)(sum / audio->channels);
	}
	audio->channels = 1;
}

int16_t *
audio_to_pcm16(const Audio *audio, unsigned long *clipped)
{
	const size_t count = (size_t)audio->frames * audio->channels;
	int16_t *pcm = malloc((count + 1) * sizeof(int16_t));

	*clipped = 0;
	if (!pcm) {
		return NULL;
	}
	for (size_t i = 0; i < count; i++) {
		double v = floor(audio->samples[i] * PCM16_SCALE + 0.5);
		if (v > PCM16_MAX) {
			v = PCM16_MAX;
			(*clipped)++;
		} else if (v < PCM16_MIN) {
			v = PCM16_MIN;
			(*clipped)++;
		}
		pcm[i] = (int16_t)v;
	}
	return pcm;
}

static void
put_le16(uint8_t *p, unsigned v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static void
put_le32(uint8_t *p, unsigned long v)
{
	put_le16(p, (unsigned)(v & 0xFFFF));
	put_le16(p + 2, (unsigned)((v >> 16) & 0xFFFF));
}

int
audio_wav_write(const char *path, const int16_t *pcm, unsigned long frames, unsigned channels, uint32_t rate)
{
	const unsigned block = channels * (WAV_OUT_BITS / BYTE_BITS);
	const unsigned long data_size = frames * block;
	uint8_t header[WAV_OUT_HEADER];
	FILE *f = fopen(path, "wb");

	if (!f) {
		return 1;
	}
	memcpy(header, "RIFF", 4);
	put_le32(header + 4, WAV_OUT_HEADER - CHUNK_HEADER_SIZE + data_size);
	memcpy(header + 8, "WAVEfmt ", 8);
	put_le32(header + 16, FMT_MIN_SIZE);
	put_le16(header + 20, WAVE_FORMAT_PCM);
	put_le16(header + 22, channels);
	put_le32(header + 24, rate);
	put_le32(header + 28, (unsigned long)rate * block);
	put_le16(header + 32, block);
	put_le16(header + 34, WAV_OUT_BITS);
	memcpy(header + 36, "data", 4);
	put_le32(header + 40, data_size);
	fwrite(header, 1, sizeof(header), f);
	for (unsigned long i = 0; i < frames * channels; i++) {
		uint8_t sample[2];
		put_le16(sample, (uint16_t)pcm[i]);
		fwrite(sample, 1, sizeof(sample), f);
	}
	return (fclose(f) != 0) ? 1 : 0;
}

void
audio_free(Audio *audio)
{
	free(audio->samples);
	audio->samples = NULL;
	audio->frames = 0;
}
