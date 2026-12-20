/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#ifndef _JANUS_CD_BLOCK_H_
#define _JANUS_CD_BLOCK_H_

/// @file
/// @brief CD block: disc reads, sector size, read and service hooks, and audio track playback.

#include <stdbool.h>
#include <stdint.h>

#include <cpu/dmac.h>

#include <cd-block/cmd.h>

/// @brief The logical block size of the CD file system: 2048 bytes.
#define CDFS_SECTOR_SIZE (2048U)

__BEGIN_DECLS

/**
 * Initialize the cd block subsystem.
 *
 * It resets the CD block: every partition is emptied, and the filters and the drive's connection are as at power on.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_init();
/// if (ret != 0) {
/// 	// handle failure: ret is a negative CD block status
/// }
/// @endcode
extern int cd_block_init(void);

/**
 * Whether cd_block_init() has returned 0 since the program started. open() (fopen()) calls cd_block_init() only when
 * it hasn't, so a program that set the CD block up, or keeps sectors in it, doesn't lose them to its first open()
 * (#394, Sebastian Toyos, 01-12-2026), and one that never calls cd_block_init() still reads files.
 */
/// @return true if cd_block_init() has returned 0, false otherwise.
///
/// ### Example
/// @code{.c}
/// if (!cd_block_initialized()) {
/// 	int ret = cd_block_init();
/// 	if (ret != 0) {
/// 		// handle failure
/// 	}
/// }
/// @endcode
extern bool cd_block_initialized(void);

/**
 * Return if the cd block is busy for commands (HIRQ & CMOK) == false
 */
/// @return true when the CD block is busy for commands ((HIRQ & CMOK) == 0), false otherwise.
///
/// ### Example
/// @code{.c}
/// if (cd_block_busy()) {
/// 	// wait for the CD block to become ready before sending a command
/// }
/// @endcode
extern bool cd_block_busy(void);

/**
 * Bypass copy protection (by using JHL and CyberWarriorX exploit).
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_security_bypass();
/// if (ret != 0) {
/// 	// handle failure: ret is a negative CD block status
/// }
/// @endcode
extern int cd_block_security_bypass(void);

/**
 * Transfer data from CD-block buffer to memory.
 *
 * One sector for each Get Then Delete Sector Data (0x63), however long the buffer: a SAROO may give old bytes
 * for a command of several (#392). The sectors must be in the buffer already.
 *
 * @param offset        Offset from current FAD.
 * @param buffer_number Number of buffer to start reading.
 * @param output_buffer Buffer where data will be recorded.
 * @param buffer_length Size of the buffer where data will be recorded.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// // after the sector was read into the CD block's buffer 0
/// static uint8_t sector[CDFS_SECTOR_SIZE];
/// if (cd_block_transfer_data(0, 0, sector, CDFS_SECTOR_SIZE) != 0) {
/// 	// the transfer failed
/// }
/// @endcode
extern int cd_block_transfer_data(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length);

/**
 * Transfer data from CD-block buffer to memory using dmac.
 *
 * One sector for each Get Then Delete Sector Data (0x63), however long the buffer: a SAROO may give old bytes
 * for a command of several (#392). The sectors must be in the buffer already.
 *
 * @param offset        Offset from current FAD.
 * @param buffer_number Number of buffer to start reading.
 * @param output_buffer Buffer where data will be recorded.
 * @param buffer_length Size of the buffer where data will be recorded.
 * @param ch            DMA channel to be used on the transfer.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// uint8_t sector[CDFS_SECTOR_SIZE];
/// // the buffer's first sector, cd_block_sector_read's way, over CPU-DMAC channel 1
/// if (cd_block_transfer_data_dmac(0, 0, sector, sizeof sector, 1) != 0) {
/// 	// a negative CD block status
/// }
/// @endcode
extern int cd_block_transfer_data_dmac(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length, cpu_dmac_channel_t ch);

/**
 * Read a sector to a memory location. This function initialize and spins the
 * disk to retrieve data.
 *
 * @param fad           FAD to start reading from.
 * @param output_buffer Buffer where data will be recorded.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// fad_t fad = 0;
/// uint8_t sector[CDFS_SECTOR_SIZE];
/// if (cd_block_sector_read(fad, sector) != 0)
/// 	return;	// negative: a CD block status
/// @endcode
extern int cd_block_sector_read(fad_t fad, void *output_buffer);

/**
 * Read multiple sectors to a memory location. This function initialize and
 * spins the disk to retrieve data.
 *
 * @param output_buffer Buffer where data will be recorded.
 * @param length        Length of buffer in bytes.
 * @param fad           FAD to start reading from.
 */
