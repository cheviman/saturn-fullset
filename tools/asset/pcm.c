/**
 *    Name:         pcm.c
 *    Description:  satasset's pcm format (#84): a WAV into the samples an SCSP slot reads, at its own rate or at the
 *                  lowest that keeps it (#974).
 *    Version:      0.4.0
 *    Created:      21-11-2026
 *    Modified:     24-12-2026 (the loop of a WAV that is converted, #986); 22-12-2026 (--channels 1, any sound converted, #50); 22-12-2026 (--rate, --loss, --silence and
 *                  --loop, #974)
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset pcm <input> <output.c> <output.h> <symbol> [--rate <hz>|auto] [--loss <dB>] [--silence <dB>]
 *                        [--loop <first>] [--channels 1]
 *           The WAV must be mono, 8 or 16 bits, 44100 Hz or less (down to 44100 / 256 Hz) and no larger than
 *           sound memory. With --rate it may be faster and larger: what is written is what has to fit.
 *           --rate      the most the samples' rate may be: a WAV above it is resampled down to it. auto takes the
 *                       lowest of the WAV's rate, a half and a quarter of it that loses less than --loss.
 *           --loss      what --rate auto may lose, in dB beside the whole sample (rate.h: -34).
 *           --silence   a sample that plays once ends at the last sample that isn't under this level, in dB under
 *                       full scale. -60 with --rate; without --rate or --silence nothing is cut.
 *           --channels  1: the input may be any sound satasset reads (audio.h: a WAV of any kind, or what ffmpeg
 *                       decodes). A WAV pcm takes as it is stays as it is; anything else is mixed to one channel of
 *                       16 bits, resampled to 44100 Hz if faster and no --rate says otherwise. A WAV with a loop
 *                       (its smpl chunk's) that is converted keeps it, as with --rate: what follows its end is left
 *                       out, and <SYMBOL>_LOOP_START says where it starts (#986).
 *           --loop      the program loops the samples from this one to the last, which is that one again
 *                       (scsp_sound_play_t's loop_start). Without it, the loop is the WAV's own (its smpl chunk's
 *                       first), if it has one.
 *           With none of them the samples are the WAV's as they are, and so is its loop. With any, a looped sample ends at its loop's end,
 *           the loop's first sample there again as a slot reads it (ST-077-R2 p. 38), and its loop is a whole number
 *           of samples, so its pitch is the one it had; or it stays at its rate. One faster than a slot plays goes to
 *           the nearest rate at which its loop is whole (rate.c).
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 *
 *    What it reads: the RIFF chunks, fmt (WAVE_FORMAT_PCM, or WAVE_FORMAT_EXTENSIBLE with the PCM sub-format)
 *    and data, and with those options smpl, the loop; any other chunk is read past. Stereo is refused: a slot plays one
 *    channel (docs/decisions.md).
 *    What it writes (<SYMBOL> the symbol uppercased): <SYMBOL>_RATE, _BITS, _SAMPLES, and the _OCT and _FNS that
 *    play the samples at their rate; const uint16_t or uint8_t <symbol>[<SYMBOL>_SAMPLES], the samples as the
 *    SCSP reads them, for the program to copy into sound memory (an even address for 16 bits, ST-077-R2 p. 37).
 *    With the options, <SYMBOL>_LOOP_START too when the sample loops, and on stdout one line for the author to judge:
 *    the rate in and out, what was lost, and the bytes before and after. _RATE is the rate to the nearest Hz (half of
 *    11025 isn't whole); _OCT and _FNS are worked out from the exact one, so at a half they are the WAV's own, an
 *    octave down.
 *    Its helpers (basename, uppercase, the array's lines) repeat satasset.c's, which are static there; they
 *    write the same text.
 *
 *    Written from the RIFF/WAVE format and the SCSP's manual; no other converter's code was read.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include "audio.h"
#include "pcm.h"
#include "disc.h"
#include "symbol.h"
#include "rate.h"

// The SCSP's output rate: a slot plays a source sample each output sample at OCT 0, FNS 0 (ST-077-R2 p. 10 and
// p. 73, Figure 4.51).
#define SCSP_RATE 44100
// OCT is a 4-bit two's complement field, -8 to 7 (ST-077-R2 p. 73).
#define OCT_MIN (-8)
#define OCT_FIELD_MASK 0xF
// FNS multiplies the rate by (1024 + FNS) / 1024 within an octave; FNS 1024 is the next octave's 0
// (ST-077-R2 p. 73-74).
#define FNS_ONE 1024
// 4 Mbit of sound memory (ST-077-R2 p. 4).
#define SOUND_RAM_BYTES 0x80000
// The RIFF/WAVE format tags: plain PCM, and the extensible form whose sub-format says PCM.
#define WAVE_FORMAT_PCM 1
#define WAVE_FORMAT_EXTENSIBLE 0xFFFE
// WAVE_FORMAT_EXTENSIBLE's PCM sub-format GUID (the RIFF/WAVE format).
static const uint8_t PCM_GUID[16] = {
	0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
	0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71
};
// A RIFF chunk: 4 bytes of id and 4 of little-endian size (the RIFF/WAVE format).
#define CHUNK_HEADER_SIZE 8
// The fmt chunk's fields up to bits a sample, and where the extensible form puts its sub-format (the RIFF/WAVE
// format).
#define FMT_MIN_SIZE 16
#define FMT_EXT_SIZE 40
#define FMT_GUID_OFFSET 24
// A WAV's 8-bit samples are unsigned around 128; the SCSP's are two's complement (ST-077-R2 p. 37, Table 4.13,
// PCM8B = 1), so the top bit flips.
#define PCM8_SIGN 0x80
#define PCM8_SCALE 128.0
#define PCM8_MAX 127
#define PCM8_MIN (-128)
#define PCM16_SCALE 32768.0
// The smpl chunk (the RIFF/WAVE format's sampler chunk): its fields before the loops, where their count is, and each
// loop's record with its type (0 goes forward), its first sample and its last, which plays too.
#define SMPL_HEADER_SIZE 36
#define SMPL_LOOPS_OFFSET 28
#define SMPL_LOOP_SIZE 24
#define SMPL_LOOP_TYPE 4
#define SMPL_LOOP_START 8
#define SMPL_LOOP_END 12
#define SMPL_FORWARD 0
// Values on each line of the generated array.
#define VALUES_PER_LINE 8
// RIFF header: "RIFF", the size, "WAVE" (the RIFF/WAVE format).
#define RIFF_HEADER_SIZE 12
// The most a symbol may hold, this tool's bound.
#define SYMBOL_MAX 256
// The longest path of the converted WAV, this tool's bound, qoa.c's too.
#define PATH_MAX_LENGTH 4096

// What a parsed WAV gives the converter: where its samples start in the file's bytes, how many, and the rate
// and width they are.
typedef struct {
	unsigned long offset;
	unsigned long count;
	unsigned bits;
	uint32_t rate;
	int loops;			// its smpl chunk has a loop:
	uint32_t loop_type;
	uint32_t loop_first, loop_last;	// the loop's samples, both ends played
} Wav;

static void
die_usage(void)
{
	fprintf(stderr, "usage: satasset pcm <input> <output.c> <output.h> <symbol> " RATE_USAGE " [--loop <first>]"
		" [--channels 1]\n");
	exit(2);
}

static void
die_write(const char *path)
{
	fprintf(stderr, "satasset: %s: cannot write\n", path);
	exit(1);
}

static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

static void *
alloc_or_die(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		die_memory();
	}
	return p;
}

// Why an input was refused, on stderr, prefixed with the input's name; the caller returns 1.
static int
fail_input(const char *path, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "satasset: %s: ", path);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	return 1;
}

static const char *
basename_of(const char *path)
{
	const char *p = path;
	const char *last = path;
	while (*p) {
		if (*p == '/' || *p == '\\') {
			last = p + 1;
		}
		p++;
	}
	return last;
}

static void
to_upper(char *s)
{
	while (*s) {
		if (*s >= 'a' && *s <= 'z') {
			*s = (char)(*s - 'a' + 'A');
		}
		s++;
	}
}

// The little-endian fields of a RIFF chunk, read byte by byte: the host may be any endianness (the RIFF/WAVE
// format).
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

// The OCT and FNS that play a source of rate / down Hz at its rate: the octave s below 44100 Hz where the rate
// reaches 44100 Hz again, and FNS the rest rounded half up; FNS 1024 is the next octave's 0
// (ST-077-R2 p. 73-74). 64 bits hold it all: 384 kHz (audio.h) times 44100, 8 octaves up and by FNS's 2048.
static void
pitch_of(uint64_t rate, uint32_t down, unsigned *oct, unsigned *fns)
{
	const uint64_t whole = (uint64_t)SCSP_RATE * down;
	int s = 0;
	uint64_t scaled = rate;
	while (scaled < whole) {
		scaled <<= 1;
		s++;
	}
	uint64_t f = (FNS_ONE * (scaled - whole) * 2 + whole) / (2 * whole);
	if (f == FNS_ONE) {
		s -= 1;
		f = 0;
	}
	*oct = (unsigned)(-s) & OCT_FIELD_MASK;
	*fns = (unsigned)f;
}

void
pcm_pitch_of(uint32_t rate, unsigned *oct, unsigned *fns)
{
	pitch_of(rate, 1, oct, fns);
}

// The first loop of a smpl chunk that has one, its fields at smpl, in wav.
static void
smpl_read(const uint8_t *smpl, Wav *wav)
{
	const uint8_t *loop = smpl + SMPL_HEADER_SIZE;

	wav->loops = 1;
	wav->loop_type = le32(loop + SMPL_LOOP_TYPE);
	wav->loop_first = le32(loop + SMPL_LOOP_START);
	wav->loop_last = le32(loop + SMPL_LOOP_END);
}

// The RIFF chunks of the WAV, up to the samples: the fmt chunk's fields and the data chunk's offset and size,
// each validated as it is read, and the loop of its smpl chunk. lowers: the samples will be resampled, so a rate or a
// size the SCSP doesn't take is no reason to refuse them yet. Returns 0, or 1 with the reason on stderr.
static int
parse_wav(const char *path, const uint8_t *buf, unsigned long size, int lowers, Wav *wav)
{
	if (size < RIFF_HEADER_SIZE || memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
		return fail_input(path, "not a RIFF WAVE file");
	}

	int have_fmt = 0;
	int have_data = 0;
	uint32_t rate = 0;
	unsigned bits = 0;
	unsigned long data_off = 0;
	unsigned long data_size = 0;

	unsigned long off = RIFF_HEADER_SIZE;
	while (off < size) {
		if (size - off < CHUNK_HEADER_SIZE) {
			return fail_input(path, "truncated chunk header");
		}
		char id[5];
		memcpy(id, buf + off, 4);
		id[4] = '\0';
		uint32_t csize = le32(buf + off + 4);
		off += CHUNK_HEADER_SIZE;
		if ((unsigned long)csize > size - off) {
			return fail_input(path, "truncated %.4s chunk", id);
		}
		if (memcmp(id, "fmt ", 4) == 0) {
			if (csize < FMT_MIN_SIZE) {
				return fail_input(path, "fmt chunk too short");
			}
			uint16_t tag = le16(buf + off);
			if (tag == WAVE_FORMAT_EXTENSIBLE) {
				if (csize < FMT_EXT_SIZE ||
				    memcmp(buf + off + FMT_GUID_OFFSET, PCM_GUID, sizeof(PCM_GUID)) != 0) {
					return fail_input(path, "WAVE_FORMAT_EXTENSIBLE with a sub-format other than PCM");
				}
			} else if (tag != WAVE_FORMAT_PCM) {
				return fail_input(path, "format tag 0x%04X is not PCM", (unsigned)tag);
			}
			uint16_t channels = le16(buf + off + 2);
			rate = le32(buf + off + 4);
			uint16_t block_align = le16(buf + off + 12);
			bits = le16(buf + off + 14);
			if (channels != 1) {
				return fail_input(path, "%u channels: an SCSP slot plays one (docs/decisions.md, #84)",
					(unsigned)channels);
			}
			if (bits != 8 && bits != 16) {
				return fail_input(path, "%u bits a sample: the SCSP reads 8 or 16", (unsigned)bits);
			}
			if (block_align != bits / 8) {
				return fail_input(path, "block align %u is not one %u-bit sample",
					(unsigned)block_align, (unsigned)bits);
			}
			if (rate > SCSP_RATE && !lowers) {
				return fail_input(path, "%lu Hz is above the 44100 Hz the SCSP plays: --rate 44100 resamples it",
					(unsigned long)rate);
			}
			// The lowest octave steps 2^OCT_MIN source samples an output sample, with FNS at its least, 0.
			if (((unsigned long)rate << -OCT_MIN) < SCSP_RATE) {
				return fail_input(path, "%lu Hz is below the lowest pitch the SCSP reaches, 44100 / 256 Hz",
					(unsigned long)rate);
			}
			have_fmt = 1;
		} else if (memcmp(id, "data", 4) == 0) {
			data_off = off;
			data_size = csize;
			have_data = 1;
		} else if (memcmp(id, "smpl", 4) == 0 && csize >= SMPL_HEADER_SIZE + SMPL_LOOP_SIZE
			&& le32(buf + off + SMPL_LOOPS_OFFSET) > 0) {
			smpl_read(buf + off, wav);
		}
		off += csize;
		if (csize & 1) {
			off += 1;
		}
	}

	if (!have_fmt) {
		return fail_input(path, "no fmt chunk");
	}
	if (!have_data) {
		return fail_input(path, "no data chunk");
	}
	unsigned long block = bits / 8;
	if (data_size % block != 0) {
		return fail_input(path, "data of %lu bytes is not a whole number of samples", data_size);
	}
	if (data_size == 0) {
		return fail_input(path, "no samples");
	}
	if (data_size > SOUND_RAM_BYTES && !lowers) {
		return fail_input(path, "%lu bytes of samples are more than sound memory's %d",
			data_size, SOUND_RAM_BYTES);
	}

	wav->offset = data_off;
	wav->count = data_size / block;
	wav->bits = bits;
	wav->rate = rate;
	return 0;
}

// Whether buf is a WAV that pcm takes as it is, by its fmt chunk: PCM, one channel, 8 or 16 bits, no faster than a
// slot plays unless lowers. wav gets the loop of its smpl chunk, whatever the rest of it is. Says nothing: what isn't one is
// converted, and parse_wav names what is wrong with one that is.
static int
wav_as_it_is(const uint8_t *buf, unsigned long size, int lowers, Wav *wav)
{
	int ready = 0;

	if (size < RIFF_HEADER_SIZE || memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
		return 0;
	}
	unsigned long off = RIFF_HEADER_SIZE;
	while (off <= size && size - off >= CHUNK_HEADER_SIZE) {
		const uint8_t *id = buf + off;
		const unsigned long csize = le32(buf + off + 4);
		off += CHUNK_HEADER_SIZE;
		if (csize > size - off) {
			break;
		}
		if (memcmp(id, "fmt ", 4) == 0 && csize >= FMT_MIN_SIZE) {
			uint16_t tag = le16(buf + off);
			if (tag == WAVE_FORMAT_EXTENSIBLE && csize >= FMT_EXT_SIZE
				&& memcmp(buf + off + FMT_GUID_OFFSET, PCM_GUID, sizeof(PCM_GUID)) == 0) {
				tag = WAVE_FORMAT_PCM;
			}
			const uint16_t bits = le16(buf + off + 14);
			ready = tag == WAVE_FORMAT_PCM && le16(buf + off + 2) == 1 && (bits == 8 || bits == 16)
				&& (lowers || le32(buf + off + 4) <= SCSP_RATE);
		} else if (memcmp(id, "smpl", 4) == 0 && csize >= SMPL_HEADER_SIZE + SMPL_LOOP_SIZE
			&& le32(buf + off + SMPL_LOOPS_OFFSET) > 0) {
			smpl_read(buf + off, wav);
		}
		off += csize + (csize & 1);
	}
	return ready;
}

// The whole of path in memory, or NULL with the reason on stderr.
static uint8_t *
input_read(const char *path, unsigned long *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		fail_input(path, "cannot read");
		return NULL;
	}
	long end = -1;
	if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		fail_input(path, "cannot read");
		return NULL;
	}
	*size = (unsigned long)end;
	uint8_t *buf = alloc_or_die(*size ? *size : 1, 1);
	if (*size > 0 && fread(buf, 1, *size, f) != *size) {
		free(buf);
		buf = NULL;
		fail_input(path, "cannot read");
	}
	fclose(f);
	return buf;
}

// --channels 1 (#50): path as a mono 16-bit WAV written at work_path, at its own rate, or at the SCSP's when it is
// faster and nothing else (lowers) brings it down. Returns 0, or 1 with the reason on stderr.
static int
wav_convert(const char *path, const char *work_path, int lowers)
{
	Audio audio;

	if (audio_read(path, work_path, &audio) != 0) {
		return 1;
	}
	if (audio.frames == 0) {
		audio_free(&audio);
		return fail_input(path, "no sound in it");
	}
	const uint32_t source_rate = audio.rate;
	const unsigned source_channels = audio.channels;
	audio_to_mono(&audio);
	if (!lowers && audio.rate > SCSP_RATE && audio_resample(&audio, SCSP_RATE) != 0) {
		audio_free(&audio);
		return 1;
	}
	unsigned long clipped = 0;
	int16_t *pcm = audio_to_pcm16(&audio, &clipped);
	if (!pcm) {
		die_memory();
	}
	if (clipped != 0) {
		fprintf(stderr, "satasset: %s: warning: %lu samples past full scale were held at it\n", path, clipped);
	}
	const int failed = audio_wav_write(work_path, pcm, audio.frames, 1, audio.rate);
	if (!failed) {
		printf("satasset: %s: converted to mono 16 bits at %lu Hz (from %lu Hz, %u channel%s)\n", basename_of(path),
			(unsigned long)audio.rate, (unsigned long)source_rate, source_channels, (source_channels == 1) ? "" : "s");
	}
	free(pcm);
	audio_free(&audio);
	return failed ? fail_input(path, "cannot write %s", work_path) : 0;
}

// The body of the generated array: 8 values a line, each line starting with a tab, ", " between them. 16-bit
// samples are the WAV's little-endian two's complement as a word: the SCSP reads 16-bit two's complement
// (ST-077-R2 p. 37, Table 4.13, PCM8B = 0), and the word goes to the target's compiler, whose SH-2 is
// big-endian, so it lands high byte first, the order the 16-bit sound memory word has for the big-endian 68000.
//? The manual states no byte order for samples in words: this is the bus's order (htmlsaturn's scsp.js reads
//  the word high byte first), not a sentence of the manual.
static void
print_values_16(FILE *f, const uint8_t *data, unsigned long count)
{
	for (unsigned long i = 0; i < count; i++) {
		uint16_t v = le16(data + 2 * i);
		if (i % VALUES_PER_LINE == 0) {
			if (i > 0) {
				fprintf(f, ",\n");
			}
			fprintf(f, "\t");
		} else {
			fprintf(f, ", ");
		}
		fprintf(f, "0x%04X", (unsigned)v);
	}
}

// The same for 8-bit samples: the WAV's are unsigned around 128 (the RIFF/WAVE format), the SCSP's two's
// complement (ST-077-R2 p. 37, Table 4.13, PCM8B = 1), so the top bit flips.
static void
print_values_8(FILE *f, const uint8_t *data, unsigned long count)
{
	for (unsigned long i = 0; i < count; i++) {
		uint8_t v = (uint8_t)(data[i] ^ PCM8_SIGN);
		if (i % VALUES_PER_LINE == 0) {
			if (i > 0) {
				fprintf(f, ",\n");
			}
			fprintf(f, "\t");
		} else {
			fprintf(f, ", ");
		}
		fprintf(f, "0x%02X", (unsigned)v);
	}
}

// A number the whole of text is, from 0 to a 32-bit count. Returns 0, or 1 when it isn't one.
static int
sample_number(const char *text, uint32_t *value)
{
	char *end;
	const double number = strtod(text, &end);

	if (end == text || *end != '\0' || !(number >= 0.0 && number < (double)RATE_NO_LOOP)
		|| number != (double)(uint32_t)number) {
		return 1;
	}
	*value = (uint32_t)number;
	return 0;
}

// What the options left of the WAV's samples (#974).
typedef struct {
	uint8_t *data;			// malloc'd: as the WAV's data chunk has them
	unsigned long count;
	uint32_t up, down;		// their rate is up / down of the WAV's
	uint32_t loop;			// the loop's first sample, or RATE_NO_LOOP
	char text[RATE_TEXT_MAX];	// what was done (rate_describe)
} Lowered;

// The WAV's samples lowered as the options say; loop is --loop's, or RATE_NO_LOOP for the WAV's own. Returns 0, or 1 with
// the reason on stderr.
static int
wav_lower(const char *path, const uint8_t *data, const Wav *wav, const RateOptions *options, uint32_t loop, Lowered *lowered)
{
	RateSample sample;
	RateResult result;

	if (wav->count >= RATE_NO_LOOP) {
		return fail_input(path, "%lu samples are more than this tool lowers", wav->count);
	}
	sample.count = (uint32_t)wav->count;
	sample.loop = RATE_NO_LOOP;
	sample.rate = wav->rate;
	sample.ceiling = SCSP_RATE;
	// The lowest octave, with FNS at its least, 0 (ST-077-R2 p. 73).
	sample.slowest = (double)SCSP_RATE / (1 << -OCT_MIN) / wav->rate;
	if (loop != RATE_NO_LOOP) {
		// The last sample is the loop's first again: the loop ends before it.
		if (loop + 1 >= sample.count) {
			return fail_input(path, "--loop %lu: the loop needs two samples at least, and the last of %lu is its first again",
				(unsigned long)loop, wav->count);
		}
		sample.loop = loop;
		sample.count--;
	} else if (wav->loops) {
		if (wav->loop_type != SMPL_FORWARD) {
			return fail_input(path, "its loop (smpl chunk) doesn't go forward: Janus's driver plays no other");
		}
		if (wav->loop_first > wav->loop_last || wav->loop_last >= wav->count) {
			return fail_input(path, "its loop (smpl chunk), samples %lu to %lu, isn't in its %lu samples",
				(unsigned long)wav->loop_first, (unsigned long)wav->loop_last, wav->count);
		}
		sample.loop = wav->loop_first;
		sample.count = wav->loop_last + 1;
	}

	float *samples = alloc_or_die(wav->count, sizeof(float));
	for (unsigned long i = 0; i < wav->count; i++) {
		samples[i] = (float)((wav->bits == 16) ? (int16_t)le16(data + 2 * i) / PCM16_SCALE
			: (data[i] - PCM8_SIGN) / PCM8_SCALE);
	}
	sample.samples = samples;
	if (rate_lower(path, options, &sample, &result) != 0) {
		free(samples);
		return 1;
	}
	rate_describe(options, &sample, &result, lowered->text);
	free(samples);

	unsigned long clipped = 0;
	lowered->count = result.count;
	lowered->loop = result.loop;
	lowered->up = result.up;
	lowered->down = result.down;
	lowered->data = alloc_or_die(result.count, wav->bits / 8);
	const double scale = (wav->bits == 16) ? PCM16_SCALE : PCM8_SCALE;
	const int most = (wav->bits == 16) ? INT16_MAX : PCM8_MAX;
	const int least = (wav->bits == 16) ? INT16_MIN : PCM8_MIN;
	for (uint32_t i = 0; i < result.count; i++) {
		double value = floor(result.samples[i] * scale + 0.5);
		if (value > most || value < least) {
			value = (value > most) ? most : least;
			clipped++;
		}
		if (wav->bits == 16) {
			const uint16_t word = (uint16_t)(int)value;
			lowered->data[2 * (size_t)i] = (uint8_t)word;
			lowered->data[2 * (size_t)i + 1] = (uint8_t)(word >> 8);
		} else {
			lowered->data[i] = (uint8_t)((int)value + PCM8_SIGN);
		}
	}
	free(result.samples);
	if (clipped != 0) {
		fprintf(stderr, "satasset: %s: warning: %lu samples past full scale were held at it\n", path, clipped);
	}
	return 0;
}

static FILE *
open_or_die(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		die_write(path);
	}
	return f;
}

static void
close_or_die(FILE *f, const char *path)
{
	if (fclose(f) != 0) {
		die_write(path);
	}
}

int
pcm_main(int argc, char **argv)
{
	if (argc < 6) {
		die_usage();
	}
	RateOptions options;
	uint32_t loop = RATE_NO_LOOP;
	int any_sound = 0;
	rate_options_init(&options);
	for (int i = 6; i < argc; i++) {
		const int taken = rate_option_take(argc, argv, &i, &options);
		if (taken < 0) {
			die_usage();
		}
		if (taken) {
			continue;
		}
		if (strcmp(argv[i], "--channels") == 0) {
			if (i + 1 >= argc || strcmp(argv[++i], "1") != 0) {
				fprintf(stderr, "satasset: --channels: pcm takes 1, an SCSP slot plays one (docs/decisions.md, #84)\n");
				die_usage();
			}
			any_sound = 1;
			continue;
		}
		if (strcmp(argv[i], "--loop") != 0) {
			fprintf(stderr, "satasset: '%s' is not an option of pcm\n", argv[i]);
			die_usage();
		}
		if (i + 1 >= argc || sample_number(argv[++i], &loop) != 0) {
			fprintf(stderr, "satasset: --loop needs the loop's first sample, counted from 0\n");
			die_usage();
		}
	}
	if (rate_options_check(&options) != 0) {
		die_usage();
	}
	int lowering = options.lowers || options.cuts;
	if (loop != RATE_NO_LOOP && !lowering) {
		fprintf(stderr, "satasset: --loop is for --rate and --silence: without them the samples are the WAV's as they are\n");
		die_usage();
	}
	const char *in_path = argv[2];
	const char *out_c = argv[3];
	const char *out_h = argv[4];
	const char *symbol = argv[5];

	if (symbol_refused(symbol)) {
		exit(2);
	}
	if (strlen(symbol) >= SYMBOL_MAX) {
		fprintf(stderr, "satasset: '%s': symbol too long\n", symbol);
		return 1;
	}

	unsigned long size = 0;
	uint8_t *buf = input_read(in_path, &size);
	if (!buf) {
		return 1;
	}
	// Zeroed: parse_wav fills it whenever it returns 0, which GCC's -Wmaybe-uninitialized can't follow.
	Wav wav;
	memset(&wav, 0, sizeof(wav));
	// Whether a rate past the slot's is left for wav_lower, which moves the loop with it (#986).
	int lowers = options.lowers || loop != RATE_NO_LOOP;
	if (any_sound && !wav_as_it_is(buf, size, lowers, &wav)) {
		free(buf);
		// The conversion is at the sound's own rate then, where its loop's samples are the ones the smpl chunk counts.
		if (wav.loops) {
			lowers = 1;
			lowering = 1;
		}
		// What is converted goes beside the output, in the build's folder, and is removed once read.
		char work_path[PATH_MAX_LENGTH];
		if (snprintf(work_path, sizeof(work_path), "%s.converted.wav", out_c) >= (int)sizeof(work_path)) {
			return fail_input(in_path, "the path is too long");
		}
		if (wav_convert(in_path, work_path, lowers) != 0) {
			return 1;
		}
		buf = input_read(work_path, &size);
		remove(work_path);
		if (!buf) {
			return 1;
		}
	}

	if (parse_wav(in_path, buf, size, lowers, &wav) != 0) {
		free(buf);
		return 1;
	}

	const uint8_t *data = buf + wav.offset;
	const unsigned long bytes_before = wav.count * (wav.bits / 8);
	Lowered lowered;
	memset(&lowered, 0, sizeof(lowered));
	lowered.up = 1;
	lowered.down = 1;
	lowered.loop = RATE_NO_LOOP;
	if (lowering) {
		if (wav_lower(in_path, data, &wav, &options, loop, &lowered) != 0) {
			free(buf);
			return 1;
		}
		data = lowered.data;
		wav.count = lowered.count;
		if (wav.count * (wav.bits / 8) > SOUND_RAM_BYTES) {
			fail_input(in_path, "%s: %lu bytes of samples are more than sound memory's %d", lowered.text,
				wav.count * (wav.bits / 8), SOUND_RAM_BYTES);
			free(lowered.data);
			free(buf);
			return 1;
		}
	}

	unsigned oct, fns;
	pitch_of((uint64_t)wav.rate * lowered.up, lowered.down, &oct, &fns);
	const unsigned long rate = (unsigned long)(((uint64_t)wav.rate * lowered.up * 2 + lowered.down) / (2 * (uint64_t)lowered.down));

	char upper[SYMBOL_MAX + 16];
	snprintf(upper, sizeof(upper), "%s", symbol);
	to_upper(upper);

	const char *in_base = basename_of(in_path);
	const char *h_base = basename_of(out_h);
	const char *ctype = (wav.bits == 16) ? "uint16_t" : "uint8_t";

	FILE *fh = open_or_die(out_h);
	fprintf(fh, "/* Generated by satasset from %s (pcm): the build writes it again, do not edit. */\n", in_base);
	fprintf(fh, "#ifndef SATASSET_%s_H\n", upper);
	fprintf(fh, "#define SATASSET_%s_H\n", upper);
	fprintf(fh, "\n");
	fprintf(fh, "#include <stdint.h>\n");
	fprintf(fh, "\n");
	fprintf(fh, "#define %s_RATE %lu\n", upper, rate);
	fprintf(fh, "#define %s_BITS %u\n", upper, wav.bits);
	fprintf(fh, "#define %s_SAMPLES %lu\n", upper, wav.count);
	fprintf(fh, "#define %s_OCT 0x%X\n", upper, oct);
	fprintf(fh, "#define %s_FNS %u\n", upper, fns);
	if (lowered.loop != RATE_NO_LOOP) {
		fprintf(fh, "#define %s_LOOP_START %lu\n", upper, (unsigned long)lowered.loop);
	}
	fprintf(fh, "\n");
	if (disc_asked) {
		// The samples as print_values_16 and print_values_8 give them to the compiler, for the disc (#913).
		disc_array(NULL, ctype, 0);
		for (unsigned long i = 0; i < wav.count; i++) {
			if (wav.bits == 16) {
				disc_value(le16(data + 2 * i), 2);
			} else {
				disc_value((uint8_t)(data[i] ^ PCM8_SIGN), 1);
			}
		}
		disc_declare(fh, symbol, upper);
	} else {
		fprintf(fh, "extern const %s %s[%s_SAMPLES];\n", ctype, symbol, upper);
	}
	fprintf(fh, "\n");
	fprintf(fh, "#endif\n");
	close_or_die(fh, out_h);

	if (disc_asked) {
		if (disc_write(out_c)) {
			return 1;
		}
	} else {
		FILE *fc = open_or_die(out_c);
		fprintf(fc, "/* Generated by satasset from %s (pcm): the build writes it again, do not edit. */\n", in_base);
		fprintf(fc, "#include \"%s\"\n", h_base);
		fprintf(fc, "\n");
		fprintf(fc, "const %s %s[%s_SAMPLES] __attribute__((aligned(4))) = {\n", ctype, symbol, upper);
		if (wav.bits == 16) {
			print_values_16(fc, data, wav.count);
		} else {
			print_values_8(fc, data, wav.count);
		}
		fprintf(fc, ",\n");
		fprintf(fc, "};\n");
		close_or_die(fc, out_c);
	}

	if (lowering) {
		printf("satasset: %s: pcm, %s, %lu bytes (from %lu)\n", in_base, lowered.text, wav.count * (wav.bits / 8),
			bytes_before);
	}
	free(lowered.data);
	free(buf);
	return 0;
}
