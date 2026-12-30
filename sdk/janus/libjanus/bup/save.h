/**
 *    Name:         save.h
 *    Description:  The save API (#35): a program's saved games by name in the console's backup memory and in a
 *                  backup cartridge, through the BIOS's own backup library (bup.h), so what it writes is what the
 *                  BIOS's memory manager lists, copies and deletes.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     24-12-2026 (0.2.0: save_end, #1027);
 *                  18-12-2026 (0.1.1: an example for every function, #44);
 *                  29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    What it adds over bup.h, whose calls stay as they are under it:
 *    - it is started once, and every call before that says so instead of jumping through a null table; save_end gives
 *      its 24 KB back to the program until the next save_init, wherever that one puts it (#1027);
 *    - it chooses no device: save_connected says which are there and the program picks;
 *    - it never formats on its own: an unformatted device is SAVE_UNFORMATTED, and save_format is a call the
 *      program makes after asking the player, as the BIOS does in its own menu;
 *    - names and comments are checked before the BIOS sees them (save_name_check): a bad one stops at a named
 *      assert in Debug and is SAVE_BAD_NAME or SAVE_BAD_COMMENT in Release;
 *    - the date of a write is the SMPC clock's (smpc_rtc_time_get), as the last INTBACK read it;
 *    - a read never writes past the buffer it is given: the file's size is asked first;
 *    - every status has its words (save_status_string).
 *
 *    A saved game larger than the device's room can be packed record by record as it is written, and unpacked
 *    as it is read, with save_pack.h (#1226); what it gives is what save_write writes.
 */

#ifndef _JANUS_SAVE_H_
#define _JANUS_SAVE_H_

/// @file
/// @brief The save API: named saved games in the console's backup memory and a backup cartridge,
/// through the BIOS's backup library (bup.h). A saved game too large for them is packed with save_pack.h.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <bup.h>

__BEGIN_DECLS

/// @defgroup SAVE Save API
/// @{

/// @brief The work memory the BIOS's backup library takes: bup_t, 16 KB for the library and 8 KB of work
/// area (bup.h). It is the program's and stays the library's from save_init to save_end, so it lives as long as
/// the program saves: a static, lwram_malloc(sizeof(save_work_t)) to keep it out of high work RAM (low work RAM
/// is the CPU's, and the BIOS's library is run by the CPU, so nothing stops it being there), or a block of the
/// heap taken between two scenes and freed after save_end.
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
	/// @brief The call succeeded.
	SAVE_OK              = BUP_OK,
	/// @brief The device is not connected.
	SAVE_NOT_CONNECTED   = BUP_NON,
	/// @brief The device has no file system; call save_format to create one.
	SAVE_UNFORMATTED     = BUP_UNFORMAT,
	/// @brief The device cannot be written to.
	SAVE_WRITE_PROTECTED = BUP_WRITE_PROTECTED,
	/// @brief There is not enough free space for the requested data.
	SAVE_NO_SPACE        = BUP_NOT_ENOUGH_MEMORY,
	/// @brief No file with that name exists on the device.
	SAVE_NOT_FOUND       = BUP_NOT_FOUND,
	/// @brief A file with that name already exists and overwrite was not set.
	SAVE_EXISTS          = BUP_FOUND,
	/// @brief The file's data does not match what was expected (save_verify).
	SAVE_NO_MATCH        = BUP_NO_MATCH,
	/// @brief The device's file system is damaged.
	SAVE_BROKEN          = BUP_BROKEN,
	/// @brief save_init was never called, or save_end was after it.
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
/// connected. A second call does nothing and returns SAVE_OK; after save_end it starts the library anew, in the
/// memory of this call, and reads the devices again.
/// @param work Pointer to the work memory the BIOS library uses; stays the library's until save_end.
/// @return SAVE_OK, on every call; a second call does nothing.
///
/// ### Example
/// @code{.c}
/// static save_work_t save_work; // the library's, from here on
/// save_init(&save_work);
/// @endcode
save_status_t save_init(save_work_t *work);

/// @brief Gives save_init's work memory back to the program: from here on it is free to be used for anything, and
/// every call but save_init says SAVE_NOT_STARTED (save_connected false, save_partitions 0) until the next
/// save_init, with the same memory or another. Before save_init it does nothing. bup.h's own calls go through that
/// memory too: none may be made after this one.
///
/// ### Example
/// @code{.c}
/// // Between two scenes: the 24 KB are the heap's again once the game is saved
/// extern uint32_t progress;
/// save_work_t * const work = malloc(sizeof(save_work_t));
///
/// save_init(work);
/// save_write(SAVE_DEVICE_INTERNAL, "MYGAME", NULL, BUP_LANG_ENGLISH, &progress, sizeof(progress), true);
/// save_end();
/// free(work);
/// @endcode
void save_end(void);

