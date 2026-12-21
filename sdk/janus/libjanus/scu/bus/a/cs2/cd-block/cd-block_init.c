/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#include <cd-block.h>

#include <cpu/instructions.h>

#include <smpc/smc.h>

#include "cd-block-internal.h"

#define CD_STATUS_TIMEOUT 0xAA

#define FAKE_SECTOR_SIZE        2352
#define FAKE_NUM_SECTORS        150

/* The sectors each Get Then Delete Sector Data (0x63) asks for, in CR4: one, whatever the caller's length (#392,
 * cd_block_transfer_data()). */
#define GET_DELETE_SECTORS      1

/* What takes the reads' place, or NULL (cd-block.h, #17). */
static cd_block_read_hook_t _read_hook = NULL;

/* What cd_block_service() calls, or NULL (cd-block.h, #394). */
static cd_block_service_hook_t _service_hook = NULL;

/* Whether cd_block_init() has run to its end since the program started (cd-block.h, #394). */
static bool _initialized = false;

static int _status_flags_get(uint8_t *flags);
static int _hirq_flag_wait(uint16_t flag);
static int _cd_block_auth(void);

int
cd_block_init(void)
{
    int ret;

    /* Wait for ESEL */
    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & CMOK) == 0) {
    }

    if ((ret = cd_block_cmd_file_abort()) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_cd_system_init(0x0002)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_selector_reset(0xFC, 0)) != 0) {
        return ret;
    }

    /* Wait for ESEL */
    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & ESEL) == 0) {
    }

    _initialized = true;

    return 0;
}

bool
cd_block_initialized(void)
{
    return _initialized;
}

int
cd_sector_data_cd_auth_move(uint8_t dst_filter, uint16_t sector_pos,
  uint8_t sel_num, uint16_t num_sectors)
{
    int i;
    int ret;
    struct cd_block_status cd_status;
    uint16_t is_authenticated;

    cd_block_cmd_sector_data_move(dst_filter, sector_pos, sel_num,
      num_sectors);

    /* Clear hirq flags */
    MEMORY_WRITE(16, CD_BLOCK(HIRQ), ~(DCHG | EFLS));

    /* Authenticate disc */
    if ((ret = cd_block_cmd_disk_auth()) != 0) {
        return ret;
    }

    /* Wait till operation is finished */
    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & EFLS) == 0)
        ;

    /* Wait until drive has finished seeking */
    while (true) {
        /* Wait a bit */
        for (i = 0; i < 100000; i++) {
        }

        if (cd_block_cmd_status_get(&cd_status) != 0) {
            continue;
        }

        if (cd_status.cd_status == CD_STATUS_PAUSE) {
            break;
        }

        if (cd_status.cd_status == CD_STATUS_FATAL) {
            return -CD_STATUS_FATAL;
        }
    }

    /* Was Authentication successful? */
    if ((cd_block_cmd_auth_check(&is_authenticated)) == 0) {
        return -1;
    }

    return 0;
}

int
cd_block_security_bypass(void)
{
    int i;
    int j;
    int ret;
    cd_block_regs_t regs __unused;
    cd_block_regs_t status __unused;

    if ((ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2352)) != 0) {
        return ret;
    }

    /* Write 150 x 2353 sectors */
    if ((ret = cd_block_cmd_sector_data_put(0, 150)) != 0) {
        return ret;
    }

    for (j = 0; j < 150; ++j) {
        for (i = 0; i < (2352 / 4); i += 4) {
            MEMORY_WRITE(32, CD_BLOCK(DTR), 0x00020002);
        }
    }

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & EHST) == 0) {
    }

    cd_sector_data_cd_auth_move(0, 0, 0, 50);

    cd_block_cmd_auth_check(NULL);

    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & ECPY) == 0) {
    }

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_selector_reset(0xFC, 0)) != 0) {
        return ret;
    }

    return 0;
}

/* One sector for each Get Then Delete Sector Data (0x63), whatever length the caller asks for (#392, Sebastian
 * Toyos, 03-12-2026). A SAROO answers the command with its first sector and loads the next ones from an interrupt
 * while the SH-2 reads them, and End Data Transfer (0x06) deletes every sector the command asked for, read or not; an
 * SH-2 that gets ahead reads old bytes with no error (docs/research.md; the race itself wasn't measured). The same
 * offset serves every sector: each command deletes the one it took, so the next one moves into its place. A length
 * that isn't whole sectors stops in the last one, as before. An error stops the transfer with the sectors before it
 * already taken. */
static int _sector_transfer(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t length);
static int _sector_transfer_dmac(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t length,
  cpu_dmac_channel_t ch);

int
cd_block_transfer_data(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length)
{
    assert(output_buffer != NULL);
    assert(buffer_length > 0);

    while (buffer_length > 0) {
        const uint32_t length = (buffer_length < CDFS_SECTOR_SIZE) ? buffer_length : CDFS_SECTOR_SIZE;

        int ret;

        if ((ret = _sector_transfer(offset, buffer_number, output_buffer, length)) != 0) {
            return ret;
        }

        output_buffer += length;
        buffer_length -= length;
    }

    return 0;
}

