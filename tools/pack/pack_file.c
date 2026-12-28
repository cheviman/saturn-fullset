/**
 *    Name:         pack_file.c
 *    Description:  A file packed for fs_load() (pack_file.h), out of satpack.c so that the disc maker compiles it too
 *                  (#1101): one source, so a player's packed file is the build's byte for byte.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include "pack_file.h"

#include <stdlib.h>
#include <string.h>

#include "bcl.h"
#include "fs_pack.h"
#include "lz4hc.h"

/* The build's format is LZ4 alone here: the disc maker carries no other compressor. When fs_pack.h names another, its
   encoder and decoder go here, and their sources in disc_maker.cmake. */
#if FS_PACK_FORMAT != FS_PACK_FORMAT_LZ4
#error "pack_file.c packs FS_PACK_FORMAT_LZ4 alone: add FS_PACK_FORMAT's encoder and decoder"
#endif

/* The CRC-8's polynomial (fs_pack.h): x^8 + x^2 + x + 1. */
#define CRC8_POLYNOMIAL 0x07
/* Bytes after the decoded ones that must stay as they were, and what they hold: a decoder that writes past its output
   is caught. */
#define GUARD_SIZE 64
#define GUARD_BYTE 0xA5

/* Not Janus's libc/crc/crc.c compiled here: its crc.h takes <sys/cdefs.h>, which MSVC has not. fs_load() checks it with
   crc_calculate on every file it loads, so the fs_load test's corpus is where the two are seen to agree. */
uint8_t satpack_crc8(const uint8_t *data, size_t size)
{
	uint8_t crc = 0;

	for (size_t i = 0; i < size; i++) {
		crc ^= data[i];
		for (int bit = 0; bit < 8; bit++)
			crc = (uint8_t)((crc & 0x80) ? ((crc << 1) ^ CRC8_POLYNOMIAL) : (crc << 1));
	}
	return crc;
}

/* A big-endian word into a packed file's header, byte by byte. */
static void word_put(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24);
	p[1] = (uint8_t)(value >> 16);
	p[2] = (uint8_t)(value >> 8);
	p[3] = (uint8_t)value;
}

/* The stream decoded back with the SH-2's own decoder: NULL, or what is wrong with it */
static const char *stream_check(const uint8_t *stream, size_t stream_size, const uint8_t *data, size_t size)
{
	uint8_t *const back = malloc(size + GUARD_SIZE);
	const char *wrong = NULL;
	int decoded;

	if (!back)
		return "out of memory";
	memset(back, GUARD_BYTE, size + GUARD_SIZE);
	decoded = (int)bcl_lz4_decompress(stream, back, (uint32_t)stream_size, (uint32_t)size);
	if (decoded < 0)
		wrong = "decoder error";
	else if (memcmp(data, back, size) != 0)
		wrong = "data mismatch";
	for (size_t i = 0; !wrong && i < GUARD_SIZE; i++)
		if (back[size + i] != GUARD_BYTE)
			wrong = "guard overrun";
	if (!wrong && (size_t)decoded != size)
		wrong = "size mismatch";
	free(back);
	return wrong;
}

const char *satpack_file(const uint8_t *data, size_t size, uint8_t **packed, size_t *packed_size)
{
	const char *wrong;
	uint8_t *out;
	int bound, stream_size;

	*packed = NULL;
	*packed_size = 0;
	if (size == 0)
		return "empty input";
	if (size > SATPACK_INPUT_MAX)
		return "input too large";
	bound = LZ4_compressBound((int)size);
	if (!(out = malloc(FS_PACK_HEADER_SIZE + (size_t)bound)))
		return "out of memory";
	memset(out, 0, FS_PACK_HEADER_SIZE);
	/* CLEVEL_MAX is the strongest (lz4hc.h). */
	stream_size = LZ4_compress_HC((const char *)data, (char *)out + FS_PACK_HEADER_SIZE, (int)size, bound,
		LZ4HC_CLEVEL_MAX);
	if (stream_size <= 0) {
		free(out);
		return "compression failed";
	}
	if ((wrong = stream_check(out + FS_PACK_HEADER_SIZE, (size_t)stream_size, data, size)) != NULL) {
		free(out);
		return wrong;
	}
	out[FS_PACK_OFFSET_MAGIC] = FS_PACK_MAGIC_0;
	out[FS_PACK_OFFSET_MAGIC + 1] = FS_PACK_MAGIC_1;
	out[FS_PACK_OFFSET_MAGIC + 2] = FS_PACK_MAGIC_2;
	out[FS_PACK_OFFSET_VERSION] = FS_PACK_VERSION;
	out[FS_PACK_OFFSET_FORMAT] = FS_PACK_FORMAT;
	out[FS_PACK_OFFSET_CRC] = satpack_crc8(out + FS_PACK_HEADER_SIZE, (size_t)stream_size);
	word_put(&out[FS_PACK_OFFSET_SIZE], (uint32_t)size);
	word_put(&out[FS_PACK_OFFSET_STREAM_SIZE], (uint32_t)stream_size);
	*packed = out;
	*packed_size = FS_PACK_HEADER_SIZE + (size_t)stream_size;
	return NULL;
}