/// @return 0 on success, or a negative CD block status on failure.
///
/// ### Example
/// @code{.c}
/// fad_t fad = 0;
/// uint8_t buffer[4 * CDFS_SECTOR_SIZE];
/// if (cd_block_sectors_read(fad, buffer, sizeof(buffer)) != 0)
/// 	return;
/// @endcode
extern int cd_block_sectors_read(fad_t fad, void *output_buffer, uint32_t length);

/**
 * What reads the disc all the time, such as a sound that plays from it (codec/stream.h), shares the drive's one
 * pickup with the reads above, and with those that go through them (the file system's, fopen's, fs_load()'s), by
 * taking their place (#17, Sebastian Toyos, 30-11-2026). While a hook is set, cd_block_sector_read() and
 * cd_block_sectors_read() call it and return what it does, 0 or an error, and do nothing else.
 *
 * They couldn't be left to run while the drive reads for something else: they connect the drive to their filter
 * before they give it their own range, so a sector of the other range that comes between the two goes to them as
 * their file's first. With no hook (NULL, as at the program's start) they read as they always have.
 */
typedef int (*cd_block_read_hook_t)(fad_t fad, void *output_buffer, uint32_t length);

/// @brief Sets the hook that replaces cd_block_sector_read() and cd_block_sectors_read().
/// @param hook The hook function, or NULL to restore normal reads.
///
/// ### Example
/// @code{.c}
/// cd_block_read_hook_set(NULL);
/// @endcode
extern void cd_block_read_hook_set(cd_block_read_hook_t hook);

/**
 * The hook set, or NULL: whose the drive is. The background reads (cd-block/read.h) don't start while another's hook
 * is set (#682, Sebastian Toyos, 10-12-2026).
 *
 * @returns The hook cd_block_read_hook_set() set last, or NULL when the reads are the CD block's own.
 *
 * ### Example
 * @code{.c}
 * if (cd_block_read_hook_get() == NULL) {
 * 	cd_block_read_hook_set(my_hook);
 * }
 * @endcode
 */
extern cd_block_read_hook_t cd_block_read_hook_get(void);

/**
 * What a program does for a long time with what it read, such as fs_load()'s check and unpacking of a packed file,
 * may leave what reads the disc all the time without its turn for longer than it can wait: a sound that plays from
 * the disc runs out after the time of its feed, 464 ms by default (codec/stream.h). Such work calls
 * cd_block_service() every so often, and that calls the hook that reader set, which takes its turn and returns
 * (#394, Sebastian Toyos, 01-12-2026). With no hook (NULL, as at the program's start) it does nothing.
 *
 * cd_block_service_wanted() says whether a hook is set, so the work can go its faster way when none is.
 * Not from an interrupt handler, nor from the read hook: the hook is the reader's own code.
 */
typedef void (*cd_block_service_hook_t)(void);

/// @brief Sets the hook that cd_block_service() calls to give the reader its turn.
/// @param hook The hook function, or NULL to disable servicing.
///
/// ### Example
/// @code{.c}
/// cd_block_service_hook_set(NULL);
/// @endcode
extern void cd_block_service_hook_set(cd_block_service_hook_t hook);
/// @brief Whether a service hook is set.
/// @return true when a service hook is set, false otherwise.
///
/// ### Example
/// @code{.c}
/// bool wanted = cd_block_service_wanted();
/// @endcode
extern bool cd_block_service_wanted(void);
/// @brief Calls the service hook so a long read gives the disc reader its turn.
///
/// ### Example
/// @code{.c}
/// cd_block_service();
/// @endcode
extern void cd_block_service(void);

