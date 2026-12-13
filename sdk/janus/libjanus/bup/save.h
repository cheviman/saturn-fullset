/**
 *    Name:         save.h
 *    Description:  The save API (#35): a program's saved games by name in the console's backup memory and in a
 *                  backup cartridge, through the BIOS's own backup library (bup.h), so what it writes is what the
 *                  BIOS's memory manager lists, copies and deletes.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    What it adds over bup.h, whose calls stay as they are under it:
 *    - it is started once, and every call before that says so instead of jumping through a null table;
 *    - it chooses no device: save_connected says which are there and the program picks;
 *    - it never formats on its own: an unformatted device is SAVE_UNFORMATTED, and save_format is a call the
 *      program makes after asking the player, as the BIOS does in its own menu;
 *    - names and comments are checked before the BIOS sees them (save_name_check): a bad one stops at a named
 *      assert in Debug and is SAVE_BAD_NAME or SAVE_BAD_COMMENT in Release;
 *    - the date of a write is the SMPC clock's (smpc_rtc_time_get), as the last INTBACK read it;
 *    - a read never writes past the buffer it is given: the file's size is asked first;
 *    - every status has its words (save_status_string).
 */

#ifndef _JANUS_SAVE_H_
#define _JANUS_SAVE_H_

/// @file
/// @brief The save API: named saved games in the console's backup memory and a backup cartridge,
/// through the BIOS's backup library (bup.h).

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <bup.h>

__BEGIN_DECLS

/// @defgroup SAVE Save API
/// @{

/// @brief The work memory the BIOS's backup library takes: bup_t, 16 KB for the library and 8 KB of work
/// area (bup.h). It is the program's and stays the library's from save_init on, so it lives as long as the
/// program saves: a static, or lwram_malloc(sizeof(save_work_t)) to keep it out of high work RAM (low work RAM
/// is the CPU's, and the BIOS's library is run by the CPU, so nothing stops it being there).
typedef bup_t save_work_t;

/// @brief A device, numbered as the BIOS's backup library numbers them (bup_device_t).
typedef enum save_device {
	/// @brief The console's own backup memory: 256 Kbit of battery backup RAM (ST-169-R1 p. 29).
	SAVE_DEVICE_INTERNAL  = BUP_DEVICE_INTERNAL,
	/// @brief A backup cartridge in the cartridge slot.
	SAVE_DEVICE_CARTRIDGE = BUP_DEVICE_EXTERNAL,
	/// @brief The serial device the library names; nothing of ours has one.
	SAVE_DEVICE_SERIAL    = BUP_DEVICE_SERIAL
} save_device_t;

/// @brief The number of devices the library knows.
#define SAVE_DEVICE_COUNT	3

/// @brief What a call ended with. 0 to 8 are the BIOS library's own (bup_status_t), the rest are ours: the
/// call stopped before the BIOS was asked.
typedef enum save_status {
	SAVE_OK              = BUP_OK,
	SAVE_NOT_CONNECTED   = BUP_NON,
	SAVE_UNFORMATTED     = BUP_UNFORMAT,
	SAVE_WRITE_PROTECTED = BUP_WRITE_PROTECTED,
	SAVE_NO_SPACE        = BUP_NOT_ENOUGH_MEMORY,
	SAVE_NOT_FOUND       = BUP_NOT_FOUND,
	SAVE_EXISTS          = BUP_FOUND,
	SAVE_NO_MATCH        = BUP_NO_MATCH,
	SAVE_BROKEN          = BUP_BROKEN,
	/// @brief save_init was never called.
	SAVE_NOT_STARTED     = 16,
	/// @brief The name is empty or too long (save_name_check).
	SAVE_BAD_NAME,
	/// @brief The comment is too long (save_comment_check).
	SAVE_BAD_COMMENT,
	/// @brief The buffer given to save_read is smaller than the file.
	SAVE_TOO_SMALL,
	/// @brief No INTBACK has read the SMPC's clock yet, so a write would have no date: Janus's INTBACK reads
	/// it each frame once input_init (or smpc_peripheral_init) has run and input_update has taken it in.
	SAVE_NO_CLOCK,
	/// @brief The device number is not one of save_device_t's.
	SAVE_BAD_DEVICE
} save_status_t;