int
cd_block_transfer_data_dmac(uint16_t offset, uint16_t buffer_number,
  uint8_t *output_buffer, uint32_t buffer_length, cpu_dmac_channel_t ch)
{
    assert(output_buffer != NULL);
    assert(buffer_length > 0);

    while (buffer_length > 0) {
        const uint32_t length = (buffer_length < CDFS_SECTOR_SIZE) ? buffer_length : CDFS_SECTOR_SIZE;

        int ret;

        if ((ret = _sector_transfer_dmac(offset, buffer_number, output_buffer, length, ch)) != 0) {
            return ret;
        }

        output_buffer += length;
        buffer_length -= length;
    }

    return 0;
}

/* A sector, or the first length bytes of it, with one 0x63 for one sector. */
static int
_sector_transfer(uint16_t offset, uint16_t buffer_number, uint8_t *output_buffer, uint32_t buffer_length)
{
    int ret;

    /* Start transfer */
    ret = cd_block_cmd_sector_data_get_delete(offset, buffer_number, GET_DELETE_SECTORS);
    if (ret != 0) {
        return ret;
    }

    /* DRDY alone says the sector's words are in DTR (#821, Sebastian Toyos, 16-12-2026). libyaul also took EHST,
     * which the 0x63 clears but which the last End Data Transfer sets: on the console (music 0.1.4 and 0.1.5 on a
     * CD-R, a US Model 2's own CD block) a transfer's first 24 or 48 words were the previous sector's last ones and
     * its own came that many words late, which is the SH-2 reading DTR before the sector was there
     * (docs/decisions.md, #821). The console's music 0.1.6 found EHST still down before 224 of 460 sectors' 0x63 and
     * DRDY up before none (codec_stream_stats_t's xfer_ehst_down and xfer_drdy_up): the flag that ended the wait
     * early was the last End Data Transfer's EHST. */
    if ((_hirq_flag_wait(DRDY)) != 0) {
        return CD_STATUS_TIMEOUT;
    }

    /* Transfer from register to user space */
    uint16_t *read_buffer;
    read_buffer = (uint16_t *)output_buffer;

    uint32_t to_read;
    to_read = (buffer_length % 2) ? buffer_length - 1 : buffer_length;

    uint32_t read_bytes;
    read_bytes = 0;
    for (uint32_t i = 0; i < to_read; i += 2) {
        *read_buffer = MEMORY_READ(16, CD_BLOCK(DTR));
        read_buffer++;
        read_bytes += 2;
    }

    /* If odd number of bytes, read the last one separated */
    if (read_bytes < buffer_length) {
        const uint16_t tmp = MEMORY_READ(16, CD_BLOCK(DTR));

        output_buffer[buffer_length - 1] = (tmp >> 8) & 0xFF;
    }

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    return 0;
}

/* The same with the SH-2's DMAC. */
static int
_sector_transfer_dmac(uint16_t offset, uint16_t buffer_number,
  uint8_t *output_buffer, uint32_t buffer_length, cpu_dmac_channel_t ch)
{
    int ret;

    /* Start transfer */
    ret = cd_block_cmd_sector_data_get_delete(offset, buffer_number, GET_DELETE_SECTORS);
    if (ret != 0) {
        return ret;
    }

    /* DRDY alone, as _sector_transfer() (#821). */
    if ((_hirq_flag_wait(DRDY)) != 0) {
        return CD_STATUS_TIMEOUT;
    }

    /* Transfer from register to user space */
    uint32_t to_read;
    to_read = (buffer_length % 2) ? buffer_length - 1 : buffer_length;

    cpu_dmac_channel_wait(ch);

    cpu_dmac_cfg_t cfg = {
        .channel = ch,
        .src_mode = CPU_DMAC_SOURCE_FIXED,
        .src = CD_BLOCK(DTR),
        .dst_mode = CPU_DMAC_DESTINATION_INCREMENT,
        .dst = (uint32_t) output_buffer,
        .len = to_read,
        .stride = CPU_DMAC_STRIDE_2_BYTES,
        .bus_mode = CPU_DMAC_BUS_MODE_BURST,
        .ihr = NULL,
        .ihr_work = NULL
    };

    cpu_dmac_channel_config_set(&cfg);
    cpu_dmac_channel_start(ch);
    cpu_dmac_channel_wait(ch);

    /* If odd number of bytes, read the last one separated */
    if (to_read < buffer_length) {
        const uint16_t tmp = MEMORY_READ(16, CD_BLOCK(DTR));

        output_buffer[buffer_length - 1] = (tmp >> 8) & 0xFF;
    }

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    return 0;
}

void
cd_block_read_hook_set(cd_block_read_hook_t hook)
{
    _read_hook = hook;
}

