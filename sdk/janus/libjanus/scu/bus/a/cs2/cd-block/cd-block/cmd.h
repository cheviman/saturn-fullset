/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#ifndef _JANUS_CD_BLOCK_CMD_H_
#define _JANUS_CD_BLOCK_CMD_H_

#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

#define SECTOR_LENGTH_2048      (0)
#define SECTOR_LENGTH_2336      (1)
#define SECTOR_LENGTH_2340      (2)
#define SECTOR_LENGTH_2352      (3)

/* Helpers */
#define FAD2LBA(x)      ((x) - 150)
#define LBA2FAD(x)      ((x) + 150)

/* Seek Disc's position (cd_block_cmd_disk_seek(), #496 from upstream's
 * b3e3c0a2): bit 23 set makes the rest a frame address; 0 and 0xFFFFFF are
 * not places on the disc. //? No manual in our set describes the CD block's
 * commands: the native emulator's Seek Disc reads them so */
#define CD_BLOCK_POSITION_FAD   0x800000
#define CD_BLOCK_SEEK_STOP      0x000000
#define CD_BLOCK_SEEK_PAUSE     0xFFFFFF

typedef uint32_t fad_t;

typedef struct cd_block_hardware_info {
    uint8_t cd_status;
    uint8_t hw_flag;
    uint8_t hw_version;
    uint8_t mpeg_version;
    uint8_t drive_version;
    /* CR4's low byte. Upstream's name and word (8039f827): 0 unless a loaded
     * firmware extension sets it. //? No manual in our set describes the CD
     * block's commands; the native emulator answers 0 (Get Hardware Info) */
    uint8_t cd_block_revision;
} cd_block_hardware_info_t;

#define CD_STATUS_BUSY          0x00
#define CD_STATUS_PAUSE         0x01
#define CD_STATUS_STANDBY       0x02
#define CD_STATUS_PLAY          0x03
#define CD_STATUS_SEEK          0x04
#define CD_STATUS_SCAN          0x05
#define CD_STATUS_OPEN          0x06
#define CD_STATUS_NO_DISC       0x07
#define CD_STATUS_RETRY         0x08
#define CD_STATUS_ERROR         0x09
#define CD_STATUS_FATAL         0x0A /* Fatal error (hard reset required) */
#define CD_STATUS_PERI          0x20 /* Periodic response if set, else command response */
#define CD_STATUS_TRANS         0x40 /* Data transfer request if set */
#define CD_STATUS_WAIT          0x80
#define CD_STATUS_REJECT        0xFF

typedef struct cd_block_status {
    uint8_t cd_status;
    uint8_t flag_and_repeat_count;
    uint8_t ctrl_addr;
    uint8_t track_number;
    uint8_t index_number;
    fad_t fad;
} cd_block_status_t;

extern int cd_block_cmd_status_get(cd_block_status_t *cd_status);
extern int cd_block_cmd_hw_info_get(cd_block_hardware_info_t *info);
extern int cd_block_cmd_toc_get(uint8_t *cd_status, uint16_t *toc_size);
/* Session 0 gives the number of sessions and the lead-out's frame address.
 * Session n gives its first track and its start as an LBA (upstream's
 * b0f8a892; //? as the native emulator's Get Session Info reads CR1's low
 * byte, no manual in our set) */
extern int cd_block_cmd_session_info_get(uint8_t session_num, uint8_t *cd_status, uint8_t *num_sessions, uint32_t *session_lba);
extern int cd_block_cmd_cd_system_init(int16_t standby);
extern int cd_block_cmd_tray_open(int16_t standby);
extern int cd_block_cmd_data_transfer_end(void);
extern int cd_block_cmd_disk_play(int32_t mode, fad_t start_fad, int32_t num_sectors);
/* A frame address. CD_BLOCK_SEEK_STOP stops the drive and
 * CD_BLOCK_SEEK_PAUSE pauses it (upstream's b3e3c0a2) */
extern int cd_block_cmd_disk_seek(uint32_t start_play_pos);
extern int cd_block_cmd_disk_scan(uint8_t scan_direction, uint8_t *cd_status);
extern int cd_block_cmd_subcode_get(uint8_t type, uint8_t *cd_status, uint16_t *size_in_words, uint16_t *flags);
extern int cd_block_cmd_cd_dev_connection_set(uint8_t filter);
extern int cd_block_cmd_cd_dev_connection_get(uint8_t *cd_status, uint8_t *filter_num);
extern int cd_block_cmd_last_buffer_destination_get(uint8_t *cd_status, uint8_t *buff_num);
extern int cd_block_cmd_filter_range_set(uint8_t filter, fad_t fad, uint32_t range);

extern int cd_block_cmd_filter_subheader_conditions_set(uint8_t channel, uint8_t submode_mask,
  uint8_t code_info_mask, uint8_t filter_num, uint8_t file_id, uint8_t sub_mode_val,
  uint8_t code_info_val);
/* filter_num is the filter's number, 0 to 23, as in the other commands (#393). The connection's flags
 * (conn_num): bit 0 sets the true connection, bit 1 the false one. */
extern int cd_block_cmd_filter_mode_set(uint8_t mode, uint8_t filter_num);
extern int cd_block_cmd_filter_mode_get(uint8_t filter_num, uint8_t *mode);
extern int cd_block_cmd_filter_connection_set(uint8_t conn_num, uint8_t true_conn, uint8_t false_conn, uint8_t filter_num);
extern int cd_block_cmd_filter_connection_get(uint8_t filter_num, uint8_t *true_conn, uint8_t *false_conn);
extern int cd_block_cmd_selector_reset(uint8_t flags, uint8_t sel_num);
extern int cd_block_cmd_buffer_size_get(uint8_t *cd_status, uint16_t *block_free_space, uint8_t *max_selectors, uint16_t *max_blocks);
extern int cd_block_cmd_sector_number_get(uint8_t buff_num);

extern int cd_block_cmd_sector_length_set(uint8_t size);
extern int cd_block_cmd_sector_data_get(uint16_t sec_offset, uint8_t buf_num, uint16_t sec_num);
extern int cd_block_cmd_sector_data_delete(uint16_t sec_position, uint8_t buf_num, uint16_t sec_num);
extern int cd_block_cmd_sector_data_get_delete(uint16_t offset, uint8_t buff_num, uint16_t sec_num);
extern int cd_block_cmd_sector_data_put(uint8_t buff_num, uint16_t sec_num);
extern int cd_block_cmd_sector_data_copy(uint8_t dst_filter, uint16_t sec_offset, uint8_t buff_num, uint16_t sec_num);
extern int cd_block_cmd_sector_data_move(uint8_t dst_filter, uint16_t sec_offset, uint8_t buff_num, uint16_t sec_num);

extern int cd_block_cmd_file_abort(void);
extern int cd_block_cmd_disk_auth(void);
extern int cd_block_cmd_auth_check(uint16_t *disk_type_auth);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_CMD_H_ */
