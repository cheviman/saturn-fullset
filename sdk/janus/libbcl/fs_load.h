/**
 *    Name:         fs_load.h
 *    Description:  fs_load(): one call that reads a file the build packed (saturn_add_disc's COMPRESSED) from the
 *                  disc and unpacks it to memory (#34). The file's header and its format: fs_pack.h.
 *    Version:      0.3.1
 *    Created:      29-11-2026
 *    Modified:     22-12-2026 (0.3.1: LZ4's time into VRAM with the decoder of ours, #950);
 *                  20-12-2026 (0.3.0: fs_unpack(), #682);
 *                  18-12-2026 (0.2.2: an example for every function, #44);
 *                  13-12-2026 (0.2.1: a doc comment for every public name, #44);
 *                  01-12-2026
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
 *    Into VRAM an LZ decoder takes several times what it takes into high work RAM, because it reads back what it
 *    wrote (LZ4 into VDP1 VRAM, 2.7 times on a program file, native, docs/decisions.md, #950): a file meant for VRAM
 *    is better loaded to work RAM and copied.
 *
 *    While a sound plays from the disc (codec/stream.h), the read keeps it going, and so do the CRC and the
 *    unpacking: they call cd_block_service() every few kilobytes (#394), so a file of any size loads with no silence.
 *    With nothing playing they go as fast as before. The bytes and the statuses are the same either way.
 */

/**
 * @file
 * @brief fs_load(): one call that reads a file the build packed (saturn_add_disc's COMPRESSED) from the disc and
 * unpacks it to memory (#34). The file's header and its format: fs_pack.h.
 */

#ifndef _FS_LOAD_H_
#define _FS_LOAD_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The outcome of a file load or size query. */
typedef enum fs_load_status {
	/** The file was found, read and unpacked (or its size read) successfully. */
	FS_LOAD_OK = 0,
	FS_LOAD_NOT_FOUND,		/**< no file by that path (or it is a folder) */
	FS_LOAD_READ_FAILED,		/**< the CD block failed the read */
	FS_LOAD_NO_MEMORY,		/**< malloc() had no room for the stream */
	FS_LOAD_NOT_PACKED,		/**< no packed file's header: not COMPRESSED, or of another version */
	FS_LOAD_OTHER_FORMAT,		/**< packed in a format other than FS_PACK_FORMAT: a stale build of the data */
	FS_LOAD_SIZE_MISMATCH,		/**< the sizes don't close: the file's against its header's, or the unpacked bytes against the header's */
	FS_LOAD_BROKEN,			/**< the stream's CRC is not the header's, or the decoder refused the stream */
	FS_LOAD_DESTINATION_TOO_SMALL,	/**< the file unpacks to more than the destination's size */
	FS_LOAD_STATUSES		/**< how many statuses there are; not one of them */
} fs_load_status_t;

/** Loads the packed file at path ("<folder>/<name>", as cdfs_path_find() takes it) into destination, which holds
 * destination_size bytes. On FS_LOAD_OK, *size (when size isn't NULL) is the bytes written. On any other status
 * nothing is promised of the destination's bytes but that none past destination_size was written.
 *
 * @param path The packed file's path, "<folder>/<name>", as cdfs_path_find() takes it.
 * @param destination Where to unpack into.
 * @param destination_size The destination's capacity in bytes; the file must unpack to no more than this.
 * @param size Set to the bytes written on FS_LOAD_OK; NULL to skip it.
 * @return FS_LOAD_OK on success, or the status saying what went wrong.
 *
 * ### Example
 * @code{.c}
 * static uint8_t buffer[1024];
 * size_t size;
 * fs_load_status_t status = fs_load("DATA/LEVEL.BIN", buffer, sizeof buffer, &size);
 * if (status != FS_LOAD_OK) {
 * 	const char *why = fs_load_status_name(status);
 * }
 * @endcode
 */
extern fs_load_status_t fs_load(const char *path, void *destination, size_t destination_size, size_t *size);

/** What fs_load() does once the file is read, for a packed file already whole in memory: file_size bytes at file, read
 * in the background with cd_read_start() (cd-block/read.h, #682) or any other way. The same checks and statuses, but
 * FS_LOAD_NOT_FOUND, FS_LOAD_READ_FAILED and FS_LOAD_NO_MEMORY, which only the read gives. file is only read.
 *
 * @param file The packed file's bytes, whole, as the disc holds them.
 * @param file_size Its bytes.
 * @param destination Where to unpack into.
 * @param destination_size The destination's capacity in bytes; the file must unpack to no more than this.
 * @param size Set to the bytes written on FS_LOAD_OK; NULL to skip it.
 * @return FS_LOAD_OK on success, or the status saying what went wrong.
 *
 * ### Example
 * @code{.c}
 * // packed: a COMPRESSED file read whole with cd_read_start(), packed_size bytes
 * extern uint8_t packed[];
 * extern size_t packed_size;
 * static uint8_t level[65536];
 * size_t size;
 * fs_load_status_t status = fs_unpack(packed, packed_size, level, sizeof level, &size);
 * @endcode
 */
extern fs_load_status_t fs_unpack(const void *file, size_t file_size, void *destination, size_t destination_size,
    size_t *size);

/** The size the packed file at path unpacks to, from its header (one sector read), so a program can allocate its
 * destination: FS_LOAD_OK, FS_LOAD_NOT_FOUND, FS_LOAD_READ_FAILED, FS_LOAD_NOT_PACKED, FS_LOAD_OTHER_FORMAT or
 * FS_LOAD_SIZE_MISMATCH. The stream isn't checked: fs_load() does that.
 *
 * @param path The packed file's path, "<folder>/<name>", as cdfs_path_find() takes it.
 * @param size Set to the unpacked size in bytes on FS_LOAD_OK.
 * @return FS_LOAD_OK, FS_LOAD_NOT_FOUND, FS_LOAD_READ_FAILED, FS_LOAD_NOT_PACKED, FS_LOAD_OTHER_FORMAT or
 * 	        FS_LOAD_SIZE_MISMATCH.
 *
 * ### Example
 * @code{.c}
 * size_t size;
 * if (fs_load_size("DATA/LEVEL.BIN", &size) == FS_LOAD_OK) {
 * 	// size is the room fs_load() needs for it
 * }
 * @endcode
 */
extern fs_load_status_t fs_load_size(const char *path, size_t *size);

/**
 * The status's name, "FS_LOAD_OK" and so on; "?" for a value that isn't one.
 *
 * @param status The status to name.
 * @return The status's name, "FS_LOAD_OK" and so on; "?" for a value that isn't one.
 *
 * ### Example
 * @code{.c}
 * const char *name = fs_load_status_name(FS_LOAD_NOT_FOUND);
 * @endcode
 */
extern const char *fs_load_status_name(fs_load_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* _FS_LOAD_H_ */
