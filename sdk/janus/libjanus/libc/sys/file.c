/**
 *    Name:         file.c
 *    Description:  open, read, write, lseek and close for files on the disc, read only (#195): what picolibc's
 *                  fopen and fdopen call, which libjanus didn't give.
 *                  A file's sector buffer is taken from the heap when it is opened and given back when it is closed.
 *    Version:      0.5.0
 *    Created:      26-11-2026
 *    Modified:     30-12-2026 (0.5.0: the sector buffers from malloc(), no 16 KB in .bss for naming fopen(), #1220),
 *                  27-12-2026 (0.4.0: read, write and close give their names to libnet when a program has it, #47),
 *                  24-12-2026 (0.3.0: a file read in order is read in one trip of the drive, cd_block_ahead_read(),
 *                  #1023),
 *                  21-12-2026 (0.2.0: read() takes a read's sectors with one Play, cd_block_bytes_read(), #911),
 *                  01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include <cd-block.h>
#include <sys/log.h>
#include "fs/cd/cdfs.h"

// The number of files open at once: ours, not a hardware limit.
#define FILE_OPEN_MAX 8

// Descriptors start at 3: 0, 1 and 2 are stdin, stdout and stderr, which libjanus's stdio.c gives without
// descriptors.
#define FILE_FD_FIRST 3

// A sector's bytes: ECMA-119's logical block, CDFS_SECTOR_SIZE (cd-block.h).
#define FILE_SECTOR_SIZE CDFS_SECTOR_SIZE

// A file open holds CDFS_SECTOR_SIZE bytes of the heap, its sector buffer, from open() to close(); this table holds no
// sector. Until #1220 (Sebastian Toyos, 30-12-2026) the eight buffers were in it: a program that named fopen(), even in
// a path never taken, carried 16 KB of them in high work RAM, since the linker can't know which calls are never made.
// The buffer is malloc()'s, as the FILE that picolibc's fopen() takes for itself: a program that calls no malloc() of
// its own has the heap too (__mm_init makes it before the constructors), and one with a rule (mm/malloc_rule.h) or an
// allocator of its own says where the buffers go. The CPU writes them, at an even address: any memory serves.
struct _file_slot {
	fad_t starting_fad;
	uint32_t size;
	uint32_t position;
	int32_t buffer_sector; // -1 if the buffer holds no sector
	// NULL while the slot is free. The CD block's transfer writes it 16 bits at a time: malloc() aligns it for that,
	// though sector_buffer_t is packed.
	sector_buffer_t *buffer;
};

static struct _file_slot _files[FILE_OPEN_MAX];

// Returns the slot for fd, or -1 if fd is not an open file.
static int
_slot_get(int fd)
{
	if (fd < FILE_FD_FIRST || fd >= FILE_FD_FIRST + FILE_OPEN_MAX) {
		return -1;
	}

	const int slot = fd - FILE_FD_FIRST;

	if (_files[slot].buffer == NULL) {
		return -1;
	}

	return slot;
}

int
open(const char *path, int flags, ...)
{
	// Refuse write access: the disc is read only.
	if ((flags & O_ACCMODE) != O_RDONLY || (flags & (O_CREAT | O_TRUNC | O_APPEND)) != 0) {
		errno = EROFS;
		return -1;
	}

	// Initialize the CD block only if nothing has: cd_block_init() empties every partition, and the program's own
	// sectors there, such as a sound's that plays from the disc, would be lost to the first open() (#394).
	if (!cd_block_initialized()) {
		if (cd_block_init() != 0) {
			errno = EIO;
			return -1;
		}
	}

	// Find the file on the disc.
	cdfs_path_entry_t entry;
	const int r = cdfs_path_find(path, &entry);

	if (r < 0) {
		// Not an error of libjanus's: a program may open a file to see whether it is there (#26).
		log_debug("open: %s: errno %d", path, -r);
		errno = -r;
		return -1;
	}

	if (entry.type == CDFS_ENTRY_TYPE_DIRECTORY) {
		errno = EISDIR;
		return -1;
	}

	// Find a free slot.
	for (int i = 0; i < FILE_OPEN_MAX; i++) {
		if (_files[i].buffer == NULL) {
			// Now and not at the first read(): a heap with no room is open()'s error, which fopen() gives as NULL.
			sector_buffer_t * const buffer = malloc(sizeof(*buffer));

			if (buffer == NULL) {
				errno = ENOMEM; // Janus's malloc() sets it (#1231); a program's own may not
				return -1;
			}

			_files[i].buffer = buffer;
			_files[i].starting_fad = entry.starting_fad;
			_files[i].size = entry.size;
			_files[i].position = 0;
			_files[i].buffer_sector = -1;

			return i + FILE_FD_FIRST;
		}
	}

	errno = EMFILE;
	return -1;
}

// A program with sockets (libnet's socket.c, #47) has read, write and close from there, which know a socket's descriptor
// and call these three for the rest. In every other program the names are these functions'. A weak name in an archive is
// taken as any other when nothing before it gave it.
ssize_t read(int fd, void *buf, size_t count) __attribute__((weak, alias("__file_read")));
ssize_t write(int fd, const void *buf, size_t count) __attribute__((weak, alias("__file_write")));
int close(int fd) __attribute__((weak, alias("__file_close")));

ssize_t __used
__file_read(int fd, void *buf, size_t count)
{
	const int slot = _slot_get(fd);

	if (slot < 0) {
		errno = EBADF;
		return -1;
	}

	struct _file_slot * const f = &_files[slot];

	// Read at most the bytes left in the file.
	const uint32_t remaining = f->position < f->size ? f->size - f->position : 0;
	const size_t to_read = count < remaining ? count : remaining;

	if (to_read == 0) {
		return 0;
	}

	uint8_t * const dst = (uint8_t *)buf;
	size_t offset = 0;

	// The bytes in the sector the buffer holds, with no command.
	const uint32_t first = f->position / FILE_SECTOR_SIZE;

	if (f->buffer_sector == (int32_t)first) {
		const uint32_t byte_in_sector = f->position % FILE_SECTOR_SIZE;
		const size_t bytes_in_sector = FILE_SECTOR_SIZE - byte_in_sector;
		const size_t chunk = bytes_in_sector < to_read ? bytes_in_sector : to_read;

		memcpy(dst, f->buffer->buffer8 + byte_in_sector, chunk);

		f->position += chunk;
		offset = chunk;
	}

	// The rest with one Play for all its sectors (#911, Sebastian Toyos, 21-12-2026): the whole sectors go straight
	// to the caller's buffer, the partial first and the last through the file's buffer, which ends holding the last.
	// read() used to play each sector alone, a seek a sector: one fread() of a 2.8 MB file took about 94 s on the
	// native and over a minute on a console with a SAROO. While a read hook is set it reads instead (#17).
	if (offset < to_read) {
		const size_t rest = to_read - offset;
		const uint32_t from = f->position / FILE_SECTOR_SIZE;
		const uint32_t last = (f->position + rest - 1) / FILE_SECTOR_SIZE;

		// A file read in order, from its start or from the sector after the last one read, has the drive go on to its
		// end, and the next read() finds its sectors in the CD block (#1023): stdio reads a file 512 bytes at a time
		// when it is asked for less, and each of its sectors waited for the drive to start again, 131 ms on the
		// console's. A read anywhere else has nothing after it asked for: the next is as likely to be elsewhere.
		const bool in_order = from == 0 || f->buffer_sector == (int32_t)from - 1;
		const uint32_t ahead = in_order ? (f->size - 1) / FILE_SECTOR_SIZE - last : 0;

		if (cd_block_ahead_read(f->starting_fad, f->position, dst + offset, rest, f->buffer->buffer8, ahead) != 0) {
			f->buffer_sector = -1;
			errno = EIO;
			return -1;
		}

		f->buffer_sector = (int32_t)last;
		f->position += rest;
	}

	return (ssize_t)to_read;
}

ssize_t __used
__file_write(int fd, const void *buf, size_t count)
{
	// fd 0 to 2 are stdio, which libjanus gives without descriptors; the open slots are read only.
	// POSIX's error for a write to a descriptor not open for writing is EBADF.
	(void)fd;
	(void)buf;
	(void)count;

	errno = EBADF;
	return -1;
}

off_t
lseek(int fd, off_t offset, int whence)
{
	const int slot = _slot_get(fd);

	if (slot < 0) {
		errno = EBADF;
		return -1;
	}

	struct _file_slot * const f = &_files[slot];
	off_t new_position;

	switch (whence) {
	case SEEK_SET:
		new_position = offset;
		break;

	case SEEK_CUR:
		new_position = (off_t)f->position + offset;
		break;

	case SEEK_END:
		new_position = (off_t)f->size + offset;
		break;

	default:
		errno = EINVAL;
		return -1;
	}

	if (new_position < 0) {
		errno = EINVAL;
		return -1;
	}

	// The sector the buffer holds is still that sector: a seek moves the place, not the data.
	f->position = (uint32_t)new_position;

	return new_position;
}

int __used
__file_close(int fd)
{
	const int slot = _slot_get(fd);

	if (slot < 0) {
		errno = EBADF;
		return -1;
	}

	free(_files[slot].buffer);
	_files[slot].buffer = NULL;

	return 0;
}
