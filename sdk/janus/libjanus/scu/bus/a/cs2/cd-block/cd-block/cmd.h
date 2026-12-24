/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#ifndef _JANUS_CD_BLOCK_CMD_H_
#define _JANUS_CD_BLOCK_CMD_H_

/// @file
/// @brief CD block command constants, types, and function declarations for the Saturn's CD hardware.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @brief Sector length value 0: 2048-byte sectors, the standard CD-ROM data sector size.
#define SECTOR_LENGTH_2048      (0)
/// @brief Sector length value 1: 2336-byte sectors.
#define SECTOR_LENGTH_2336      (1)
/// @brief Sector length value 2: 2340-byte sectors.
#define SECTOR_LENGTH_2340      (2)
/// @brief Sector length value 3: 2352-byte sectors, the raw CD sector size including subheader.
#define SECTOR_LENGTH_2352      (3)

/* Helpers */
/// @brief Converts a Frame Address Decimal to a Logical Block Address by subtracting 150.
/// @param x A frame address in FAD units.
#define FAD2LBA(x)      ((x) - 150)
/// @brief Converts a Logical Block Address to a Frame Address Decimal by adding 150.
/// @param x A logical block address.
#define LBA2FAD(x)      ((x) + 150)

/* Seek Disc's position (cd_block_cmd_disk_seek(), #496 from upstream's
 * b3e3c0a2): bit 23 set makes the rest a frame address; 0 and 0xFFFFFF are
 * not places on the disc. //? No manual in our set describes the CD block's
 * commands: the native emulator's Seek Disc reads them so */
/// @brief Bit 23 set in a seek position tells the drive the remaining bits are a frame address.
#define CD_BLOCK_POSITION_FAD   0x800000
/// @brief A position by track, 1 to 99, and index in it, 0 to 99, for cd_block_cmd_disk_range_play() and
/// cd_block_cmd_disk_position_seek().
#define CD_BLOCK_POSITION_TRACK(track, index)	((uint32_t)(((track) << 8) | (index)))
/// @brief A play's start or end the program doesn't give: the disc's first or last.
#define CD_BLOCK_POSITION_DEFAULT	0x000000
/// @brief The start or the end of the play before, again: the native restarts that range. //? Not measured on a console.
#define CD_BLOCK_POSITION_KEEP	0xFFFFFF
/// @brief Seek value 0x000000: stops the drive.
#define CD_BLOCK_SEEK_STOP      0x000000
/// @brief Seek value 0xFFFFFF: pauses the drive at the current position.
#define CD_BLOCK_SEEK_PAUSE     0xFFFFFF

/// @brief A frame address on the CD, stored as a 32-bit unsigned integer.
typedef uint32_t fad_t;

/// @brief Hardware information returned by the CD block: drive status, versions, and revision.
typedef struct cd_block_hardware_info {
    /// @brief The CD block's current status code (one of the CD_STATUS_ values).
    uint8_t cd_status;
    /// @brief Hardware flag byte from the CD block.
    uint8_t hw_flag;
    /// @brief Hardware version byte from the CD block.
    uint8_t hw_version;
    /// @brief MPEG decoder version byte from the CD block.
    uint8_t mpeg_version;
    /// @brief Drive version byte from the CD block.
    uint8_t drive_version;
    /* CR4's low byte. Upstream's name and word (8039f827): 0 unless a loaded
     * firmware extension sets it. //? No manual in our set describes the CD
     * block's commands; the native emulator answers 0 (Get Hardware Info) */
    /// @brief CD block revision from CR4's low byte; 0 unless a firmware extension sets it.
    uint8_t cd_block_revision;
} cd_block_hardware_info_t;

