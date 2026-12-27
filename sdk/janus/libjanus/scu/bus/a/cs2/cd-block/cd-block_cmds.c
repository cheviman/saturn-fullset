/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#include <cd-block.h>

#include <smpc/smc.h>

#include "cd-block-internal.h"

/* How long the software reset is waited for: _answer_wait()'s count (cd-block_execute.c), seconds. */
#define RESET_WAIT_READS        0x00240000

/* A reply's status is CR1's high byte: a code in its low nibble (CD_STATUS_BUSY to CD_STATUS_FATAL) under the flags
 * CD_STATUS_PERI, CD_STATUS_TRANS and CD_STATUS_WAIT, as cd_block_cmd_execute() and cd_block_cmd_status_get() read
 * it. CR1's low byte is the report's flags and repeat count, or a command's own data: never the status. libyaul's
 * check read the low byte and tested the codes as bit masks, so a repeat count of 2 or 8 and up came back
 * -CD_STATUS_FATAL (#236: cd_block_init() returned -10 on a console with SAROO, whose reports put options and the
 * repeat count there, and sdk/tests/cdda's seventh disc on the native). //? No manual in our set describes the CD
 * block's replies: the layout is the native's and Mednafen's (cdb.c, MakeBaseStatus and MakeReport) and SAROO's
 * firmware's (saturn_cdc.c). */
#define STATUS_SHIFT            8
#define STATUS_CODE_MASK        0x0F

static int
_return_status_check(cd_block_regs_t *status)
{
    assert(status != NULL);

    const uint8_t code = (status->cr1 >> STATUS_SHIFT) & STATUS_CODE_MASK;

    switch (code) {
    case CD_STATUS_FATAL:
    case CD_STATUS_ERROR:
    case CD_STATUS_NO_DISC:
    case CD_STATUS_OPEN:
        return -(int)code;
    default:
        return 0;
    }
}

/* A flag waited for after a command is cleared before that command is sent: the CD block only sets the flags, the host
 * clears them, so one left up by an earlier command ends the wait at once (chevoz's spec/cdblock/buffer.md, "The
 * commands").
 *
 * The bounds are that specification's figures (cycles of the CD block's 20 MHz SH-1). //? They are its firmware's on a
 * model of its board, none was timed on a console (cheviman/saturn-chevoz#208). The longest wait for a setting to be
 * carried out is under the 15,527 cycles (776 us) of Initialize's reset (interface.md, 0x04), Reset Selector of
 * everything being 9,800 (buffer.md, 0x48):
 *  - SETTING_TRIES_MAX: an answer comes no sooner than 245 cycles after its command (buffer.md, 0x42 to 0x46), so 64
 *    tries are longer than the longest setting;
 *  - ESEL_READS_MAX: a read of a register takes at least 190 ns on the A-bus (board.md), so 4,096 reads are longer than
 *    it too. */
#define SETTING_TRIES_MAX       64U
#define ESEL_READS_MAX          4096U

/* Whether `flag` came within `reads` reads of HIRQ. */
static bool
_hirq_flag_within(uint16_t flag, uint32_t reads)
{
    for (uint32_t r = 0; r < reads; r++) {
        if ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & flag) != 0) {
            return true;
        }
    }

    return false;
}

/* One of the commands that set the selectors (0x30, 0x40 to 0x48, 0x60). One answered WAIT wasn't carried out: it goes
 * again. The specification has that answer for one that comes while the one before is being carried out, and an emulator
 * that followed it failed the first file (cheviman/saturn-fullset#1107). //? Nobody has seen it on a console: a US Model
 * 2's own drive read its files after the same order, which a WAIT there would have stopped (#821, #997;
 * cheviman/saturn-chevoz#365). To ask again does no harm where it isn't given. With `done_wait`, ESEL is waited for too; past its bound the command
 * returns as if it had come, so that a block that never raises it doesn't hang the program. */
