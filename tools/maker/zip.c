/**
 *    Name:         zip.c
 *    Description:  A .zip's files, known by their CRC-32; only the end, the directory and one entry are read.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners' reader of its ROM sets, whose author gives it here under this repository's MIT licence.
 */

#include "maker.h"
#include "inflate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ZIP_END_SIGNATURE 0x06054b50u   /* PK 05 06, the end of the archive */
#define ZIP_ENTRY_SIGNATURE 0x02014b50u /* PK 01 02, one of the central directory */
#define ZIP_LOCAL_SIGNATURE 0x04034b50u /* PK 03 04, the entry's own header */
#define ZIP_STORED 0
#define ZIP_DEFLATED 8
#define ZIP_COMMENT_MOST 65535

/* ---- the CRC-32 of a .zip's entries, zlib's convention: 0 at first, the previous result to go on ---- */

uint32_t maker_crc32(uint32_t crc, const void *data, size_t size)
{
	/* The nibble table of the reflected polynomial EDB88320, written out: a local constant, so nothing to race on. */
	static const uint32_t table[16] = {
		0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
		0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
		0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
		0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
	};
	const unsigned char *bytes = (const unsigned char *)data;

	crc = ~crc;
	while (size--)
	{
		unsigned char byte = *bytes++;
		uint32_t nibble = (crc ^ byte) & 0x0F;

		crc = (crc >> 4) ^ table[nibble];
		nibble = (crc ^ (byte >> 4)) & 0x0F;
		crc = (crc >> 4) ^ table[nibble];
	}
	return ~crc;
}

/* ---- the little-endian fields of a record ---- */

static uint32_t zip_u16(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8);
}