/// @brief Is the device there? false before save_init.
/// @param device The device to check.
/// @return true if the device is connected, false otherwise.
///
/// ### Example
/// @code{.c}
/// static save_work_t save_work;
///
/// save_init(&save_work);
/// if (save_connected(SAVE_DEVICE_INTERNAL)) {
/// 	// the console's backup memory is there
/// }
/// @endcode
bool save_connected(save_device_t device);

/// @brief The device's partitions, as the library counted them at save_init; 0 when it is not connected.
/// @param device The device to query.
/// @return The partition count, or 0 if not connected.
///
/// ### Example
/// @code{.c}
/// static save_work_t save_work;
/// save_init(&save_work);
/// uint16_t partitions = save_partitions(SAVE_DEVICE_CARTRIDGE);
/// // 0 when the cartridge is not connected
/// @endcode
uint16_t save_partitions(save_device_t device);

/// @brief The device's space. SAVE_UNFORMATTED and SAVE_NOT_CONNECTED are the device's state, and nothing is
/// written to it.
/// @param device The device to query.
/// @param space Filled with the device's space information.
/// @return SAVE_OK on success, or the device's state (e.g. SAVE_NOT_CONNECTED).
///
/// ### Example
/// @code{.c}
/// save_space_t space;
/// if (save_space(SAVE_DEVICE_INTERNAL, &space) == SAVE_OK) {
/// 	uint32_t free_bytes = space.free_bytes;
/// }
/// @endcode
save_status_t save_space(save_device_t device, save_space_t *space);

/// @brief How many files of `bytes` bytes fit in what is left, as the library in use counts it (its status call
/// with that size). The BIOS's counts with the size. The SAROO's, which takes its place, gives half its free blocks
/// for any size, in its public source (docs/decisions.md), so there it doesn't say that a file fits: save_write's
/// SAVE_NO_SPACE does. Nor does it say what one file may hold: a cartridge file over 480 KB can damage the SAROO's
/// memory.
/// @param device The device to query.
/// @param bytes The file size in bytes to check.
/// @param count On success, set to how many files of that size fit.
/// @return SAVE_OK on success, or the device's state.
///
/// ### Example
/// @code{.c}
/// uint32_t count;
/// if ((save_fits(SAVE_DEVICE_INTERNAL, 4096, &count) == SAVE_OK) && (count > 0)) {
/// 	// a file of 4096 bytes fits, as the library counts it
/// }
/// @endcode
save_status_t save_fits(save_device_t device, size_t bytes, uint32_t *count);

/// @brief Lists the device's files into `files`, up to `capacity`; `count` is how many the device has, which
/// can be more than `capacity` (then only `capacity` are written).
/// @param device The device to list.
/// @param files Array to receive directory entries.
/// @param capacity Maximum entries to write into files.
/// @param count Set to the total number of files on the device.
/// @return SAVE_OK on success, or the device's state.
///
/// ### Example
/// @code{.c}
/// static save_file_t files[16];
/// uint16_t count;
/// if (save_list(SAVE_DEVICE_INTERNAL, files, 16, &count) == SAVE_OK) {
/// 	// files holds the first of them, up to 16; count is how many the device has
/// }
/// @endcode
save_status_t save_list(save_device_t device, save_file_t *files, uint16_t capacity, uint16_t *count);

/// @brief The file's directory entry, by its whole name. SAVE_NOT_FOUND when there is none.
/// @param device The device to search.
/// @param name The exact file name to find.
/// @param file On success, set to the file's directory entry.
/// @return SAVE_OK if found, SAVE_NOT_FOUND otherwise, or the device's state.
///
/// ### Example
/// @code{.c}
/// save_file_t file;
/// save_status_t st = save_find(SAVE_DEVICE_INTERNAL, "SAVE01", &file);
/// if (st == SAVE_OK) {
/// 	// file is set to the directory entry
/// }
/// @endcode
save_status_t save_find(save_device_t device, const char *name, save_file_t *file);

/// @brief Writes a file, dated with the SMPC's clock. With `overwrite` false a file of the same name is
/// SAVE_EXISTS and stays as it was. An unformatted device is SAVE_UNFORMATTED and nothing is written to it.
/// Data that doesn't fit can be packed first (save_pack.h).
/// @param device The device to write to.
/// @param name The file name, 1 to SAVE_NAME_MAX characters.
/// @param comment The comment, 0 to SAVE_COMMENT_MAX characters, or NULL.
/// @param language The comment's language.
/// @param data Pointer to the data to write.
/// @param bytes The number of bytes to write.
/// @param overwrite true to replace an existing file, false to refuse.
/// @return SAVE_OK on success, or an error status.
///
/// ### Example
/// @code{.c}
/// static uint8_t progress[1024]; // the game's own data
/// save_status_t status = save_write(SAVE_DEVICE_INTERNAL, "SAVE01", "STAGE 3", BUP_LANG_ENGLISH, progress,
/// 	sizeof progress, false);
/// @endcode
save_status_t save_write(save_device_t device, const char *name, const char *comment, save_language_t language,
    const void *data, size_t bytes, bool overwrite);