cd_block_read_hook_t
cd_block_read_hook_get(void)
{
    return _read_hook;
}

void
cd_block_service_hook_set(cd_block_service_hook_t hook)
{
    _service_hook = hook;
}

bool
cd_block_service_wanted(void)
{
    return (_service_hook != NULL);
}

void
cd_block_service(void)
{
    if (_service_hook != NULL) {
        _service_hook();
    }
}

int
cd_block_sector_read(fad_t fad, void *output_buffer)
{
    assert(fad >= 150);
    assert(output_buffer != NULL);

    if (_read_hook != NULL) {
        return _read_hook(fad, output_buffer, CDFS_SECTOR_SIZE);
    }

    int ret;

    if ((ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_selector_reset(0, 0)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_cd_dev_connection_set(0)) != 0) {
        return ret;
    }

    /* Start reading */
    if ((ret = cd_block_cmd_disk_play(0, fad, /* num_sectors */ 1)) != 0) {
        return ret;
    }

    /* If at least one sector has transferred, we copy it */
    while ((cd_block_cmd_sector_number_get(0)) == 0) {
    }

    if ((ret = cd_block_transfer_data(0, 0, output_buffer, CDFS_SECTOR_SIZE)) != 0) {
        return ret;
    }

    return 0;
}

int
cd_block_sectors_read(fad_t fad, void *output_buffer, uint32_t length)
{
    assert(fad >= 150);
    assert(output_buffer != NULL);
    assert(length > 0);

    if (_read_hook != NULL) {
        return _read_hook(fad, output_buffer, length);
    }

    uint8_t *buffer_ptr = (uint8_t *)output_buffer;

    /* Get the sector count from length */
    const uint32_t sector_count = (length + (CDFS_SECTOR_SIZE - 1)) / CDFS_SECTOR_SIZE;

    int ret;

    if ((ret = cd_block_cmd_selector_reset(0, 0)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_cd_dev_connection_set(0)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_disk_play(0, fad, sector_count)) != 0) {
        return ret;
    }

    uint32_t bytes_missing = length;

    while (bytes_missing > 0) {
        /* Wait until there's data ready */
        while (cd_block_cmd_sector_number_get(0) == 0) {
        }

        /* One sector for each Get Then Delete Sector Data (0x63), however many are ready (#392, Sebastian Toyos,
         * 01-12-2026). A SAROO answers the command with its first sector and loads the next ones from an interrupt
         * while the SH-2 reads them, so an SH-2 that gets ahead reads old bytes with no error (docs/research.md;
         * the race itself wasn't measured): codec/stream.h's reads take one sector each for the same reason. The
         * whole file ready at once used to go in one command. */
        const uint32_t bytes_to_read = (bytes_missing < CDFS_SECTOR_SIZE) ? bytes_missing : CDFS_SECTOR_SIZE;

        /* Setup a transfer from CD buffer to buffer, then delete data
         * from CD buffer */
        if ((ret = cd_block_transfer_data(0, 0, buffer_ptr, bytes_to_read)) != 0) {
            return ret;
        }

        buffer_ptr += bytes_to_read;
        bytes_missing -= bytes_to_read;
    }

    return 0;
}

static int
_status_flags_get(uint8_t *flags)
{
    assert(flags != NULL);

    struct cd_block_status cd_status;

    int ret;

    if ((ret = cd_block_cmd_status_get(&cd_status)) != 0) {
        return ret;
    }

    *flags = cd_status.cd_status;

    return 0;
}

static int
_hirq_flag_wait(uint16_t flag)
{
    volatile uint32_t i;

    for (i = 0; i < 0x240000; ++i) {
        if (MEMORY_READ(16, CD_BLOCK(HIRQ)) & flag) {
            return 0;
        }
    }

    return -1;

}
static int __used
_cd_block_auth(void)
{
    volatile int i;
    cd_block_regs_t regs;
    cd_block_regs_t status;
    uint8_t flags;

    MEMORY_WRITE(16, CD_BLOCK(HIRQ), ~(DCHG | EFLS));

    /* Auth */
    regs.hirq_mask = EFLS;
    regs.cr1 = 0xE000;
    regs.cr2 = 0x0000;
    regs.cr3 = 0x0000;
    regs.cr4 = 0x0000;

    volatile int ret;

    if ((ret = cd_block_cmd_execute(&regs, &status)) != 0) {
        return ret;
    }

    while ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & EFLS) == 0) {
    }

    /* Wait for initial seeking */
    while (true) {
        for (i = 0; i < 131072; ++i) {
            cpu_instr_nop();
        }

        if ((ret = _status_flags_get(&flags)) != 0) {
            return ret;
        }

        if (flags == CD_STATUS_PAUSE) {
            return 0;
        }

        if (flags == CD_STATUS_FATAL) {
            return -CD_STATUS_FATAL;
        }

        if (flags == CD_STATUS_REJECT) {
            return -CD_STATUS_REJECT;
        }
    }

    return 0;
}