/// @brief CD status 0x00: the drive is busy with a command.
#define CD_STATUS_BUSY          0x00
/// @brief CD status 0x01: the drive is paused.
#define CD_STATUS_PAUSE         0x01
/// @brief CD status 0x02: the drive is in standby.
#define CD_STATUS_STANDBY       0x02
/// @brief CD status 0x03: the drive is playing.
#define CD_STATUS_PLAY          0x03
/// @brief CD status 0x04: the drive is seeking.
#define CD_STATUS_SEEK          0x04
/// @brief CD status 0x05: the drive is scanning.
#define CD_STATUS_SCAN          0x05
/// @brief CD status 0x06: the disc tray is open.
#define CD_STATUS_OPEN          0x06
/// @brief CD status 0x07: no disc is present.
#define CD_STATUS_NO_DISC       0x07
/// @brief CD status 0x08: the drive is retrying a failed operation.
#define CD_STATUS_RETRY         0x08
/// @brief CD status 0x09: a non-fatal error occurred.
#define CD_STATUS_ERROR         0x09
/// @brief CD status 0x0A: a fatal error occurred; a hard reset is required.
#define CD_STATUS_FATAL         0x0A /* Fatal error (hard reset required) */
/// @brief Flag bit 0x20: the response is periodic rather than a command response.
#define CD_STATUS_PERI          0x20 /* Periodic response if set, else command response */
/// @brief Set in the CD status byte when the block requests a data transfer.
#define CD_STATUS_TRANS         0x40 /* Data transfer request if set */
/// @brief Set in the CD status byte when the block is still waiting to finish.
#define CD_STATUS_WAIT          0x80
/// @brief CD status byte value 0xFF, returned when the block rejects the command.
#define CD_STATUS_REJECT        0xFF

/// @brief CD block drive state and disc position, as returned by cd_block_cmd_status_get.
typedef struct cd_block_status {
    /// @brief Drive state from CR1 high byte: one of the CD_STATUS_* values.
    uint8_t cd_status;
    /// @brief CR1 low byte of the status response.
    uint8_t flag_and_repeat_count;
    /// @brief CR2 high byte of the status response.
    uint8_t ctrl_addr;
    /// @brief Track number from CR2 low byte of the status response.
    uint8_t track_number;
    /// @brief Index number from CR3 high byte of the status response.
    uint8_t index_number;
    /// @brief Frame address on the disc, assembled from CR3 low byte and CR4.
    fad_t fad;
} cd_block_status_t;

/// @brief Reads the CD block's current drive state and disc position.
/// @chip CD block, command 0x00 written to CR1-CR4, read back from the status registers
/// @param cd_status Pointer to receive the status; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// cd_block_status_t status;
/// int ret = cd_block_cmd_status_get(&status);
/// @endcode
extern int cd_block_cmd_status_get(cd_block_status_t *cd_status);
/// @brief Reads the CD block hardware and firmware version information.
/// @chip CD block, command 0x01 written to CR1-CR4, read back from the status registers
/// @param info Pointer to receive the hardware info; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// cd_block_hardware_info_t info;
/// int ret = cd_block_cmd_hw_info_get(&info);
/// @endcode
extern int cd_block_cmd_hw_info_get(cd_block_hardware_info_t *info);
/// @brief Reads the table of contents size from the disc.
/// @chip CD block, command 0x02 written to CR1-CR4; waits for DRDY in HIRQ
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @param toc_size Pointer to receive the TOC size in words; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// uint8_t status;
/// uint16_t size;
/// int ret = cd_block_cmd_toc_get(&status, &size);
/// @endcode
extern int cd_block_cmd_toc_get(uint8_t *cd_status, uint16_t *toc_size);
/* Session 0 gives the number of sessions and the lead-out's frame address.
 * Session n gives its first track and its start as an LBA (upstream's
 * b0f8a892; //? as the native emulator's Get Session Info reads CR1's low
 * byte, no manual in our set) */