/// @brief The longest name, in characters: the library's directory entry holds 11 and a 0 (bup_directory_t),
/// and the community's description of the format gives the name 11 bytes in a file's first block (SegaXtreme,
/// "backup memory structure", 2010).
#define SAVE_NAME_MAX		11
/// @brief The longest comment, in characters: 10 and a 0 in the directory entry, 10 bytes in the first block.
#define SAVE_COMMENT_MAX	10

/// @brief The comment's language, as the library numbers them (bup_language_t).
typedef bup_language_t save_language_t;

/// @brief A device's space, as the library's status call gives it.
typedef struct save_space {
	/// @brief The device's size in bytes.
	uint32_t total_bytes;
	/// @brief The device's size in blocks.
	uint32_t total_blocks;
	/// @brief One block's size in bytes.
	uint32_t block_bytes;
	/// @brief The bytes left.
	uint32_t free_bytes;
	/// @brief The blocks left.
	uint32_t free_blocks;
} save_space_t;

/// @brief A date, as the library expands a directory entry's (bup_date_t): the year from 1980.
typedef bup_date_t save_date_t;

/// @brief One file of a listing: the library's directory entry as it writes it (bup_directory_t).
typedef bup_directory_t save_file_t;

/// @brief Starts the BIOS's backup library once, in the work memory given, and reads which devices are
/// connected. A second call does nothing and returns SAVE_OK.
save_status_t save_init(save_work_t *work);

/// @brief Is the device there? false before save_init.
bool save_connected(save_device_t device);

/// @brief The device's partitions, as the library counted them at save_init; 0 when it is not connected.
uint16_t save_partitions(save_device_t device);

/// @brief The device's space. SAVE_UNFORMATTED and SAVE_NOT_CONNECTED are the device's state, and nothing is
/// written to it.
save_status_t save_space(save_device_t device, save_space_t *space);

/// @brief How many files of `bytes` bytes fit in what is left, as the library in use counts it (its status call
/// with that size). The BIOS's counts with the size. The SAROO's, which takes its place, gives half its free blocks
/// for any size, in its public source (docs/decisions.md), so there it doesn't say that a file fits: save_write's
/// SAVE_NO_SPACE does. Nor does it say what one file may hold: a cartridge file over 480 KB can damage the SAROO's
/// memory.
save_status_t save_fits(save_device_t device, size_t bytes, uint32_t *count);

/// @brief Lists the device's files into `files`, up to `capacity`; `count` is how many the device has, which
/// can be more than `capacity` (then only `capacity` are written).
save_status_t save_list(save_device_t device, save_file_t *files, uint16_t capacity, uint16_t *count);

/// @brief The file's directory entry, by its whole name. SAVE_NOT_FOUND when there is none.
save_status_t save_find(save_device_t device, const char *name, save_file_t *file);

/// @brief Writes a file, dated with the SMPC's clock. With `overwrite` false a file of the same name is
/// SAVE_EXISTS and stays as it was. An unformatted device is SAVE_UNFORMATTED and nothing is written to it.
save_status_t save_write(save_device_t device, const char *name, const char *comment, save_language_t language,
    const void *data, size_t bytes, bool overwrite);

/// @brief Reads a file into `data`, which has room for `capacity` bytes; `bytes` (when not NULL) is the file's
/// size. A file larger than `capacity` is SAVE_TOO_SMALL and nothing is read.
save_status_t save_read(save_device_t device, const char *name, void *data, size_t capacity, size_t *bytes);

/// @brief Compares a file with `data`: SAVE_OK when every byte is the same, SAVE_NO_MATCH when not.
save_status_t save_verify(save_device_t device, const char *name, const void *data);

/// @brief Deletes a file.
save_status_t save_delete(save_device_t device, const char *name);

/// @brief Formats the device: every file on it is lost. Only after the player says so.
save_status_t save_format(save_device_t device);

/// @brief A directory entry's date, expanded.
void save_file_date(const save_file_t *file, save_date_t *date);

/// @brief SAVE_OK when the name can be written: 1 to SAVE_NAME_MAX bytes before its 0, any of 0x01 to 0xFF (the
/// BIOS takes them all: save.c has the measurement).
save_status_t save_name_check(const char *name);

/// @brief SAVE_OK when the comment can be written: 0 to SAVE_COMMENT_MAX bytes before its 0, any of 0x01 to 0xFF.
save_status_t save_comment_check(const char *comment);

/// @brief The status in words.
const char *save_status_string(save_status_t status);

/// @}

__END_DECLS

#endif /* !_JANUS_SAVE_H_ */
