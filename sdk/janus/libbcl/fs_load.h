/**
 *    Name:         fs_load.h
 *    Description:  fs_load(): one call that reads a file the build packed (saturn_add_disc's COMPRESSED) from the
 *                  disc and unpacks it to memory (#34). The file's header and its format: fs_pack.h.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The file is found with cdfs_path_find() and read whole with cd_block_sectors_read(), the calls a program reads
 *    a file with (sdk/tests/compress does the same), into a buffer of the stream's size taken from malloc() and
 *    given back before the return; then its header and the stream's CRC are checked and the stream is unpacked
 *    into the destination with the decoder of FS_PACK_FORMAT, which writes nothing past the destination's size.
 *    The CD block must be initialized first (cd_block_init()), as for cd_block_sectors_read().
 *
 *    Only packed files: a file without the header (one of FILES or FOLDERS) is refused (FS_LOAD_NOT_PACKED), not
 *    copied, so a header damaged where it says "packed" can't load the file's bytes as if they were the data.
 *
 *    Into VRAM an LZ decoder is 3.8 to 6 times slower than into high work RAM, because it reads back what it wrote
 *    (docs/decisions.md, #34): a file meant for VRAM is better loaded to work RAM and copied.
 *
 *    While a sound plays from the disc (codec/stream.h), the read keeps it going, and so do the CRC and the
 *    unpacking: they call cd_block_service() every few kilobytes (#394), so a file of any size loads with no silence.
 *    With nothing playing they go as fast as before. The bytes and the statuses are the same either way.
 */

#ifndef _FS_LOAD_H_
#define _FS_LOAD_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum fs_load_status {
	FS_LOAD_OK = 0,
	FS_LOAD_NOT_FOUND,		/* no file by that path (or it is a folder) */
	FS_LOAD_READ_FAILED,		/* the CD block failed the read */
	FS_LOAD_NO_MEMORY,		/* malloc() had no room for the stream */
	FS_LOAD_NOT_PACKED,		/* no packed file's header: not COMPRESSED, or of another version */
	FS_LOAD_OTHER_FORMAT,		/* packed in a format other than FS_PACK_FORMAT: a stale build of the data */
	FS_LOAD_SIZE_MISMATCH,		/* the sizes don't close: the file's against its header's, or the unpacked bytes against the header's */
	FS_LOAD_BROKEN,			/* the stream's CRC is not the header's, or the decoder refused the stream */
	FS_LOAD_DESTINATION_TOO_SMALL,	/* the file unpacks to more than the destination's size */
	FS_LOAD_STATUSES
} fs_load_status_t;

/* Loads the packed file at path ("<folder>/<name>", as cdfs_path_find() takes it) into destination, which holds
 * destination_size bytes. On FS_LOAD_OK, *size (when size isn't NULL) is the bytes written. On any other status
 * nothing is promised of the destination's bytes but that none past destination_size was written. */
extern fs_load_status_t fs_load(const char *path, void *destination, size_t destination_size, size_t *size);

/* The size the packed file at path unpacks to, from its header (one sector read), so a program can allocate its
 * destination: FS_LOAD_OK, FS_LOAD_NOT_FOUND, FS_LOAD_READ_FAILED, FS_LOAD_NOT_PACKED, FS_LOAD_OTHER_FORMAT or
 * FS_LOAD_SIZE_MISMATCH. The stream isn't checked: fs_load() does that. */
extern fs_load_status_t fs_load_size(const char *path, size_t *size);

/* The status's name, "FS_LOAD_OK" and so on; "?" for a value that isn't one. */
extern const char *fs_load_status_name(fs_load_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* _FS_LOAD_H_ */