/// @brief Reads session information: session count and start address.
/// @chip CD block, command 0x03 written to CR1-CR4, read back from the status registers
/// @param session_num Session to query; 0 gives session count and lead-out address.
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @param num_sessions Pointer to receive the number of sessions; may be NULL.
/// @param session_lba Pointer to receive the session LBA; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// uint8_t status, count;
/// uint32_t lba;
/// int ret = cd_block_cmd_session_info_get(0, &status, &count, &lba);
/// @endcode
extern int cd_block_cmd_session_info_get(uint8_t session_num, uint8_t *cd_status, uint8_t *num_sessions, uint32_t *session_lba);
/// @brief Initializes the CD system, optionally putting the drive on standby.
/// @chip CD block, command 0x04 written to CR1-CR4
/// @param standby Value written to CR2; 0x0002 puts the drive on standby.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_cd_system_init(0x0002);
/// @endcode
extern int cd_block_cmd_cd_system_init(int16_t standby);
/// @brief The software reset, in cd_block_cmd_cd_system_init_all()'s flags.
#define CD_BLOCK_SYSTEM_INIT_RESET	0x01
/// @brief Initializes the CD system with every field of the command, and waits for the end of the reset it asks for.
/// @chip CD block, command 0x04 written to CR1-CR4; with the reset, ESEL in HIRQ
/// @param flags CR1's low byte: CD_BLOCK_SYSTEM_INIT_RESET or 0.
/// @param standby CR2: the time before the drive stands by.
/// @param ecc CR4's high byte: the error correction's tries.
/// @param retry CR4's low byte: the reads' tries.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_cd_system_init_all(0, 0, 5, 15);
/// @endcode
extern int cd_block_cmd_cd_system_init_all(uint8_t flags, uint16_t standby, uint8_t ecc, uint8_t retry);
/// @brief Opens the disc tray.
/// @chip CD block, command 0x05 written to CR1-CR4
/// @param standby Unused.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_tray_open(0);
/// @endcode
extern int cd_block_cmd_tray_open(int16_t standby);
/// @brief Ends the current data transfer and clears the DRDY interrupt flag.
/// @chip CD block, command 0x06 written to CR1-CR4; clears DRDY and sets CMOK in HIRQ
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_data_transfer_end();
/// @endcode
extern int cd_block_cmd_data_transfer_end(void);
/// @brief Starts playing the disc from a given frame address.
/// @chip CD block, command 0x10 written to CR1-CR4; clears PEND and CSCT in HIRQ
/// @param mode Playback mode, placed in CR3 high byte.
/// @param start_fad Frame address where playback starts.
/// @param num_sectors Number of sectors to play.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_disk_play(0, 0, 1);
/// @endcode
extern int cd_block_cmd_disk_play(int32_t mode, fad_t start_fad, int32_t num_sectors);
/// @brief Plays the disc from a position to another, each by frame address or by track and index.
/// @chip CD block, command 0x10 written to CR1-CR4; clears PEND in HIRQ
/// @param mode CR3's high byte: how many times the range is repeated, 0 to 14, or 15 without end.
/// @param start CD_BLOCK_POSITION_FAD and a frame address, CD_BLOCK_POSITION_TRACK(), CD_BLOCK_POSITION_DEFAULT or
/// CD_BLOCK_POSITION_KEEP.
/// @param end The same, but with CD_BLOCK_POSITION_FAD the number of sectors. The CD block rejects a start by frame
/// address with an end by track.
/// @return 0 on success, CD_STATUS_REJECT when the CD block rejects it, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// // Track 2, whole, and again without end
/// int ret = cd_block_cmd_disk_range_play(15, CD_BLOCK_POSITION_TRACK(2, 1), CD_BLOCK_POSITION_TRACK(2, 99));
/// @endcode
extern int cd_block_cmd_disk_range_play(uint8_t mode, uint32_t start, uint32_t end);
/* A frame address. CD_BLOCK_SEEK_STOP stops the drive and
 * CD_BLOCK_SEEK_PAUSE pauses it (upstream's b3e3c0a2) */