static int
_setting_run(cd_block_regs_t *regs, bool done_wait)
{
    cd_block_regs_t status;
    int ret;

    regs->hirq_mask |= ESEL;

    for (uint32_t tries = 1; (ret = cd_block_cmd_execute(regs, &status)) != 0; tries++) {
        const bool waited = (ret > 0) && (ret != CD_STATUS_REJECT) && ((ret & CD_STATUS_WAIT) != 0);

        if (!waited || (tries >= SETTING_TRIES_MAX)) {
            return ret;
        }
    }

    if (done_wait) {
        (void)_hirq_flag_within(ESEL, ESEL_READS_MAX);
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_status_get(cd_block_status_t *cd_status)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x0000;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        cd_status->cd_status = status.cr1 >> 8;
        cd_status->flag_and_repeat_count = status.cr1 & 0xFF;
        cd_status->ctrl_addr = status.cr2 >> 8;
        cd_status->track_number = status.cr2 & 0xFF;
        cd_status->index_number = status.cr3 >> 8;
        cd_status->fad = ((status.cr3 & 0xFF) << 16) | status.cr4;
    }

    return 0;
}

int
cd_block_cmd_hw_info_get(cd_block_hardware_info_t *info)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x0100;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (info != NULL) {
        info->cd_status = status.cr1 >> 8;
        info->hw_flag = status.cr2 >> 8;
        info->hw_version = status.cr2 & 0xFF;
        info->mpeg_version = status.cr3 & 0xFF;
        info->drive_version = status.cr4 >> 8;
        info->cd_block_revision = status.cr4 & 0xFF;
    }

    return 0;
}

int
cd_block_cmd_toc_get(uint8_t *cd_status, uint16_t *tocsize)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = DRDY;
    regs.cr1 = 0x0200;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    /* Seconds, as the reset's wait: a drive emulator may take longer than the block's own 758 cycles (interface.md,
     * 0x02). */
    if (!_hirq_flag_within(DRDY, RESET_WAIT_READS)) {
        return CD_BLOCK_ERROR_TIMEOUT;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (tocsize != NULL) {
        *tocsize = status.cr2;
    }

    return 0;
}

int
cd_block_cmd_session_info_get(uint8_t session_num,
  uint8_t *cd_status,
  uint8_t *session_count,
  uint32_t *session_lba)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x0300 | session_num;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (session_count != NULL) {
        *session_count = status.cr3 >> 8;
    }

    if (session_lba != NULL) {
        *session_lba = ((status.cr3 & 0xFF) << 16) | status.cr4;
    }

    return 0;
}

int
cd_block_cmd_cd_system_init(int16_t standby)
{
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x0400;
    regs.cr2 = standby;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0001;

    return cd_block_cmd_execute(&regs, &status);
}

/* #935, Sebastian Toyos, 24-12-2026: the whole command, as spec/sgl/cd.md's CDC_CdInit sends it. With the reset its end
 * is taken by ESEL: SGL clears that bit before the command (records/cdc.txt, HIRQ FFBE) and writes HIRQ once more when it
 * goes on. //? On the console nobody has measured which flags the reset sets. */
int
cd_block_cmd_cd_system_init_all(uint8_t flags, uint16_t standby, uint8_t ecc, uint8_t retry)
{
    const bool reset = (flags & CD_BLOCK_SYSTEM_INIT_RESET) != 0;

    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = reset ? ESEL : 0;
    regs.cr1 = 0x0400 | flags;
    regs.cr2 = standby;
    regs.cr3 = 0x0000;
    regs.cr4 = (uint16_t)((ecc << 8) | retry);

    const int ret = cd_block_cmd_execute(&regs, &status);

    if ((ret != 0) || !reset) {
        return ret;
    }

    for (uint32_t w = 0; w < RESET_WAIT_READS; w++) {
        if ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & ESEL) != 0) {
            return 0;
        }
    }

    return CD_BLOCK_ERROR_TIMEOUT;
}

int
cd_block_cmd_tray_open(int16_t standby __unused)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x0500;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_data_transfer_end(void)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = EHST;
    regs.cr1 = 0x0600;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    cd_block_hirq_clear(DRDY);

    return 0;
}