/// @brief Reads a file into `data`, which has room for `capacity` bytes; `bytes` (when not NULL) is the file's
/// size. A file larger than `capacity` is SAVE_TOO_SMALL and nothing is read.
/// @param device The device to read from.
/// @param name The exact file name to read.
/// @param data Buffer to receive the file's data.
/// @param capacity The size of the data buffer in bytes.
/// @param bytes On success, set to the file's size; may be NULL.
/// @return SAVE_OK on success, SAVE_TOO_SMALL if capacity is too small.
///
/// ### Example
/// @code{.c}
/// static uint8_t buffer[4096];
/// size_t bytes;
/// save_status_t st = save_read(SAVE_DEVICE_INTERNAL, "SAVE01", buffer, sizeof(buffer), &bytes);
/// if (st == SAVE_OK) {
/// 	// bytes is the file's size
/// }
/// @endcode
save_status_t save_read(save_device_t device, const char *name, void *data, size_t capacity, size_t *bytes);

/// @brief Compares a file with `data`: SAVE_OK when every byte is the same, SAVE_NO_MATCH when not.
/// @param device The device holding the file.
/// @param name The exact file name to verify.
/// @param data The expected data to compare against.
/// @return SAVE_OK when every byte matches, SAVE_NO_MATCH when one differs, or the name's or the
/// device's status.
///
/// ### Example
/// @code{.c}
/// static uint8_t expected[1024]; // program's own data
/// save_status_t st = save_verify(SAVE_DEVICE_INTERNAL, "SAVE01", expected);
/// if (st == SAVE_NO_MATCH) {
/// 	// data differs
/// }
/// @endcode
save_status_t save_verify(save_device_t device, const char *name, const void *data);

/// @brief Deletes a file.
/// @param device The device to delete from.
/// @param name The exact file name to delete.
/// @return SAVE_OK on success, or an error status.
///
/// ### Example
/// @code{.c}
/// save_status_t st = save_delete(SAVE_DEVICE_INTERNAL, "SAVE01");
/// if (st != SAVE_OK) {
/// 	// handle error
/// }
/// @endcode
save_status_t save_delete(save_device_t device, const char *name);

/// @brief Formats the device: every file on it is lost. Only after the player says so.
/// @param device The device to format.
/// @return SAVE_OK on success, or an error status.
///
/// ### Example
/// @code{.c}
/// // only after the player says so
/// save_status_t st = save_format(SAVE_DEVICE_CARTRIDGE);
/// if (st != SAVE_OK) {
/// 	// handle error
/// }
/// @endcode
save_status_t save_format(save_device_t device);

/// @brief A directory entry's date, expanded by the library: all zeros while it is not started.
/// @param file The directory entry whose date to expand.
/// @param date On return, set to the expanded date.
///
/// ### Example
/// @code{.c}
/// extern const save_file_t entry; // from save_find or save_list
/// save_date_t date;
/// save_file_date(&entry, &date);
/// uint32_t year = 1980 + date.year;
/// @endcode
void save_file_date(const save_file_t *file, save_date_t *date);

/// @brief SAVE_OK when the name can be written: 1 to SAVE_NAME_MAX bytes before its 0, any of 0x01 to 0xFF (the
/// BIOS takes them all: save.c has the measurement).
/// @param name The name to check, or NULL.
/// @return SAVE_OK if valid, SAVE_BAD_NAME otherwise.
///
/// ### Example
/// @code{.c}
/// if (save_name_check("SAVE01") != SAVE_OK) {
/// 	// SAVE_BAD_NAME: empty, or longer than SAVE_NAME_MAX
/// }
/// @endcode
save_status_t save_name_check(const char *name);

/// @brief SAVE_OK when the comment can be written: 0 to SAVE_COMMENT_MAX bytes before its 0, any of 0x01 to 0xFF.
/// @param comment The comment to check, or NULL for no comment.
/// @return SAVE_OK if valid, SAVE_BAD_COMMENT otherwise.
///
/// ### Example
/// @code{.c}
/// const char *why = save_status_string(save_comment_check("STAGE 3"));
/// @endcode
save_status_t save_comment_check(const char *comment);

/// @brief The status in words.
/// @param status The status to convert.
/// @return A human-readable string for the status.
///
/// ### Example
/// @code{.c}
/// save_status_t status = save_delete(SAVE_DEVICE_INTERNAL, "SAVE01");
/// if (status != SAVE_OK) {
/// 	const char *why = save_status_string(status);
/// }
/// @endcode
const char *save_status_string(save_status_t status);

/// @}

__END_DECLS

#endif /* !_JANUS_SAVE_H_ */