/// @brief Seeks the disc to a frame address, or stops or pauses it.
/// @chip CD block, command 0x11 written to CR1-CR4
/// @param start_play_pos Frame address, CD_BLOCK_SEEK_STOP, or CD_BLOCK_SEEK_PAUSE.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_disk_seek(CD_BLOCK_SEEK_STOP);
/// @endcode
extern int cd_block_cmd_disk_seek(uint32_t start_play_pos);
/// @brief Seeks the disc to a position by frame address or by track and index, and pauses there.
/// @chip CD block, command 0x11 written to CR1-CR4
/// @param position CD_BLOCK_POSITION_FAD and a frame address, CD_BLOCK_POSITION_TRACK(), CD_BLOCK_SEEK_STOP or
/// CD_BLOCK_SEEK_PAUSE.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_disk_position_seek(CD_BLOCK_POSITION_TRACK(2, 1));
/// @endcode
extern int cd_block_cmd_disk_position_seek(uint32_t position);
/// @brief Scans the disc in the given direction.
/// @chip CD block, command 0x12 written to CR1-CR4
/// @param scan_direction Scan direction, placed in CR1 low byte.
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// uint8_t status;
/// int ret = cd_block_cmd_disk_scan(0, &status);
/// @endcode
extern int cd_block_cmd_disk_scan(uint8_t scan_direction, uint8_t *cd_status);
/// @brief Reads subcode data of the given type from the disc.
/// @chip CD block, command 0x20 written to CR1-CR4
/// @param type Subcode type, placed in CR1 low byte.
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @param size_in_words Pointer to receive the data size in words; may be NULL.
/// @param flags Pointer to receive the flags from CR4; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// uint8_t status;
/// uint16_t size, flags;
/// int ret = cd_block_cmd_subcode_get(0, &status, &size, &flags);
/// @endcode
extern int cd_block_cmd_subcode_get(uint8_t type, uint8_t *cd_status, uint16_t *size_in_words, uint16_t *flags);
/// @brief Sets the CD device connection filter.
/// @chip CD block, command 0x30 written to CR1-CR4; filter placed in CR3 high byte
/// @param filter Filter number to connect.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_cd_dev_connection_set(0);
/// @endcode
extern int cd_block_cmd_cd_dev_connection_set(uint8_t filter);
/// @brief Gets the currently connected CD device filter number.
/// @chip CD block, command 0x31 written to CR1-CR4
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @param filter_num Pointer to receive the filter number; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// uint8_t status, filter;
/// int ret = cd_block_cmd_cd_dev_connection_get(&status, &filter);
/// @endcode
extern int cd_block_cmd_cd_dev_connection_get(uint8_t *cd_status, uint8_t *filter_num);
/// @brief Gets the last buffer destination number.
/// @chip CD block, command 0x32 written to CR1-CR4
/// @param cd_status Pointer to receive the status byte; may be NULL.
/// @param buff_num Pointer to receive the buffer number; may be NULL.
/// @return 0 on success, or the error from cd_block_cmd_execute.
///
/// ### Example
/// @code{.c}
/// uint8_t status, buf;
/// int ret = cd_block_cmd_last_buffer_destination_get(&status, &buf);
/// @endcode
extern int cd_block_cmd_last_buffer_destination_get(uint8_t *cd_status, uint8_t *buff_num);
/// @brief Sets a filter's range by frame address and sector count.
/// @chip CD block, command 0x40 written to CR1-CR4; waits for ESEL in HIRQ
/// @param filter Filter number, placed in CR3 high byte.
/// @param fad Frame address of the range start.
/// @param range Number of sectors in the range.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_filter_range_set(0, 0, 100);
/// @endcode
extern int cd_block_cmd_filter_range_set(uint8_t filter, fad_t fad, uint32_t range);