int
cd_block_cmd_disk_play(int32_t mode, fad_t start_fad, int32_t num_sectors)
{
    /* Clear flags */
    cd_block_hirq_clear(PEND | CSCT);

    cd_block_regs_t status;
    cd_block_regs_t regs;

    /* The OR on 0x80 for lower byte happens so the system interprets our
     * data as FAD position instead of Track number */
    regs.hirq_mask = 0;
    regs.cr1 = 0x1080 | (start_fad >> 16);
    regs.cr2 = start_fad;
    regs.cr3 = (mode << 8) | 0x80 | (num_sectors >> 16);
    regs.cr4 = num_sectors;

    int ret;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

/* #935, Sebastian Toyos, 24-12-2026: positions as they go in the registers, 24 bits, high byte and low word. PEND is the
 * range's end, cleared before the play as cd_block_cdda_play() does. */
int
cd_block_cmd_disk_range_play(uint8_t mode, uint32_t start, uint32_t end)
{
    cd_block_regs_t status;
    cd_block_regs_t regs;

    regs.hirq_mask = PEND;
    regs.cr1 = 0x1000 | ((start >> 16) & 0xFF);
    regs.cr2 = (uint16_t)start;
    regs.cr3 = (uint16_t)((mode << 8) | ((end >> 16) & 0xFF));
    regs.cr4 = (uint16_t)end;

    const int ret = cd_block_cmd_execute(&regs, &status);

    return (ret != 0) ? ret : _return_status_check(&status);
}

int
cd_block_cmd_disk_position_seek(uint32_t position)
{
    cd_block_regs_t status;
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x1100 | ((position >> 16) & 0xFF);
    regs.cr2 = (uint16_t)position;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    const int ret = cd_block_cmd_execute(&regs, &status);

    return (ret != 0) ? ret : _return_status_check(&status);
}

int
cd_block_cmd_disk_seek(uint32_t start_play_pos)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    /* 0 stops the drive and 0xFFFFFF pauses it. Any other position is a
     * frame address, bit 23 set (upstream's b3e3c0a2). //? No manual in our
     * set describes the CD block's commands: the native emulator's Seek Disc
     * reads them so (emu/src/system_bus/system_bus.cpp), as cd-block_cdda.c
     * says */
    if ((start_play_pos != CD_BLOCK_SEEK_STOP) &&
        (start_play_pos != CD_BLOCK_SEEK_PAUSE)) {
        start_play_pos |= CD_BLOCK_POSITION_FAD;
    }

    regs.hirq_mask = 0;
    regs.cr1 = 0x1100 | ((start_play_pos >> 16) & 0xFF);
    regs.cr2 = (start_play_pos & 0xFFFF);
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_disk_scan(uint8_t scan_direction, uint8_t *cd_status)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x1200 | scan_direction;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_subcode_get(uint8_t type, uint8_t *cd_status,
  uint16_t *size_in_words, uint16_t *flags)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = DRDY;
    regs.cr1 = 0x2000 | type;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (size_in_words != NULL) {
        *size_in_words = status.cr2;
    }

    if (flags != NULL) {
        *flags = status.cr4;
    }

    return 0;
}

int
cd_block_cmd_cd_dev_connection_set(uint8_t filter)
{
    cd_block_regs_t regs;

    regs.hirq_mask = ESEL;
    regs.cr1 = 0x3000;
    regs.cr2 = 0x0000;
    regs.cr3 = (filter << 8);
    regs.cr4 = 0x0000;

    return _setting_run(&regs, false);
}

int
cd_block_cmd_cd_dev_connection_get(uint8_t *cd_status, uint8_t *filter_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x3100;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (filter_number != NULL) {
        *filter_number = status.cr3 >> 8;
    }

    return 0;
}

int
cd_block_cmd_last_buffer_destination_get(uint8_t *cd_status, uint8_t *buffer_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x3200;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (buffer_number != NULL) {
        *buffer_number = status.cr3 >> 8;
    }

    return 0;
}

int
cd_block_cmd_filter_range_set(uint8_t filter, fad_t fad, uint32_t range)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4000 | (fad >> 16);
    regs.cr2 = (fad & 0xFFFF);
    regs.cr3 = (filter << 8) | ((range >> 16) & 0xFF);
    regs.cr4 = (range & 0xFFFF);

    return _setting_run(&regs, true);
}

/* TODO:
 * Get Filter Range                0x41
 * Get Filter Subheader Conditions 0x43 */

