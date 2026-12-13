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
 * @param standby Controls the time before the CD stops moving while idle
 *                (default timer is 0x1000).
 *
 * It resets the CD block: every partition is emptied, and the filters and the drive's connection are as at power on.
 */
/// @return 0 on success, or a negative CD block status on failure.
extern int cd_block_init(void);

/**
 * Whether cd_block_init() has returned 0 since the program started. open() (fopen()) calls cd_block_init() only when
 * it hasn't, so a program that set the CD block up, or keeps sectors in it, doesn't lose them to its first open()
 * (#394, Sebastian Toyos, 01-12-2026), and one that never calls cd_block_init() still reads files.
 */
/// @return true if cd_block_init() has returned 0, false otherwise.
extern bool cd_block_initialized(void);

/**
 * Return if the cd block is busy for commands (HIRQ & CMOK) == false
 */
/// @return true when the CD block is busy for commands ((HIRQ & CMOK) == 0), false otherwise.
extern bool cd_block_busy(void);

/**
 * Bypass copy protection (by using JHL and CyberWarriorX exploit).
 */
/// @return 0 on success, or a negative CD block status on failure.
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
extern int cd_block_transfer_data_dmac(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length, cpu_dmac_channel_t ch);

/**
 * Read a sector to a memory location. This function initialize and spins the
 * disk to retrieve data.
 *
 * @param fad           FAD to start reading from.
 * @param output_buffer Buffer where data will be recorded.
 */
/// @return 0 on success, or a negative CD block status on failure.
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
/// @par Example
/// @code{.c}
/// cd_block_read_hook_set(NULL);
/// @endcode
extern void cd_block_read_hook_set(cd_block_read_hook_t hook);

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
/// @par Example
/// @code{.c}
/// cd_block_service_hook_set(NULL);
/// @endcode
extern void cd_block_service_hook_set(cd_block_service_hook_t hook);
/// @brief Whether a service hook is set.
/// @return true when a service hook is set, false otherwise.
/// @par Example
/// @code{.c}
/// bool wanted = cd_block_service_wanted();
/// @endcode
extern bool cd_block_service_wanted(void);
/// @brief Calls the service hook so a long read gives the disc reader its turn.
/// @par Example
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

/**
 * Plays tracks first to last (both included) from the first's start to the last's end, then again repeat
 * times. When it ends the drive pauses and the CD block raises PEND in HIRQ (cleared here first).
 */
/// @param first First audio track to play, 2 to 99 (track 1 is the data).
/// @param last Last audio track to play, 2 to 99, not before first.
/// @param repeat 0 plays the range once, 1 to 14 that many times more, 15 until stopped.
/// @return 0, a negative CD block status, CD_BLOCK_CDDA_ERROR_ARGUMENT when an argument is
///  out of range, or CD_BLOCK_CDDA_ERROR_REJECTED.
extern int cd_block_cdda_play(uint8_t first, uint8_t last, uint8_t repeat);

/**
 * Holds the pickup where it is: the audio stops at once and the drive keeps spinning (status PAUSE). The CD
 * block has no command that our sources describe to go on with a range from where it paused: the next
 * cd_block_cdda_play() starts from its first track's start.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
extern int cd_block_cdda_pause(void);

/**
 * Stops the drive's motor: the audio stops (status STANDBY). The next play or read spins it up first.
 */
/// @return 0, a negative CD block status, or CD_BLOCK_CDDA_ERROR_REJECTED.
extern int cd_block_cdda_stop(void);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_H_ */