/// @brief Sets subheader filter conditions for a filter.
/// @chip CD block, command 0x42 written to CR1-CR4; waits for ESEL in HIRQ
/// @param channel Channel, placed in CR1 low byte.
/// @param submode_mask Submode mask in CR2 high byte.
/// @param code_info_mask Code info mask in CR2 low byte.
/// @param filter_num Filter number, placed in CR3 high byte.
/// @param file_id File ID, placed in CR3 low byte.
/// @param sub_mode_val Submode value, placed in CR4 high byte.
/// @param code_info_val Code info value, placed in CR4 low byte.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_filter_subheader_conditions_set(0, 0, 0, 0, 0, 0, 0);
/// @endcode
extern int cd_block_cmd_filter_subheader_conditions_set(uint8_t channel, uint8_t submode_mask,
  uint8_t code_info_mask, uint8_t filter_num, uint8_t file_id, uint8_t sub_mode_val,
  uint8_t code_info_val);
/* filter_num is the filter's number, 0 to 23, as in the other commands (#393). The connection's flags
 * (conn_num): bit 0 sets the true connection, bit 1 the false one. */
/// @brief Sets the mode of a filter.
/// @chip CD block, command 0x44 written to CR1-CR4; mode in CR1 low byte, waits for ESEL
/// @param mode Filter mode to set.
/// @param filter_num Filter number (0 to 23), placed in CR3 high byte.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_filter_mode_set(0, 0);
/// @endcode
extern int cd_block_cmd_filter_mode_set(uint8_t mode, uint8_t filter_num);
/// @brief Gets the mode currently set on a filter.
/// @chip CD block, command 0x45 written to CR1-CR4; mode read from CR1 low byte
/// @param filter_num Filter number (0 to 23), placed in CR3 high byte.
/// @param mode Pointer to receive the mode; may be NULL.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// uint8_t mode;
/// int ret = cd_block_cmd_filter_mode_get(0, &mode);
/// @endcode
extern int cd_block_cmd_filter_mode_get(uint8_t filter_num, uint8_t *mode);
/// @brief Sets the true and false partition connections for a filter.
/// @chip CD block, command 0x46 written to CR1-CR4; waits for ESEL in HIRQ
/// @param conn_num Connection flags in CR1 low byte; bit 0 true, bit 1 false.
/// @param true_conn Partition for sectors that pass the filter, in CR2 high byte.
/// @param false_conn Partition for sectors that fail the filter, in CR2 low byte.
/// @param filter_num Filter number (0 to 23), placed in CR3 high byte.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_filter_connection_set(1, 0, 1, 0);
/// @endcode
extern int cd_block_cmd_filter_connection_set(uint8_t conn_num, uint8_t true_conn, uint8_t false_conn, uint8_t filter_num);
/// @brief Gets the true and false partition connections for a filter.
/// @chip CD block, command 0x47 written to CR1-CR4; read from CR2 high and low bytes
/// @param filter_num Filter number (0 to 23), placed in CR3 high byte.
/// @param true_conn Pointer to receive the true partition; may be NULL.
/// @param false_conn Pointer to receive the false partition; may be NULL.
/// @return 0 on success, or a nonzero error status.
///
/// ### Example
/// @code{.c}
/// uint8_t true_conn, false_conn;
/// int ret = cd_block_cmd_filter_connection_get(0, &true_conn, &false_conn);
/// @endcode
extern int cd_block_cmd_filter_connection_get(uint8_t filter_num, uint8_t *true_conn, uint8_t *false_conn);
/// @brief Resets a buffer selector, clearing its contents.
/// @chip CD block, CR1=0x4800|flags, CR3=sel_number<<8, hirq_mask=EFLS
/// @details Waits for the ESEL interrupt flag after the command completes.
/// @param flags Bits OR-ed into the low byte of CR1.
/// @param sel_num The selector number to reset, placed in the high byte of CR3.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_selector_reset(0, 0);
/// @endcode
extern int cd_block_cmd_selector_reset(uint8_t flags, uint8_t sel_num);
/// @brief Reads the buffer size information from the CD block.
/// @chip CD block, CR1=0x5000
/// @param cd_status Output: CD status byte from CR1 high byte. May be NULL.
/// @param block_free_space Output: free space in blocks from CR2. May be NULL.
/// @param max_selectors Output: maximum selectors from CR3 high byte. May be NULL.
/// @param max_blocks Output: maximum blocks from CR4. May be NULL.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// uint8_t cd_st; uint16_t free_blk; uint8_t max_sel; uint16_t max_blk;
/// int ret = cd_block_cmd_buffer_size_get(&cd_st, &free_blk, &max_sel, &max_blk);
/// @endcode
extern int cd_block_cmd_buffer_size_get(uint8_t *cd_status, uint16_t *block_free_space, uint8_t *max_selectors, uint16_t *max_blocks);
/// @brief Reads the number of sectors in the specified buffer.
/// @chip CD block, CR1=0x5100, CR3=buffer_number<<8; result in CR4
/// @param buff_num The buffer number to query, placed in the high byte of CR3.
/// @return Sector count from CR4, or 0 on error.
///
/// ### Example
/// @code{.c}
/// int count = cd_block_cmd_sector_number_get(0);
/// @endcode
extern int cd_block_cmd_sector_number_get(uint8_t buff_num);