/**
 * The CD's audio (#108): Sebastian Toyos, 23-11-2026.
 *
 * The CD block plays the disc's audio tracks by itself: their samples go straight to the SCSP's external
 * input, with no CPU work and no sound RAM. They are silent until the SCSP lets them through:
 * scsp_sound_cdda_level_set() (scsp.h), with Janus's sound driver running (scsp_sound_init()).
 *
 * There is one pickup: while a track plays the drive reads no data. A data read meanwhile
 * (cd_block_sector_read(), cd_block_sectors_read(), the file system) takes the pickup: the track stops, the
 * data is read, and the drive pauses after it; the track does not come back by itself, the program plays it
 * again. Measured in the emulator (sdk/tests/cdda); the console waits on #1-#3.
 *
 * What these return: 0, a negative CD block status (as cd_block_cmd_*), or one of these.
 */
#define CD_BLOCK_CDDA_ERROR_ARGUMENT	(-0x100)	/* a track out of 2-99, last before first, or a repeat over 15 */
/// @brief Returned when the CD block refused the command (status 0xFF).
#define CD_BLOCK_CDDA_ERROR_REJECTED	(-0x101)	/* the CD block refused the command (status 0xFF) */

/* The tracks an audio range may span: track 1 is the program's data. */
/// @brief The first playable audio track: 2 (track 1 is the data).
#define CD_BLOCK_CDDA_TRACK_FIRST	2
/// @brief The last playable audio track: 99.
#define CD_BLOCK_CDDA_TRACK_LAST	99

/* repeat: 0 plays the range once, 1 to 14 that many times more, CD_BLOCK_CDDA_REPEAT_FOREVER until the program
 * stops it. //? The emulator's rule (its CD block counts repeats up to 14 and never reaches 15); not measured
 * on the console. */
/// @brief Repeat value that plays the range until the program stops it: 15.
#define CD_BLOCK_CDDA_REPEAT_FOREVER	15

/// @brief Returned by cd_block_cdda_track_cue() when the disc has no audio track of that number.
#define CD_BLOCK_CDDA_ERROR_ABSENT	(-0x102)

/// @brief The first track a TOC has, and so the lowest cd_block_cdda_track_cue() may name: 1 (Red Book).
#define CD_BLOCK_TOC_TRACK_FIRST	1
/// @brief The last track a TOC has, and so the highest cd_block_cdda_track_cue() may name: 99 (Red Book).
#define CD_BLOCK_TOC_TRACK_LAST		99

/* The disc's table of contents as Get TOC (02H) gives it through the data transfer register: a longword for
 * each of tracks 1 to 99, then the first track's, the last track's and the lead-out's (the emulator's Get TOC,
 * emu/src/system_bus/system_bus.cpp, _cdTranslateToc). A track's longword is its Q subchannel's CONTROL and ADR in
 * the high byte and its start's FAD in the low 24 bits, or FFFFFFFFH when the disc has no such track. //? No manual
 * in our set describes the CD block's commands (cd-block_cdda.c). */
/// @brief The longwords of the TOC: 99 tracks, the first and last track's, the lead-out's.
#define CD_BLOCK_TOC_ENTRIES		102
/// @brief A track's TOC longword when the disc has no track of that number.
#define CD_BLOCK_TOC_ABSENT		0xFFFFFFFFUL
/// @brief The data track bit of a TOC longword: CONTROL's 0100B (IEC 60908, the Q subchannel), in the high byte's
/// bits 7-4.
#define CD_BLOCK_TOC_DATA		0x40000000UL

/// @brief The disc's TOC (CD_BLOCK_TOC_ENTRIES longwords).
typedef struct cd_block_toc {
        /// @brief Tracks 1 to 99 at 0 to 98, then the first track's, the last track's and the lead-out's.
        uint32_t entries[CD_BLOCK_TOC_ENTRIES];
} cd_block_toc_t;

