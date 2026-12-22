/**
 *    Name:         fs_load.c
 *    Description:  fs_load(), fs_unpack(), fs_load_size() and fs_load_status_name() (fs_load.h): a packed file
 *                  (fs_pack.h) read from the disc with cdfs and unpacked with libbcl's decoder of FS_PACK_FORMAT (#34).
 *    Version:      0.3.1
 *    Created:      29-11-2026
 *    Modified:     21-12-2026 (0.3.1: LZ4's decoder with the service too, now the format in use, #34);
 *                  10-12-2026 (0.3.0: fs_unpack(), what fs_load() does once the file is read, #682)
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

#include <cd-block.h>
#include <crc.h>
#include <fs/cd/cdfs.h>

#include "bcl.h"
#include "fs_load.h"
#include "fs_pack.h"

// The decoder of the one format (fs_pack.h): only those that take the output's size. UNPACK_SERVICE is the one that
// calls cd_block_service() as it goes (#394).
#if FS_PACK_FORMAT == FS_PACK_FORMAT_LZSA2
#define UNPACK(in, out, in_size, out_size)	bcl_lzsa2_decompress((in), (out), (in_size), (out_size))
#define UNPACK_SERVICE(in, out, in_size, out_size) \
	bcl_lzsa2_decompress_service((in), (out), (in_size), (out_size), cd_block_service, FS_LOAD_SERVICE_BYTES)
#elif FS_PACK_FORMAT == FS_PACK_FORMAT_LZ4
#define UNPACK(in, out, in_size, out_size)	bcl_lz4_decompress((in), (out), (in_size), (out_size))
#define UNPACK_SERVICE(in, out, in_size, out_size) \
	bcl_lz4_decompress_service((in), (out), (in_size), (out_size), cd_block_service, FS_LOAD_SERVICE_BYTES)
#else
#error "FS_PACK_FORMAT: fs_load takes only a decoder bounded by the output's size (fs_pack.h)"
#endif

// While something reads the disc all the time (cd_block_service(), a sound that plays from it), the unpacking calls it
// each FS_LOAD_SERVICE_BYTES bytes of output, and the CRC each FS_LOAD_CRC_SERVICE_BYTES of the stream (#394). LZ4's
// own decoder took at the slowest 126 cycles a byte (#34, MAP4 into VDP1 VRAM, console) and 152 on cd_load's BIG.BIN
// (native), ours less (#950): at 152, 2,048 bytes are 11.6 ms at 26.85 MHz, less than the 20 ms between codec/stream.h's
// updates at its default 50 a second. Only a literal run and a match both of a step or so make a gap of up to three
// steps (bcl.h), and those are the cheap bytes, copied and not decoded. The CRC's step takes 5.8 ms: the CRC took 9.47
// cycles a byte on the native (sdk/tests/cd_load's BENCH, 01-12-2026). With these steps a file of 384 KB unpacked into
// VDP1 VRAM while a sound played had no underrun on the native (cd_load's LOAD; LZ4 without the service had one,
// 21-12-2026).
#define FS_LOAD_SERVICE_BYTES		2048
#define FS_LOAD_CRC_SERVICE_BYTES	16384

// The stream's CRC, with the service between pieces when it's wanted.
static crc_t
_crc(const uint8_t *stream, uint32_t size)
{
	if (!cd_block_service_wanted()) {
		return crc_calculate(stream, size);
	}

	crc_t crc = 0;

	for (uint32_t done = 0; done < size; done += FS_LOAD_CRC_SERVICE_BYTES) {
		const uint32_t left = size - done;

		cd_block_service();
		crc = crc_update(crc, stream + done, (left < FS_LOAD_CRC_SERVICE_BYTES) ? left : FS_LOAD_CRC_SERVICE_BYTES);
	}
	return crc;
}

static const char * const _status_names[FS_LOAD_STATUSES] = {
	[FS_LOAD_OK] = "FS_LOAD_OK",
	[FS_LOAD_NOT_FOUND] = "FS_LOAD_NOT_FOUND",
	[FS_LOAD_READ_FAILED] = "FS_LOAD_READ_FAILED",
	[FS_LOAD_NO_MEMORY] = "FS_LOAD_NO_MEMORY",
	[FS_LOAD_NOT_PACKED] = "FS_LOAD_NOT_PACKED",
	[FS_LOAD_OTHER_FORMAT] = "FS_LOAD_OTHER_FORMAT",
	[FS_LOAD_SIZE_MISMATCH] = "FS_LOAD_SIZE_MISMATCH",
	[FS_LOAD_BROKEN] = "FS_LOAD_BROKEN",
	[FS_LOAD_DESTINATION_TOO_SMALL] = "FS_LOAD_DESTINATION_TOO_SMALL",
};

// The file at path: FS_LOAD_NOT_FOUND unless it is a file. cdfs_path_find's -EIO is a failed read; its -ENOENT,
// -ENOTDIR and -ENAMETOOLONG all say there is no such file.
static fs_load_status_t
_find(const char *path, cdfs_path_entry_t *entry)
{
	const int r = cdfs_path_find(path, entry);

	if (r == -EIO) {
		return FS_LOAD_READ_FAILED;
	}
	if (r != 0 || entry->type != CDFS_ENTRY_TYPE_FILE) {
		return FS_LOAD_NOT_FOUND;
	}
	return FS_LOAD_OK;
}

// The header's checks that need only the header and the file's size on the disc; *size gets the unpacked size.
static fs_load_status_t
_header_check(const uint8_t *header, uint32_t file_size, uint32_t *size)
{
	if (header[FS_PACK_OFFSET_MAGIC + 0] != FS_PACK_MAGIC_0 ||
	    header[FS_PACK_OFFSET_MAGIC + 1] != FS_PACK_MAGIC_1 ||
	    header[FS_PACK_OFFSET_MAGIC + 2] != FS_PACK_MAGIC_2 ||
	    header[FS_PACK_OFFSET_VERSION] != FS_PACK_VERSION ||
	    header[FS_PACK_OFFSET_ZERO + 0] != 0 ||
	    header[FS_PACK_OFFSET_ZERO + 1] != 0) {
		return FS_LOAD_NOT_PACKED;
	}
	if (header[FS_PACK_OFFSET_FORMAT] != FS_PACK_FORMAT) {
		return FS_LOAD_OTHER_FORMAT;
	}
	if (fs_pack_word_get(&header[FS_PACK_OFFSET_STREAM_SIZE]) != (file_size - FS_PACK_HEADER_SIZE)) {
		return FS_LOAD_SIZE_MISMATCH;
	}
	*size = fs_pack_word_get(&header[FS_PACK_OFFSET_SIZE]);
	return FS_LOAD_OK;
}

fs_load_status_t
fs_load(const char *path, void *destination, size_t destination_size, size_t *size)
{
	cdfs_path_entry_t entry;
	fs_load_status_t status = _find(path, &entry);

	if (status != FS_LOAD_OK) {
		return status;
	}
	if (entry.size < FS_PACK_HEADER_SIZE) {
		return FS_LOAD_NOT_PACKED;
	}

	// The whole file in one read: one seek, and the header's checks then cost nothing more.
	uint8_t * const file = malloc(entry.size);

	if (file == NULL) {
		return FS_LOAD_NO_MEMORY;
	}

	if (cd_block_sectors_read(entry.starting_fad, file, entry.size) != 0) {
		status = FS_LOAD_READ_FAILED;
	} else {
		status = fs_unpack(file, entry.size, destination, destination_size, size);
	}

	free(file);
	return status;
}

fs_load_status_t
fs_unpack(const void *file, size_t file_size, void *destination, size_t destination_size, size_t *size)
{
	if (file_size < FS_PACK_HEADER_SIZE) {
		return FS_LOAD_NOT_PACKED;
	}

	const uint8_t * const header = file;
	const uint8_t * const stream = header + FS_PACK_HEADER_SIZE;
	const uint32_t stream_size = file_size - FS_PACK_HEADER_SIZE;
	uint32_t unpacked_size = 0;
	fs_load_status_t status;

	if ((status = _header_check(header, file_size, &unpacked_size)) != FS_LOAD_OK) {
		return status;
	}
	if (unpacked_size > destination_size) {
		return FS_LOAD_DESTINATION_TOO_SMALL;
	}
	if (_crc(stream, stream_size) != header[FS_PACK_OFFSET_CRC]) {
		return FS_LOAD_BROKEN;
	}

	// The bound is the header's size, not the destination's: a stream that would give more is refused (-1) rather
	// than allowed to fill the rest of the destination.
	const int32_t written = cd_block_service_wanted() ?
	    UNPACK_SERVICE(stream, destination, stream_size, unpacked_size) :
	    UNPACK(stream, destination, stream_size, unpacked_size);

	if (written < 0) {
		return FS_LOAD_BROKEN;
	}
	if ((uint32_t)written != unpacked_size) {
		return FS_LOAD_SIZE_MISMATCH;
	}
	if (size != NULL) {
		*size = (size_t)written;
	}
	return FS_LOAD_OK;
}

fs_load_status_t
fs_load_size(const char *path, size_t *size)
{
	cdfs_path_entry_t entry;
	fs_load_status_t status = _find(path, &entry);

	if (status != FS_LOAD_OK) {
		return status;
	}
	if (entry.size < FS_PACK_HEADER_SIZE) {
		return FS_LOAD_NOT_PACKED;
	}

	// The header alone: cd_block_sectors_read() reads its sector and copies the length asked.
	uint8_t header[FS_PACK_HEADER_SIZE] __aligned(4);
	uint32_t unpacked_size = 0;

	if (cd_block_sectors_read(entry.starting_fad, header, sizeof(header)) != 0) {
		return FS_LOAD_READ_FAILED;
	}
	if ((status = _header_check(header, entry.size, &unpacked_size)) != FS_LOAD_OK) {
		return status;
	}
	*size = (size_t)unpacked_size;
	return FS_LOAD_OK;
}

const char *
fs_load_status_name(fs_load_status_t status)
{
	if ((uint32_t)status >= FS_LOAD_STATUSES) {
		return "?";
	}
	return _status_names[status];
}