/// @brief Sets the sector length for data transfer operations.
/// @chip CD block, CR1=0x6000|size, CR2=size<<8, hirq_mask=ESEL
/// @param size Sector length: 0=2048, 1=2336, 2=2340, 3=2352 bytes.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048);
/// @endcode
extern int cd_block_cmd_sector_length_set(uint8_t size);
/// @brief Reads sector data from the specified buffer.
/// @chip CD block, CR1=0x6100, CR2=sec_offset, CR3=buf_num<<8, CR4=sec_num
/// @param sec_offset Sector offset placed in CR2.
/// @param buf_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_get(0, 0, 150);
/// @endcode
extern int cd_block_cmd_sector_data_get(uint16_t sec_offset, uint8_t buf_num, uint16_t sec_num);
/// @brief Deletes sector data from the specified buffer.
/// @chip CD block, CR1=0x6200, CR2=sec_position, CR3=buf_num<<8, CR4=sec_num, hirq_mask=EHST
/// @param sec_position Sector position placed in CR2.
/// @param buf_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_delete(0, 0, 1);
/// @endcode
extern int cd_block_cmd_sector_data_delete(uint16_t sec_position, uint8_t buf_num, uint16_t sec_num);
/// @brief Reads sector data and deletes it from the buffer in one operation.
/// @chip CD block, CR1=0x6300, CR2=offset, CR3=buff_num<<8, CR4=sec_num, hirq_mask=EHST
/// @param offset Sector offset placed in CR2.
/// @param buff_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_get_delete(0, 0, 1);
/// @endcode
extern int cd_block_cmd_sector_data_get_delete(uint16_t offset, uint8_t buff_num, uint16_t sec_num);
/// @brief Writes sector data to the specified buffer.
/// @chip CD block, CR1=0x6400, CR2=0, CR3=buff_num<<8, CR4=sec_num, hirq_mask=EHST
/// @param buff_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_put(0, 150);
/// @endcode
extern int cd_block_cmd_sector_data_put(uint8_t buff_num, uint16_t sec_num);
/// @brief Copies sector data within the buffer.
/// @chip CD block, CR1=0x6500|dst_filter, CR2=sec_offset, CR3=buff_num<<8, CR4=sec_num
/// @param dst_filter Destination filter OR-ed into the low byte of CR1.
/// @param sec_offset Sector offset placed in CR2.
/// @param buff_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_copy(0, 0, 0, 1);
/// @endcode
extern int cd_block_cmd_sector_data_copy(uint8_t dst_filter, uint16_t sec_offset, uint8_t buff_num, uint16_t sec_num);
/// @brief Moves sector data within the buffer.
/// @chip CD block, CR1=0x6600|dst_filter, CR2=sec_offset, CR3=buff_num<<8, CR4=sec_num
/// @param dst_filter Destination filter OR-ed into the low byte of CR1.
/// @param sec_offset Sector offset placed in CR2.
/// @param buff_num Buffer number placed in the high byte of CR3.
/// @param sec_num Sector number placed in CR4.
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_sector_data_move(0, 0, 0, 1);
/// @endcode
extern int cd_block_cmd_sector_data_move(uint8_t dst_filter, uint16_t sec_offset, uint8_t buff_num, uint16_t sec_num);

