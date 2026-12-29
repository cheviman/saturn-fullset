/**
 *    Name:         program.c
 *    Description:  program_exec() (#1138): another program of the disc read into the caller's buffer, checked, and put in the
 *                  place of the running one (program_run.c)
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include <cd-block.h>
#include <cpu/cache.h>
#include <crc.h>
#include <scu/map.h>

#include "fs/cd/cdfs.h"
#include "program.h"
#include "program/program_file.h"
#include "sys/program-internal.h"

// An address without its partition's bits (SH7604 hardware manual, table 8.2, p. 216).
#define ADDRESS_MASK		0x1FFFFFFFUL
#define HWRAM_START		HWRAM(0)
#define HWRAM_END		(HWRAM(0) + HWRAM_SIZE)

// What the buffer has after the file, from its end back: the room of program_run.c, and the message as the new program's
// variable has it.
#define MESSAGE_BLOCK_SIZE	(PROGRAM_FILE_MESSAGE_HEADER_SIZE + PROGRAM_MESSAGE_SIZE_MAX)

_Static_assert((MESSAGE_BLOCK_SIZE + PROGRAM_ROOM_SIZE) <= PROGRAM_BUFFER_EXTRA, "PROGRAM_BUFFER_EXTRA is short");

// sdk/tests/programs.py's control: the zeros a file leaves out aren't written, and its check must fail.
#ifdef PROGRAM_CONTROL_ZEROS_LEFT
#define ZEROS_SIZE(zeros)	0
#else
#define ZEROS_SIZE(zeros)	(zeros)
#endif

// A CD block call's status as an error below 0: a refused command's and that of a sector that never came are above.
static int
_cd_error(int status)
{
	return (status > 0) ? -status : status;
}

static bool
_word_aligned(uint32_t value)
{
	return ((value & 3) == 0);
}

// The file read whole, size bytes, against its own header; 0, or a PROGRAM_ERROR value.
static int
_file_check(const uint8_t *file, uint32_t size)
{
	if ((program_file_word_get(&file[PROGRAM_FILE_OFFSET_MAGIC]) != PROGRAM_FILE_MAGIC) ||
	    (file[PROGRAM_FILE_OFFSET_VERSION] != PROGRAM_FILE_VERSION) ||
	    (file[PROGRAM_FILE_OFFSET_ZERO] != 0) || (file[PROGRAM_FILE_OFFSET_ZERO + 1] != 0) ||
	    (program_file_word_get(&file[PROGRAM_FILE_OFFSET_SIZE]) != size)) {
		return PROGRAM_ERROR_HEADER;
	}

	if (crc_calculate(&file[PROGRAM_FILE_CRC_START], size - PROGRAM_FILE_CRC_START) != file[PROGRAM_FILE_OFFSET_CRC]) {
		return PROGRAM_ERROR_CRC;
	}

	return 0;
}

int
program_exec(const program_exec_t *exec)
{
	assert(exec != NULL);
	assert(exec->name != NULL);
	assert(exec->buffer != NULL);
	assert(_word_aligned((uint32_t)(uintptr_t)exec->buffer) || !"program_exec: the buffer is 4 bytes aligned");
	assert((exec->message != NULL) || (exec->message_size == 0));
	assert((exec->message_size <= PROGRAM_MESSAGE_SIZE_MAX) || !"program_exec: PROGRAM_MESSAGE_SIZE_MAX bytes at most");

	uint8_t * const file = exec->buffer;
	const size_t buffer_size = exec->buffer_size & ~(size_t)3;

	if (buffer_size < (PROGRAM_FILE_HEADER_SIZE + PROGRAM_BUFFER_EXTRA)) {
		return PROGRAM_ERROR_SIZE;
	}

	// As open() does it (libc/sys/file.c): only if nothing has, since it empties the CD block's partitions.
	if (!cd_block_initialized()) {
		const int started = cd_block_init();

		if (started != 0) {
			return _cd_error(started);
		}
	}

	cdfs_path_entry_t entry;
	const int found = cdfs_path_find(exec->name, &entry);

	if (found != 0) {
		return found;
	}

	if ((entry.type != CDFS_ENTRY_TYPE_FILE) || (entry.size < PROGRAM_FILE_HEADER_SIZE)) {
		return PROGRAM_ERROR_HEADER;
	}

	if (entry.size > (buffer_size - PROGRAM_BUFFER_EXTRA)) {
		return PROGRAM_ERROR_SIZE;
	}

	uint8_t * const room = &file[buffer_size - PROGRAM_ROOM_SIZE];
	uint32_t * const message = (uint32_t *)(void *)(room - MESSAGE_BLOCK_SIZE);

	// Before the read, which may go over it.
	if (exec->message_size != 0) {
		(void)memmove(&message[PROGRAM_FILE_MESSAGE_HEADER_SIZE / sizeof(uint32_t)], exec->message, exec->message_size);
	}
	message[0] = exec->picture_kept ? PROGRAM_FILE_FLAG_PICTURE_KEPT : 0;
	message[1] = exec->message_size;

	const int read = cd_block_sectors_read(entry.starting_fad, file, entry.size);

	if (read != 0) {
		return _cd_error(read);
	}

	// The cache may have lines of what the buffer held.
	cpu_cache_purge();

	const int checked = _file_check(file, entry.size);

	if (checked != 0) {
		return checked;
	}

	const uint32_t load = program_file_word_get(&file[PROGRAM_FILE_OFFSET_LOAD]);
	const uint32_t first = program_file_word_get(&file[PROGRAM_FILE_OFFSET_FIRST]);
	const uint32_t zeros = program_file_word_get(&file[PROGRAM_FILE_OFFSET_ZEROS]);
	const uint32_t second = program_file_word_get(&file[PROGRAM_FILE_OFFSET_SECOND]);
	const uint32_t message_to = program_file_word_get(&file[PROGRAM_FILE_OFFSET_MESSAGE]);
	const uint32_t message_room = program_file_word_get(&file[PROGRAM_FILE_OFFSET_ROOM]);

	// The CRC says the file is what the build wrote, and the build writes no other: this is for a file made by hand.
	if (((first + second) != (entry.size - PROGRAM_FILE_HEADER_SIZE)) || !_word_aligned(load | first | zeros | second) ||
	    (load < HWRAM_START) || (load >= HWRAM_END) || (zeros > HWRAM_SIZE) ||
	    ((first + zeros + second) > (HWRAM_END - load))) {
		return PROGRAM_ERROR_HEADER;
	}

	const uint32_t end = load + first + zeros + second;
	const uint32_t buffer = (uint32_t)(uintptr_t)file & ADDRESS_MASK;

	if ((buffer < end) && (load < (buffer + buffer_size))) {
		return PROGRAM_ERROR_BUFFER;
	}

	const bool told = exec->picture_kept || (exec->message_size != 0);

	if (told && ((message_to == 0) || (exec->message_size > message_room))) {
		return PROGRAM_ERROR_MESSAGE;
	}

	const uint32_t parts = buffer + PROGRAM_FILE_HEADER_SIZE;
	const program_run_t run = {
		.moves = {
			{ .to = load, .from = parts, .size = first },
			{ .to = load + first, .from = 0, .size = ZEROS_SIZE(zeros) },
			{ .to = load + first + zeros, .from = parts + first, .size = second },
			{
				.to = message_to & ADDRESS_MASK,
				.from = (uint32_t)(uintptr_t)message & ADDRESS_MASK,
				.size = told ? (PROGRAM_FILE_MESSAGE_HEADER_SIZE + ((exec->message_size + 3) & ~(size_t)3)) : 0
			}
		},
		.entry = program_file_word_get(&file[PROGRAM_FILE_OFFSET_ENTRY]),
		.room = room,
		.picture_kept = exec->picture_kept
	};

	__program_run(&run);
}
