/**
 *    Name:         satpack.c
 *    Description:  Compresses a file for the disc in one of the formats issue #34 measures, with each format's own
 *                  host encoder, and decodes the stream back with the SDK's libbcl decoders before writing it.
 *                  Encoders: libbcl's four from sdk/janus/tools/bcl (Marcus Geelnard's RLE, LZ77, Huffman, zlib
 *                  licence; fuzziqer's PRS, no licence written), LZ4 1.10.0's HC compressor (BSD-2-Clause,
 *                  tools/third_party/lz4), LZSA 1.4.1's compressor (zlib, tools/third_party/lzsa).
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     21-12-2026 (0.3.0: satpack overlay, an overlay's file, #905); 29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satpack <format> <input> <output>
 *           <format> is one of: rle, lz77, huffman, prs, lz4, lzsa2: the stream alone.
 *           satpack file <input> <output>
 *           the packed file fs_load() reads (#34): fs_pack.h's header, then the stream in FS_PACK_FORMAT, the one
 *           format fs_pack.h names; what saturn_add_disc's COMPRESSED runs.
 *           satpack overlay <image> <build-id note> <output>
 *           an overlay's file, which overlay_load() reads (#905): the overlay's section from the program's link,
 *           its header's size, build id and CRC written in (overlay_file.h); what saturn.cmake's overlays run.
 *    Exit: 0 written, 1 the input could not be read/compressed/verified or the output not written, 2 a usage error.
 *
 *    The first draft of this file was the local worker's, reviewed.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bcl.h"
#include "bcl_encode.h"
#include "fs_pack.h"
#include "lz4hc.h"
#include "lib.h"
#include "overlay_file.h"

// The largest input this tool takes: 16 MiB. A Saturn disc's data tracks and the VRAM a game fills are far below
// this; a bigger file is a mistake in the arguments.
#define MAX_INPUT_SIZE (16 * 1024 * 1024)
// The extra bytes on the output buffer beyond in_size * 2: PRS writes a control bit for every literal byte (9/8 of
// the input) and LZ4_compressBound is in_size + in_size / 255 + 16, both within it. //? RLE, LZ77 and Huffman give
// no bound in their files (bcl_encode.h); an encoder past it would write past out, and none takes its size.
#define OUT_EXTRA 1024
// The bytes past the decoded data that must stay untouched: a decoder that writes past the file's size changes
// them. LZ4's and LZSA2's take the size and must not; libbcl's other four take none, and this is their check.
#define GUARD_SIZE 64
// The byte the guard is filled with, as the disc's test fills its own (sdk/tests/compress/compress_test.h).
#define GUARD_BYTE 0xA5
// The LZ77 window: the value sdk/janus/tools/bcl/lz.c passed (2147483648): the whole input is the window.
#define LZ77_MAX_OFFSET 0x80000000u

// The common signatures of the table's functions.
typedef size_t (*EncodeFunc)(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity);
typedef int (*DecodeFunc)(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size);

// The formats this tool writes: their name, their host encoder and the SDK's decoder, and their FS_PACK_FORMAT_
// value when a packed file may hold them (0 when not: their decoders take no output size, fs_pack.h).
typedef struct {
	const char *name;
	EncodeFunc encode;
	DecodeFunc decode;
	uint8_t pack_format;
} Format;

// The encoders.

static size_t
encode_rle(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	(void)out_capacity;
	// bcl_rle_compress takes a size_t in_size and returns the bytes written, 0 on failure (bcl_encode.h).
	return (size_t)bcl_rle_compress(in, out, in_size);
}

static size_t
encode_lz77(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	(void)out_capacity;
	// bcl_lz_compress takes a uint32_t in_size and a max_offset; the whole input is the window (LZ77_MAX_OFFSET).
	return (size_t)bcl_lz_compress(in, out, (uint32_t)in_size, LZ77_MAX_OFFSET);
}

static size_t
encode_huffman(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	(void)out_capacity;
	// bcl_huffman_compress takes a uint32_t in_size and returns the bytes written, 0 on failure (bcl_encode.h).
	return (size_t)bcl_huffman_compress(in, out, (uint32_t)in_size);
}

static size_t
encode_prs(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	(void)out_capacity;
	// bcl_prs_compress takes a uint32_t size and returns the bytes written (bcl_encode.h).
	return (size_t)bcl_prs_compress(in, out, (uint32_t)in_size);
}

static size_t
encode_lz4(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	// LZ4_compress_HC takes int sizes and the compression level; CLEVEL_MAX is the strongest (lz4hc.h).
	int result = LZ4_compress_HC((const char *)in, (char *)out, (int)in_size, (int)out_capacity,
	    LZ4HC_CLEVEL_MAX);
	return result > 0 ? (size_t)result : 0;
}

static size_t
encode_lzsa2(uint8_t *in, size_t in_size, uint8_t *out, size_t out_capacity)
{
	// LZSA's own command line defaults: favour the ratio and the minimum match chosen by the compressor (0),
	// format version 2 (lzsa.c: nOptions OPT_FAVOR_RATIO, nMinMatchSize 0).
	size_t result = lzsa_compress_inmem(in, out, in_size, out_capacity, LZSA_FLAG_FAVOR_RATIO, 0, 2);
	// lzsa_compress_inmem returns (size_t)-1 on error; 0 is not a valid compressed size.
	return (result == (size_t)-1 || result == 0) ? 0 : result;
}

// The decoders.

static int
decode_rle(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	(void)out_size;
	// bcl_rle_decompress takes a uint32_t in_size and returns void (bcl.h).
	bcl_rle_decompress(stream, out, (uint32_t)stream_size);
	return (int)out_size;
}

static int
decode_lz77(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	(void)out_size;
	// bcl_lz_decompress takes a uint32_t in_size and returns void (bcl.h).
	bcl_lz_decompress(stream, out, (uint32_t)stream_size);
	return (int)out_size;
}

static int
decode_huffman(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	// bcl_huffman_decompress takes uint32_t sizes and returns void (bcl.h).
	bcl_huffman_decompress(stream, out, (uint32_t)stream_size, (uint32_t)out_size);
	return (int)out_size;
}

static int
decode_prs(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	(void)stream_size;
	(void)out_size;
	// bcl_prs_decompress takes void * and returns void (bcl.h).
	bcl_prs_decompress(stream, out);
	return (int)out_size;
}

static int
decode_lz4(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	// bcl_lz4_decompress returns the bytes written or -1 (bcl.h).
	return (int)bcl_lz4_decompress(stream, out, (uint32_t)stream_size, (uint32_t)out_size);
}

static int
decode_lzsa2(uint8_t *stream, size_t stream_size, uint8_t *out, size_t out_size)
{
	// bcl_lzsa2_decompress returns the bytes written or -1 (bcl.h).
	return (int)bcl_lzsa2_decompress(stream, out, (uint32_t)stream_size, (uint32_t)out_size);
}

static const Format FORMATS[] = {
	{ "rle", encode_rle, decode_rle, 0 },
	{ "lz77", encode_lz77, decode_lz77, 0 },
	{ "huffman", encode_huffman, decode_huffman, 0 },
	{ "prs", encode_prs, decode_prs, 0 },
	{ "lz4", encode_lz4, decode_lz4, FS_PACK_FORMAT_LZ4 },
	{ "lzsa2", encode_lzsa2, decode_lzsa2, FS_PACK_FORMAT_LZSA2 },
};

// The packed file's stream CRC (fs_pack.h): Janus's crc_calculate (libc/crc/crc.c, pycrc's table of the
// polynomial 0x07, initial 0, not reflected, no final XOR), bit by bit. Not that file compiled here: its crc.h
// takes <sys/cdefs.h>, which MSVC has not. fs_load() checks it with crc_calculate on every file it loads, so the
// fs_load test's corpus is where the two are seen to agree.
#define CRC8_POLYNOMIAL 0x07

static uint8_t
crc8(const uint8_t *buffer, size_t size)
{
	uint8_t crc = 0;

	for (size_t i = 0; i < size; i++) {
		crc ^= buffer[i];
		for (int bit = 0; bit < 8; bit++) {
			crc = (uint8_t)((crc & 0x80) ? ((crc << 1) ^ CRC8_POLYNOMIAL) : (crc << 1));
		}
	}
	return crc;
}

// A big-endian word into a packed file's header, byte by byte.
static void
word_put(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24);
	p[1] = (uint8_t)(value >> 16);
	p[2] = (uint8_t)(value >> 8);
	p[3] = (uint8_t)value;
}

static void
die_usage(void)
{
	fprintf(stderr, "usage: satpack <format> <input> <output>\n       satpack file <input> <output>\n"
	    "       satpack overlay <image> <build-id note> <output>\n");
	exit(2);
}

static void
die(const char *input, const char *what)
{
	fprintf(stderr, "satpack: %s: %s\n", input, what);
	exit(1);
}

static uint8_t *
read_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		die(path, "cannot read");
	}
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		die(path, "cannot read");
	}
	long len = ftell(f);
	if (len < 0) {
		fclose(f);
		die(path, "cannot read");
	}
	if (len == 0) {
		fclose(f);
		die(path, "empty input");
	}
	if ((size_t)len > MAX_INPUT_SIZE) {
		fclose(f);
		die(path, "input too large");
	}
	if (fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		die(path, "cannot read");
	}
	uint8_t *buf = malloc((size_t)len);
	if (!buf) {
		fclose(f);
		die(path, "out of memory");
	}
	if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
		free(buf);
		fclose(f);
		die(path, "cannot read");
	}
	fclose(f);
	*size = (size_t)len;
	return buf;
}

// The note ld writes with --build-id=sha1 (the ELF specification's note: its name's size, its descriptor's size and
// its type, then the name and the descriptor, each padded to 4): name "GNU" with its NUL, type NT_GNU_BUILD_ID (3),
// 20 bytes of SHA-1. Read here as the build's objcopy -O binary -j .note.gnu.build-id writes it.
#define NOTE_GNU_NAME_SIZE	4
#define NOTE_GNU_BUILD_ID	3

// A big-endian word of a note or a header, read byte by byte.
static uint32_t
word_get(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

// satpack overlay (#905): an overlay's section as objcopy -O binary wrote it from the program's link, with the header
// the linker script began it with (overlay_file.h: the magic, the version and the index, the rest zero), becomes the
// file overlay_load() reads: the size, the link's build id and the CRC-8 of what follows the header written in. An
// image that isn't such a header's, or a note that isn't a 20-byte GNU build id, is refused: a file the loader
// would refuse at every load is a build's error.
static int
overlay_main(const char *image_path, const char *note_path, const char *output_path)
{
	size_t size;
	uint8_t *image = read_file(image_path, &size);

	if (size <= OVERLAY_FILE_HEADER_SIZE) {
		die(image_path, "smaller than an overlay's header and one byte");
	}
	if ((word_get(&image[OVERLAY_FILE_OFFSET_MAGIC]) != OVERLAY_FILE_MAGIC) ||
	    (image[OVERLAY_FILE_OFFSET_VERSION] != OVERLAY_FILE_VERSION)) {
		die(image_path, "no overlay header of this version at its start (overlay_file.h): not an overlay's section");
	}
	// What the link leaves to this tool is zero: one that isn't was written already, or isn't the link's.
	for (size_t i = OVERLAY_FILE_OFFSET_CRC; i < OVERLAY_FILE_HEADER_SIZE; i++) {
		if (image[i] != 0) {
			die(image_path, "its header's CRC, size or build id is already written");
		}
	}

	size_t note_size;
	uint8_t *note = read_file(note_path, &note_size);

	if ((note_size != OVERLAY_FILE_NOTE_ID_OFFSET + OVERLAY_FILE_BUILD_ID_SIZE) ||
	    (word_get(&note[0]) != NOTE_GNU_NAME_SIZE) || (word_get(&note[4]) != OVERLAY_FILE_BUILD_ID_SIZE) ||
	    (word_get(&note[8]) != NOTE_GNU_BUILD_ID) || (memcmp(&note[12], "GNU", NOTE_GNU_NAME_SIZE) != 0)) {
		die(note_path, "not a GNU build-id note of 20 bytes (ld --build-id=sha1)");
	}

	// MAX_INPUT_SIZE keeps the size in its 32-bit word.
	image[OVERLAY_FILE_OFFSET_CRC] = crc8(&image[OVERLAY_FILE_HEADER_SIZE], size - OVERLAY_FILE_HEADER_SIZE);
	word_put(&image[OVERLAY_FILE_OFFSET_SIZE], (uint32_t)size);
	memcpy(&image[OVERLAY_FILE_OFFSET_BUILD_ID], &note[OVERLAY_FILE_NOTE_ID_OFFSET], OVERLAY_FILE_BUILD_ID_SIZE);

	FILE *of = fopen(output_path, "wb");
	if (!of) {
		die(output_path, "cannot write");
	}
	if ((fwrite(image, 1, size, of) != size) || (fclose(of) != 0)) {
		die(output_path, "cannot write");
	}

	free(image);
	free(note);
	return 0;
}

int
main(int argc, char **argv)
{
	if ((argc == 5) && (strcmp(argv[1], "overlay") == 0)) {
		return overlay_main(argv[2], argv[3], argv[4]);
	}
	if (argc != 4) {
		die_usage();
	}
	const char *format_name = argv[1];
	const char *input_path = argv[2];
	const char *output_path = argv[3];

	// "file": the format FS_PACK_FORMAT names, behind its header.
	const int packed = (strcmp(format_name, "file") == 0);
	const Format *format = NULL;
	for (size_t i = 0; i < sizeof(FORMATS) / sizeof(FORMATS[0]); i++) {
		if (packed ? (FORMATS[i].pack_format == FS_PACK_FORMAT) : (strcmp(FORMATS[i].name, format_name) == 0)) {
			format = &FORMATS[i];
			break;
		}
	}
	if (!format) {
		die_usage();
	}

	size_t in_size;
	uint8_t *in = read_file(input_path, &in_size);

	size_t out_capacity = in_size * 2 + OUT_EXTRA;
	// Zeroed: libbcl's Huffman writes only the bits it uses, so its last byte's other bits are whatever the buffer
	// held, which malloc doesn't fix (a 32-byte map8 came out ...DF1D on Linux and ...DF01 on Windows, 29-11-2026).
	uint8_t *out = calloc(out_capacity, 1);
	if (!out) {
		free(in);
		die(input_path, "out of memory");
	}

	size_t stream_size = format->encode(in, in_size, out, out_capacity);
	if (stream_size == 0) {
		free(in);
		free(out);
		die(input_path, "compression failed");
	}

	size_t check_capacity = in_size + GUARD_SIZE;
	uint8_t *check = malloc(check_capacity);
	if (!check) {
		free(in);
		free(out);
		die(input_path, "out of memory");
	}
	memset(check, GUARD_BYTE, check_capacity);

	int decoded_size = format->decode(out, stream_size, check, in_size);
	int ok = 1;
	const char *reason = NULL;

	if (decoded_size < 0) {
		ok = 0;
		reason = "decoder error";
	} else {
		// (a) the first in_size bytes equal the input.
		if (memcmp(in, check, in_size) != 0) {
			ok = 0;
			reason = "data mismatch";
		}
		// (b) the GUARD_SIZE bytes after it are still all GUARD_BYTE.
		if (ok) {
			for (size_t i = 0; i < GUARD_SIZE; i++) {
				if (check[in_size + i] != GUARD_BYTE) {
					ok = 0;
					reason = "guard overrun";
					break;
				}
			}
		}
		// (c) for lz4 and lzsa2, the returned size equals in_size.
		if (ok && (strcmp(format->name, "lz4") == 0 || strcmp(format->name, "lzsa2") == 0)) {
			if ((size_t)decoded_size != in_size) {
				ok = 0;
				reason = "size mismatch";
			}
		}
	}

	if (!ok) {
		free(in);
		free(out);
		free(check);
		fprintf(stderr, "satpack: %s: %s stream does not decode back to the input (%s)\n", input_path,
		    format->name, reason);
		exit(1);
	}

	// The packed file's header (fs_pack.h); MAX_INPUT_SIZE keeps both sizes in its 32-bit words.
	uint8_t header[FS_PACK_HEADER_SIZE] = { 0 };
	header[FS_PACK_OFFSET_MAGIC + 0] = FS_PACK_MAGIC_0;
	header[FS_PACK_OFFSET_MAGIC + 1] = FS_PACK_MAGIC_1;
	header[FS_PACK_OFFSET_MAGIC + 2] = FS_PACK_MAGIC_2;
	header[FS_PACK_OFFSET_VERSION] = FS_PACK_VERSION;
	header[FS_PACK_OFFSET_FORMAT] = format->pack_format;
	header[FS_PACK_OFFSET_CRC] = crc8(out, stream_size);
	word_put(&header[FS_PACK_OFFSET_SIZE], (uint32_t)in_size);
	word_put(&header[FS_PACK_OFFSET_STREAM_SIZE], (uint32_t)stream_size);

	FILE *of = fopen(output_path, "wb");
	if (!of) {
		free(in);
		free(out);
		free(check);
		die(output_path, "cannot write");
	}
	if ((packed && fwrite(header, 1, sizeof(header), of) != sizeof(header)) ||
	    fwrite(out, 1, stream_size, of) != stream_size) {
		fclose(of);
		free(in);
		free(out);
		free(check);
		die(output_path, "cannot write");
	}
	if (fclose(of) != 0) {
		free(in);
		free(out);
		free(check);
		die(output_path, "cannot write");
	}

	free(in);
	free(out);
	free(check);
	return 0;
}