/// @brief Aborts the current file operation.
/// @chip CD block, CR1=0x7500, hirq_mask=EFLS
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_file_abort();
/// @endcode
extern int cd_block_cmd_file_abort(void);
/// @brief Starts the disc authentication process.
/// @chip CD block, CR1=0xE000, hirq_mask=EFLS
/// @return 0 on success, nonzero on error.
///
/// ### Example
/// @code{.c}
/// int ret = cd_block_cmd_disk_auth();
/// @endcode
extern int cd_block_cmd_disk_auth(void);
/// @brief Checks the disc authentication result.
/// @chip CD block, CR1=0xE100; disc type returned in status CR2
/// @details Disc type: 0 no disc or not authenticated, 1 audio CD, 2 data CD that is not a Saturn disc,
/// 3 a copied Saturn disc, 4 an original Saturn disc.
/// @param disk_type_auth Output: disc type value from status CR2. May be NULL.
/// @return 1 when the disc type is neither 0 nor 3, 0 when it is, or the command's error.
///
/// ### Example
/// @code{.c}
/// uint16_t disc_type;
/// int ret = cd_block_cmd_auth_check(&disc_type);
/// @endcode
extern int cd_block_cmd_auth_check(uint16_t *disk_type_auth);

/**
 * Get Sector Number in two calls (#951): sends the command for partition buffer_number and returns without waiting
 * for the CD block's answer, so the program works meanwhile. One posted command at a time, a sector's transfer
 * (cd_block_transfer_data_post()) included. Its answer is read by cd_block_cmd_sector_number_collect(). Meanwhile
 * any cd_block_cmd_*() call, from an interrupt handler too, waits for the posted command's answer and keeps it for
 * the collect, so it's safe; while a posted sector's transfer is open (from its post to its end), the commands that
 * move data or take sectors (TOC, subcode, file info, Get, Delete, Get Then Delete, Put and End Data Transfer) return
 * CD_BLOCK_ERROR_POSTED and aren't sent. Not for the slave SH-2: the CD block's calls hold no lock between the CPUs.
 */
/// @chip CD block, CR1=0x5100, CR3=buffer_number<<8
/// @param buffer_number The partition whose sectors are counted.
/// @return 0 when sent, -1 when the block is busy or a posted command wasn't collected.
///
/// ### Example
/// @code{.c}
/// if (cd_block_cmd_sector_number_post(0) == 0) {
/// 	// ... work, and later:
/// 	int sectors = cd_block_cmd_sector_number_collect();
/// }
/// @endcode
extern int cd_block_cmd_sector_number_post(uint8_t buffer_number);

/// @brief Reads the answer of cd_block_cmd_sector_number_post(), waiting for it if it isn't there.
/// @return The partition's sectors, or -1 when nothing was posted, no answer came, or it was REJECT or WAIT, or a
/// periodic report instead of an answer (CD_STATUS_PERI).
///
/// ### Example
/// @code{.c}
/// int sectors = cd_block_cmd_sector_number_collect();
/// if (sectors < 0) {
/// 	// asked again with cd_block_cmd_sector_number_get()
/// }
/// @endcode
extern int cd_block_cmd_sector_number_collect(void);

/// @brief Whether a posted command's answer can be read with no wait: there is none posted, its answer was kept, or
/// HIRQ's CMOK is up.
/// @chip CD block, HIRQ
/// @return true when the collect won't wait for CMOK.
///
/// ### Example
/// @code{.c}
/// if (cd_block_cmd_answered()) {
/// 	int sectors = cd_block_cmd_sector_number_collect();
/// }
/// @endcode
extern bool cd_block_cmd_answered(void);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_CMD_H_ */