/* The filter's number goes in CR3's high byte, as in every other command that takes a filter (Set Filter Range,
 * Set Filter Subheader Conditions, Set CD Device Connection, Reset Selector): it is where the native's CD block reads
 * it for these two too (system_bus.cpp, its pnum). libyaul put it in CR3 as it was, so a filter from 1 to 23 set
 * filter 0 (#393, Sebastian Toyos, 01-12-2026). //? Only the native's and libyaul's other commands say where: no
 * manual in our set describes the CD block's commands. */
#define FILTER_SHIFT            8

int
cd_block_cmd_filter_subheader_conditions_set(uint8_t channel, uint8_t submode_mask,
  uint8_t code_info_mask, uint8_t filter_number, uint8_t file_id, uint8_t sub_mode_val,
  uint8_t code_info_val)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4200 | channel;
    regs.cr2 = (submode_mask << 8) | code_info_mask;
    regs.cr3 = (filter_number << 8) | file_id;
    regs.cr4 = (sub_mode_val << 8) | code_info_val;

    return _setting_run(&regs, true);
}

int
cd_block_cmd_filter_mode_set(uint8_t mode, uint8_t filter_number)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4400 | mode;
    regs.cr2 = 0x0000;
    regs.cr3 = (filter_number << FILTER_SHIFT);
    regs.cr4 = 0x0000;

    return _setting_run(&regs, true);
}

int
cd_block_cmd_filter_connection_set(uint8_t conn_number, uint8_t true_conn,
  uint8_t false_conn, uint8_t filter_number)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4600 | conn_number;
    regs.cr2 = (true_conn << 8) | false_conn;
    regs.cr3 = (filter_number << FILTER_SHIFT);
    regs.cr4 = 0x0000;

    return _setting_run(&regs, true);
}

/* Get Filter Mode (0x45): the mode Set Filter Mode gave the filter, in the reply's CR1 low byte (the native's). */
int
cd_block_cmd_filter_mode_get(uint8_t filter_number, uint8_t *mode)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4500;
    regs.cr2 = 0x0000;
    regs.cr3 = (filter_number << FILTER_SHIFT);
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if ((ret = _return_status_check(&status)) != 0) {
        return ret;
    }

    if (mode != NULL) {
        *mode = status.cr1 & 0xFF;
    }

    return 0;
}

/* Get Filter Connection (0x47): the partitions the filter's sectors go to when they pass it (true) and when they
 * don't (false), in the reply's CR2 high and low bytes (the native's); 0xFF is none. */
int
cd_block_cmd_filter_connection_get(uint8_t filter_number, uint8_t *true_conn, uint8_t *false_conn)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x4700;
    regs.cr2 = 0x0000;
    regs.cr3 = (filter_number << FILTER_SHIFT);
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if ((ret = _return_status_check(&status)) != 0) {
        return ret;
    }

    if (true_conn != NULL) {
        *true_conn = status.cr2 >> 8;
    }

    if (false_conn != NULL) {
        *false_conn = status.cr2 & 0xFF;
    }

    return 0;
}

int
cd_block_cmd_selector_reset(uint8_t flags, uint8_t sel_number)
{
    cd_block_regs_t regs;

    regs.hirq_mask = EFLS;
    regs.cr1 = 0x4800 | flags;
    regs.cr2 = 0x0000;
    regs.cr3 = (sel_number << 8);
    regs.cr4 = 0x0000;

    return _setting_run(&regs, true);
}

int
cd_block_cmd_buffer_size_get(uint8_t *cd_status, uint16_t *block_free_space,
  uint8_t *max_selectors, uint16_t *max_blocks)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x5000;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (block_free_space != NULL) {
        *block_free_space = status.cr2;
    }

    if (max_selectors != NULL) {
        *max_selectors = status.cr3 >> 8;
    }

    if (max_blocks != NULL) {
        *max_blocks = status.cr4;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_number_get(uint8_t buffer_number)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x5100;
    regs.cr2 = 0x0000;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = 0x0000;

    cd_block_regs_t status;

    int ret;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return 0;
    }

    return status.cr4;
}

int
cd_block_cmd_sector_number_post(uint8_t buffer_number)
{
    cd_block_regs_t regs;

    regs.hirq_mask = 0;
    regs.cr1 = 0x5100;
    regs.cr2 = 0x0000;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = 0x0000;

    return cd_block_cmd_post(&regs);
}

