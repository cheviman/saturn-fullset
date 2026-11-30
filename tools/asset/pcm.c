/**
 *    Name:         pcm.c
 *    Description:  satasset's pcm format (#84): a WAV into the samples an SCSP slot reads.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset pcm <input.wav> <output.c> <output.h> <symbol>
 *           The WAV must be mono, 8 or 16 bits, 44100 Hz or less (down to 44100 / 256 Hz) and no larger than
 *           sound memory.
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 *
 *    What it reads: the RIFF chunks, fmt (WAVE_FORMAT_PCM, or WAVE_FORMAT_EXTENSIBLE with the PCM sub-format)
 *    and data; any other chunk is read past. Stereo is refused: a slot plays one channel (docs/decisions.md).
 *    What it writes (<SYMBOL> the symbol uppercased): <SYMBOL>_RATE, _BITS, _SAMPLES, and the _OCT and _FNS that
 *    play the samples at their rate; const uint16_t or uint8_t <symbol>[<SYMBOL>_SAMPLES], the samples as the
 *    SCSP reads them, for the program to copy into sound memory (an even address for 16 bits, ST-077-R2 p. 37).
 *    Its helpers (basename, uppercase, the array's lines) repeat satasset.c's, which are static there; they
 *    write the same text.
 *
 *    Written from the RIFF/WAVE format and the SCSP's manual; no other converter's code was read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include "pcm.h"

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
// Values on each line of the generated array.
#define VALUES_PER_LINE 8
// RIFF header: "RIFF", the size, "WAVE" (the RIFF/WAVE format).
#define RIFF_HEADER_SIZE 12
// The most a symbol may hold, this tool's bound.
#define SYMBOL_MAX 256

// What a parsed WAV gives the converter: where its samples start in the file's bytes, how many, and the rate
// and width they are.
typedef struct {
	unsigned long offset;
	unsigned long count;
	unsigned bits;
	uint32_t rate;
} Wav;

static void
die_usage(void)
{
	fprintf(stderr, "usage: satasset pcm <input.wav> <output.c> <output.h> <symbol>\n");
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

static int
is_c_ident(const char *s)
{
	if (!s || !*s) {
		return 0;
	}
	if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || *s == '_')) {
		return 0;
	}
	s++;
	while (*s) {
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
		      (*s >= '0' && *s <= '9') || *s == '_')) {
			return 0;
		}
		s++;
	}
	return 1;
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

// The OCT and FNS that play a source of this rate at its rate: the octave s below 44100 Hz where the rate
// reaches 44100 Hz again, and FNS the rest rounded half up; FNS 1024 is the next octave's 0
// (ST-077-R2 p. 73-74).
void
pcm_pitch_of(uint32_t rate, unsigned *oct, unsigned *fns)
{
	int s = 0;
	unsigned long scaled = rate;
	while (scaled < SCSP_RATE) {
		scaled <<= 1;
		s++;
	}
	unsigned long f = (FNS_ONE * (scaled - SCSP_RATE) * 2 + SCSP_RATE) / (2 * SCSP_RATE);
	if (f == FNS_ONE) {
		s -= 1;
		f = 0;
	}
	*oct = (unsigned)(-s) & OCT_FIELD_MASK;
	*fns = (unsigned)f;
}

// The RIFF chunks of the WAV, up to the samples: the fmt chunk's fields and the data chunk's offset and size,
// each validated as it is read. Returns 0, or 1 with the reason on stderr.
static int
parse_wav(const char *path, const uint8_t *buf, unsigned long size, Wav *wav)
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
			if (rate > SCSP_RATE) {
				return fail_input(path, "%lu Hz is above the 44100 Hz the SCSP plays", (unsigned long)rate);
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
	if (data_size > SOUND_RAM_BYTES) {
		return fail_input(path, "%lu bytes of samples are more than sound memory's %d",
			data_size, SOUND_RAM_BYTES);
	}

	wav->offset = data_off;
	wav->count = data_size / block;
	wav->bits = bits;
	wav->rate = rate;
	return 0;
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
	if (argc > 6) {
		fprintf(stderr, "satasset: '%s' is not an option of pcm\n", argv[6]);
		die_usage();
	}
	const char *in_path = argv[2];
	const char *out_c = argv[3];
	const char *out_h = argv[4];
	const char *symbol = argv[5];

	if (!is_c_ident(symbol)) {
		fprintf(stderr, "satasset: '%s' is not a C identifier\n", symbol);
		exit(2);
	}
	if (strlen(symbol) >= SYMBOL_MAX) {
		fprintf(stderr, "satasset: '%s': symbol too long\n", symbol);
		return 1;
	}

	FILE *f = fopen(in_path, "rb");
	if (!f) {
		return fail_input(in_path, "cannot read");
	}
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return fail_input(in_path, "cannot read");
	}
	long end = ftell(f);
	if (end < 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return fail_input(in_path, "cannot read");
	}
	unsigned long size = (unsigned long)end;
	uint8_t *buf = alloc_or_die(size ? size : 1, 1);
	if (size > 0 && fread(buf, 1, size, f) != size) {
		free(buf);
		fclose(f);
		return fail_input(in_path, "cannot read");
	}
	fclose(f);

	// Zeroed: parse_wav fills it whenever it returns 0, which GCC's -Wmaybe-uninitialized can't follow.
	Wav wav = { 0, 0, 0, 0 };
	if (parse_wav(in_path, buf, size, &wav) != 0) {
		free(buf);
		return 1;
	}

	unsigned oct, fns;
	pcm_pitch_of(wav.rate, &oct, &fns);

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
	fprintf(fh, "#define %s_RATE %lu\n", upper, (unsigned long)wav.rate);
	fprintf(fh, "#define %s_BITS %u\n", upper, wav.bits);
	fprintf(fh, "#define %s_SAMPLES %lu\n", upper, wav.count);
	fprintf(fh, "#define %s_OCT 0x%X\n", upper, oct);
	fprintf(fh, "#define %s_FNS %u\n", upper, fns);
	fprintf(fh, "\n");
	fprintf(fh, "extern const %s %s[%s_SAMPLES];\n", ctype, symbol, upper);
	fprintf(fh, "\n");
	fprintf(fh, "#endif\n");
	close_or_die(fh, out_h);

	FILE *fc = open_or_die(out_c);
	fprintf(fc, "/* Generated by satasset from %s (pcm): the build writes it again, do not edit. */\n", in_base);
	fprintf(fc, "#include \"%s\"\n", h_base);
	fprintf(fc, "\n");
	fprintf(fc, "const %s %s[%s_SAMPLES] __attribute__((aligned(4))) = {\n", ctype, symbol, upper);
	if (wav.bits == 16) {
		print_values_16(fc, buf + wav.offset, wav.count);
	} else {
		print_values_8(fc, buf + wav.offset, wav.count);
	}
	fprintf(fc, ",\n");
	fprintf(fc, "};\n");
	close_or_die(fc, out_c);

	free(buf);
	return 0;
}