static uint32_t zip_u32(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

/* ---- the end of the file, and the record that says where the directory is ---- */

/* The size in bytes, or -1 when it isn't known or is 2 GB or more: the positions here are longs, so such a file is no
   .zip for us. The file is left where it was. */
static long zip_size(FILE *zip)
{
	long size;

	if (fseek(zip, 0, SEEK_END) != 0)
		return -1;
	size = ftell(zip);
	if (size <= 0 || size > 0x7FFFFF00L)
		return -1;
	if (fseek(zip, 0, SEEK_SET) != 0)
		return -1;
	return size;
}

/* The end record of the .zip 'zip' ('size' bytes) at 'end', or -1 when there is none. Its comment length has to reach
   exactly the end of the file, so that a signature written inside a comment is not taken for the end; the search goes
   on backwards when it doesn't. */
static long zip_end(FILE *zip, long size, unsigned char *end)
{
	unsigned char here[22 + ZIP_COMMENT_MOST];
	long tail, at;

	/* The comment is at most 65535 bytes, so the record is within the last 22 + 65535 of the file. */
	tail = size - 22;
	if (tail > (long)ZIP_COMMENT_MOST + 22)
		tail = (long)ZIP_COMMENT_MOST + 22;
	if (tail < 22)
		return -1;
	if (fseek(zip, size - tail, SEEK_SET) != 0 || fread(here, 1, (size_t)tail, zip) != (size_t)tail)
		return -1;
	for (at = tail - 22; at >= 0; at--)
	{
		if (zip_u32(here + at) != ZIP_END_SIGNATURE)
			continue;
		if ((long)zip_u16(here + at + 20) + 22 + at != tail)
			continue;
		memcpy(end, here + at, 22);
		return size - tail + at;
	}
	return -1;
}

/* True when the record's directory is where the file says it is: its entries and its bytes both fit before the end
   record, which is the smallest a .zip with entries can be. */
static int zip_directory_fits(const unsigned char *end, long size)
{
	uint32_t count = zip_u16(end + 10);
	uint32_t directory = zip_u32(end + 12);
	uint32_t offset = zip_u32(end + 16);

	if (count && directory < 46u * count)
		return 0;
	if (directory > (uint32_t)size || offset > (uint32_t)size)
		return 0;
	return offset + directory <= (uint32_t)size;
}

/* The central directory of the .zip 'zip' in 'directory', its size in 'size': false when there is none that fits the
   file. The caller frees it. */
static int zip_directory(FILE *zip, const unsigned char *end, unsigned char **directory, size_t *size)
{
	uint32_t length = zip_u32(end + 12);
	uint32_t offset = zip_u32(end + 16);
	unsigned char *bytes;

	bytes = malloc((size_t)length + 1);    /* +1 so that a directory of 0 bytes is not an error */
	if (!bytes)
		return 0;
	if (length && fseek(zip, (long)offset, SEEK_SET) != 0)
	{
		free(bytes);
		return 0;
	}
	if (length && fread(bytes, 1, length, zip) != length)
	{
		free(bytes);
		return 0;
	}
	*directory = bytes;
	*size = length;
	return 1;
}

/* The entry of the directory with that CRC-32 and size, whatever its name: false when there is none. Every length of
   every entry is kept inside the directory, so a broken one ends the walk. */
static int zip_entry(const unsigned char *directory, size_t size, uint32_t crc32, uint32_t length,
	maker_zip_entry_t *entry)
{
	size_t at = 0;

	while (at + 46 <= size && zip_u32(directory + at) == ZIP_ENTRY_SIGNATURE)
	{
		uint32_t name = zip_u16(directory + at + 28);
		uint32_t extra = zip_u16(directory + at + 30);
		uint32_t comment = zip_u16(directory + at + 32);
		size_t step = 46 + (size_t)name + extra + comment;

		if (at + step > size)
			break;
		if (zip_u32(directory + at + 16) == crc32 && zip_u32(directory + at + 24) == length)
		{
			entry->method = zip_u16(directory + at + 10);
			entry->packed = zip_u32(directory + at + 20);
			entry->size = length;
			entry->crc32 = crc32;
			entry->local = zip_u32(directory + at + 42);
			return 1;
		}
		at += step;
	}
	return 0;
}

/* ---- the maker's own calls ---- */

int maker_zip_is(FILE *zip)
{
	long size;
	unsigned char end[22];

	if (!zip)
		return 0;
	size = zip_size(zip);
	if (size < 22)
		return 0;
	if (zip_end(zip, size, end) < 0 || !zip_directory_fits(end, size))
		return 0;
	/* A .zip with entries has to have its first one where the record says, with its signature. */
	if (zip_u16(end + 10))
	{
		unsigned char first[4];

		if (fseek(zip, (long)zip_u32(end + 16), SEEK_SET) != 0 || fread(first, 1, 4, zip) != 4)
			return 0;
		if (zip_u32(first) != ZIP_ENTRY_SIGNATURE)
			return 0;
	}
	return 1;
}

int maker_zip_find(FILE *zip, uint32_t crc32, uint32_t size, maker_zip_entry_t *entry)
{
	long length;
	unsigned char end[22], *directory = NULL;
	size_t directory_size;
	int found;

	if (!zip || !entry)
		return 0;
	length = zip_size(zip);
	if (length < 22)
		return 0;
	if (zip_end(zip, length, end) < 0 || !zip_directory_fits(end, length))
		return 0;
	if (!zip_directory(zip, end, &directory, &directory_size))
		return 0;
	found = zip_entry(directory, directory_size, crc32, size, entry);
	free(directory);
	return found;
}

unsigned char *maker_zip_read(FILE *zip, const maker_zip_entry_t *entry)
{
	unsigned char here[30], *bytes = NULL, *packed_bytes = NULL;
	long length, at;
	uint32_t packed;

	if (!zip || !entry)
		return NULL;
	length = zip_size(zip);
	if (length < 30)
		return NULL;
	if (entry->local > (uint32_t)length - 30)
		return NULL;
	if (fseek(zip, (long)entry->local, SEEK_SET) != 0 || fread(here, 1, 30, zip) != 30)
		return NULL;
	if (zip_u32(here) != ZIP_LOCAL_SIGNATURE)
		return NULL;
	/* The name and the extra field of the local header are not read: the entry's own lengths say where the bytes are. */
	at = (long)entry->local + 30 + (long)zip_u16(here + 26) + (long)zip_u16(here + 28);
	packed = entry->packed;
	if (at > length || packed > (uint32_t)(length - at))
		return NULL;
	/* A stored entry has to be as long as it says, or the CRC would be of the wrong bytes; anything else is not
	   unpacked here. */
	if (entry->method == ZIP_STORED && packed != entry->size)
		return NULL;
	if (entry->method != ZIP_STORED && entry->method != ZIP_DEFLATED)
		return NULL;
	/* +1 so that a file of 0 bytes is not an error. */
	bytes = malloc((size_t)entry->size + 1);
	if (!bytes)
		return NULL;
	if (packed && fseek(zip, at, SEEK_SET) != 0)
	{
		free(bytes);
		return NULL;
	}
	if (entry->method == ZIP_STORED)
	{
		if (packed && fread(bytes, 1, packed, zip) != packed)
		{
			free(bytes);
			return NULL;
		}
	}
	else
	{
		packed_bytes = malloc((size_t)packed + 1);
		if (!packed_bytes || fread(packed_bytes, 1, packed, zip) != packed)
		{
			free(packed_bytes);
			free(bytes);
			return NULL;
		}
		if (!inflate_raw(packed_bytes, packed, bytes, entry->size))
		{
			free(packed_bytes);
			free(bytes);
			return NULL;
		}
		free(packed_bytes);
	}
	/* The CRC of the bytes is the only proof that they are the entry's. */
	if (maker_crc32(0, bytes, entry->size) != entry->crc32)
	{
		free(bytes);
		return NULL;
	}
	return bytes;
}