int
cd_block_cmd_sector_number_collect(void)
{
    cd_block_regs_t status;

    /* An answer with PERI is a periodic report that took the answer's place, not a count. //? The console's block is
     * taken to hold a command's answer until CR4 is read, as the native does and as cd-block_read.c's answers read
     * 100 us or more later rely on (#682, run on the console, #715). */
    if ((cd_block_cmd_collect(&status) != 0) || (((status.cr1 >> STATUS_SHIFT) & CD_STATUS_PERI) != 0)) {
        return -1;
    }

    return status.cr4;
}

/* TODO:
 * Calculate Actual Size  0x52
 * Get Actual Size        0x53
 * Get Sector Info        0x54
 * Execute FAD Search     0x55
 * Get FAD Search Results 0x56 */

int
cd_block_cmd_sector_length_set(uint8_t size)
{
    cd_block_regs_t regs;

    regs.hirq_mask = ESEL;
    regs.cr1 = 0x6000 | (size & 0xFF);
    regs.cr2 = (size << 8);
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;


    return _setting_run(&regs, false);
}

int
cd_block_cmd_sector_data_get(uint16_t sec_offset, uint8_t buffer_number,
  uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = DRDY | EHST;
    regs.cr1 = 0x6100;
    regs.cr2 = sec_offset;
    regs.cr3 = buffer_number << 8;
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_data_delete(uint16_t sec_position, uint8_t buffer_number,
  uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = EHST;
    regs.cr1 = 0x6200;
    regs.cr2 = sec_position;
    regs.cr3 = buffer_number << 8;
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_data_get_delete(uint16_t offset, uint8_t buffer_number,
  uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    /* DRDY is cleared with EHST so that the DRDY the caller waits for is this command's (#821, Sebastian Toyos,
     * 16-12-2026): the console's block leaves DRDY set after End Data Transfer (sdk/tests/cd_auth on a US Model 2,
     * docs/decisions.md's #651 entry). */
    regs.hirq_mask = EHST | DRDY;
    regs.cr1 = 0x6300;
    regs.cr2 = offset;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_data_put(uint8_t buffer_number, uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = DRDY | EHST;
    regs.cr1 = 0x6400;
    regs.cr2 = 0x0000;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_data_copy(uint8_t dst_filter, uint16_t sec_offset,
  uint8_t buffer_number, uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = ECPY;
    regs.cr1 = 0x6500 | dst_filter;
    regs.cr2 = sec_offset;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_sector_data_move(uint8_t dst_filter, uint16_t sec_offset,
  uint8_t buffer_number, uint16_t sec_number)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = ECPY;
    regs.cr1 = 0x6600 | dst_filter;
    regs.cr2 = sec_offset;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = sec_number;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_get_copy_error(uint8_t *cd_status, uint8_t *error_code)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0x6700;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (cd_status != NULL) {
        *cd_status = status.cr1 >> 8;
    }

    if (error_code != NULL) {
        *error_code = status.cr1 & 0xFF;
    }

    return 0;
}

/* TODO:
 * Change Directory      0x70
 * Read Directory        0x71
 * Get File System Scope 0x72
 * Get File Info         0x73
 * Read File             0x74 */

int
cd_block_cmd_file_abort(void)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    /* Abort file */
    regs.hirq_mask = EFLS;
    regs.cr1 = 0x7500;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    return _return_status_check(&status);
}

int
cd_block_cmd_disk_auth(void)
{
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = EFLS;
    regs.cr1 = 0xE000;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    return cd_block_cmd_execute(&regs, &status);
}

int
cd_block_cmd_auth_check(uint16_t *disk_type_auth)
{
    int ret;
    cd_block_regs_t regs;
    cd_block_regs_t status;

    regs.hirq_mask = 0;
    regs.cr1 = 0xE100;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    if (disk_type_auth != NULL) {
        *disk_type_auth = status.cr2;
    }

    /* Disc type Authenticated:
     *   0x00: No CD or not authenticated
     *   0x01: Audio CD
     *   0x02: Regular data CD(not Saturn disc)
     *   0x03: Copied or pirated Saturn disc
     *   0x04: Original Saturn disc */
    return ((status.cr2 != 0x00) && (status.cr2 != 0x03));
}