/**
 * Reads the disc's TOC: Get TOC (02H), its CD_BLOCK_TOC_ENTRIES longwords from the data transfer register, then
 * End Data Transfer (06H).
 */
/// @param toc Filled with the TOC.
/// @return 0, or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// cd_block_toc_t toc;
/// if (cd_block_toc_get(&toc) == 0) {
/// 	uint32_t entry = toc.entries[CD_BLOCK_CDDA_TRACK_FIRST - 1]; // track 2's
/// 	bool audio = (entry != CD_BLOCK_TOC_ABSENT) && ((entry & CD_BLOCK_TOC_DATA) == 0);
/// }
/// @endcode
extern int cd_block_toc_get(cd_block_toc_t *toc);

/**
 * Puts the pickup at an audio track: ends any file transfer and data transfer the CD block has going (Abort File,
 * 75H, and End Data Transfer, 06H), reads the TOC (cd_block_toc_get()), and when the disc has track as an audio
 * track, seeks to its index 0 (Seek Disc, 11H, by track and index). A data track doesn't count.
 */
/// @param track The track, 1 to 99.
/// @return 0 when the pickup went to the track, CD_BLOCK_CDDA_ERROR_ABSENT when the disc has no audio track of
///  that number, CD_BLOCK_CDDA_ERROR_ARGUMENT for a track out of 1-99, or a negative CD block status.
///
/// ### Example
/// @code{.c}
/// if (cd_block_cdda_track_cue(CD_BLOCK_CDDA_TRACK_FIRST) == 0) {
/// 	// the head waits at track 2: cd_block_cdda_play starts it at once
/// }
/// @endcode
extern int cd_block_cdda_track_cue(uint8_t track);

/**
 * Leaves the program for the boot ROM's CD player and doesn't return: HIRQ written with 0BE1H, then Get Status
 * (00H), Initialize CD System (04H) with its parameters at 0, Abort File (75H), and the boot ROM's CD player
 * (bios_cd_player_execute()). The writes before the jump are what SGL's SYS_Exit makes (spec/sgl/system.md).
 *
 * ### Example
 * @code{.c}
 * cd_block_cd_player_exit();
 * @endcode
 */
__noreturn extern void cd_block_cd_player_exit(void);

/**
 * Plays tracks first to last (both included) from the first's start to the last's end, then again repeat
 * times. When it ends the drive pauses and the CD block raises PEND in HIRQ (cleared here first).
 */
/// @param first First audio track to play, 2 to 99 (track 1 is the data).
/// @param last Last audio track to play, 2 to 99, not before first.
/// @param repeat 0 plays the range once, 1 to 14 that many times more, 15 until stopped.
/// @return 0, a negative CD block status, CD_BLOCK_CDDA_ERROR_ARGUMENT when an argument is
///  out of range, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_FIRST, CD_BLOCK_CDDA_TRACK_LAST, 0);
/// if (status != 0)
/// 	return;
/// @endcode
extern int cd_block_cdda_play(uint8_t first, uint8_t last, uint8_t repeat);

/**
 * Holds the pickup where it is: the audio stops at once and the drive keeps spinning (status PAUSE). The CD
 * block has no command that our sources describe to go on with a range from where it paused: the next
 * cd_block_cdda_play() starts from its first track's start.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_pause();
/// if (status != 0) {
/// 	// status: a negative CD block status or CD_BLOCK_CDDA_ERROR_REJECTED
/// }
/// @endcode
extern int cd_block_cdda_pause(void);

/**
 * Stops the drive's motor: the audio stops (status STANDBY). The next play or read spins it up first.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
///
/// ### Example
/// @code{.c}
/// int status = cd_block_cdda_stop();
/// if (status != 0) {
/// 	// status: a negative CD block status or CD_BLOCK_CDDA_ERROR_REJECTED
/// }
/// @endcode
extern int cd_block_cdda_stop(void);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_H_ */
