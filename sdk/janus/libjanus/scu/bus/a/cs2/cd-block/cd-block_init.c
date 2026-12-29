/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 * Romulo Fernandes Machado <abra185@gmail.com>
 */

#include <stdint.h>
#include <string.h>

#include <cd-block.h>

#include <cpu/cache.h>
#include <cpu/instructions.h>

#include <smpc/smc.h>

#include <vdp2/tvmd.h>
#include <watch.h>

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

/* __cd_block_disc_mark_get()'s mark, another one from each point where the block is started again or its DCHG is
 * cleared. */
static uint32_t _disc_mark = 1;

static int _status_flags_get(uint8_t *flags);
static int _hirq_flag_wait(uint16_t flag);
static int _cd_block_auth(void);

int
cd_block_init(void)
{
    int ret;

    _disc_mark++;

    /* Wait for CMOK */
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

    _initialized = true;

    if (__cd_read_disc_end_ask != NULL) {
        __cd_read_disc_end_ask();
    }

    return 0;
}

bool
cd_block_initialized(void)
{
    return _initialized;
}

/* HIRQ's DCHG goes up when the tray opens or the disc changes, and stays up until something writes 0 to it: here only
 * the two authentications do. The console's programs read HIRQ with it down (0FC1, 0DC1 and 0D45 in docs/decisions.md).
 * With a hook the sectors are the program's to give, and may be others the next time. */
uint32_t
__cd_block_disc_mark_get(void)
{
    return (_read_hook != NULL) ? 0 : __cd_block_disc_mark_any_get();
}

uint32_t
__cd_block_disc_mark_any_get(void)
{
    return ((MEMORY_READ(16, CD_BLOCK(HIRQ)) & DCHG) != 0) ? 0 : _disc_mark;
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
    _disc_mark++;
    cd_block_hirq_clear(DCHG | EFLS);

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
static void _words_move(uint8_t *output_buffer, uint32_t buffer_length);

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

    _words_move(output_buffer, buffer_length);

    if ((ret = cd_block_cmd_data_transfer_end()) != 0) {
        return ret;
    }

    return 0;
}

/* The transfer's words from DTR to output_buffer, buffer_length bytes of them. */
static void
_words_move(uint8_t *output_buffer, uint32_t buffer_length)
{
    /* Transfer from register to user space */
    uint32_t to_read;
    to_read = (buffer_length % 2) ? buffer_length - 1 : buffer_length;

    /* DTR gives 16 bits a read, and an SH-2 store of 16 bits to an odd address is an address error: a buffer there
     * takes each read as two bytes (#911, Sebastian Toyos, 21-12-2026). read() hands the caller's buffer, wherever
     * fread() was given it. The reads of DTR are the same either way. */
    if (((uintptr_t)output_buffer & 1) == 0) {
        cd_block_words_read((uint16_t *)output_buffer, to_read / sizeof(uint16_t));
    } else {
        for (uint32_t i = 0; i < to_read; i += 2) {
            const uint16_t word = MEMORY_READ(16, CD_BLOCK(DTR));

            output_buffer[i] = (word >> 8) & 0xFF;
            output_buffer[i + 1] = word & 0xFF;
        }
    }

    /* If odd number of bytes, read the last one separated */
    if (to_read < buffer_length) {
        const uint16_t tmp = MEMORY_READ(16, CD_BLOCK(DTR));

        output_buffer[buffer_length - 1] = (tmp >> 8) & 0xFF;
    }
}

int
cd_block_transfer_data_post(uint16_t offset, uint16_t buffer_number)
{
    cd_block_regs_t regs;

    /* As cd_block_cmd_sector_data_get_delete() sends it: DRDY cleared with EHST (#821). */
    regs.hirq_mask = EHST | DRDY;
    regs.cr1 = 0x6300;
    regs.cr2 = offset;
    regs.cr3 = (buffer_number << 8);
    regs.cr4 = GET_DELETE_SECTORS;

    return cd_block_cmd_post(&regs);
}

int
cd_block_transfer_data_take(uint8_t *output_buffer, uint32_t length)
{
    assert(output_buffer != NULL);
    assert((length > 0) && (length <= CDFS_SECTOR_SIZE));

    cd_block_regs_t status;
    int ret = cd_block_cmd_collect(&status);

    if (ret == 0) {
        /* DRDY alone, as _sector_transfer() (#821). */
        if ((_hirq_flag_wait(DRDY)) != 0) {
            ret = CD_STATUS_TIMEOUT;
        } else {
            _words_move(output_buffer, length);

            /* End Data Transfer, as cd_block_cmd_data_transfer_end() sends it */
            cd_block_regs_t regs;

            regs.hirq_mask = 0;
            regs.cr1 = 0x0600;
            regs.cr2 = 0x0000;
            regs.cr3 = 0x0000;
            regs.cr4 = 0x0000;

            ret = cd_block_cmd_post(&regs);
        }
    }

    if (ret != 0) {
        __cd_block_transfer_close();
    }

    return ret;
}

int
cd_block_transfer_data_end(void)
{
    cd_block_regs_t status;
    const int ret = cd_block_cmd_collect(&status);

    __cd_block_transfer_close();

    if (ret == 0) {
        cd_block_hirq_clear(DRDY);
    }

    return ret;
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

    /* The DMAC writes memory and not the cache (SH7604 manual 8.5.2): what the cache held of the buffer is old. Until
     * 21-12-2026 nothing purged it here, and a put to the VDP1, which purges the whole cache, hid it (#938) */
    if (((uintptr_t)output_buffer & CPU_ADDRESS_PARTITION_MASK) == 0) {
        cpu_cache_area_purge(output_buffer, to_read);
    }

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
    /* What was read ahead is the reads' it takes the place of (#1023). */
    if (hook != NULL) {
        __cd_block_ahead_end();
    }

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

/* The bound of the wait for each sector of a read, in fields, counted again from each sector taken: a guard against a
 * drive that never gives it, so the read returns instead of hanging (#911, Sebastian Toyos, 21-12-2026), not a time
 * of the hardware. The value and the reason are cd-block_power.c's DRIVE_FIELDS_MAX's: the console's drive settled
 * 184-597 fields after CDON (#651, #903), and a 2x drive that plays gives a sector every 6.7 ms. Before #911 the
 * wait had no bound. */
#define SECTOR_FIELDS_MAX       900U

/* The status a command answered with the WAIT flag returns (cd_block_cmd_execute()): the console's own block answered
 * Get Then Delete Sector Data with 0x83 (WAIT and PLAY) while its drive played, and did nothing, so the sector stayed
 * in the partition (#821); codec/stream.c asks the same command again, and the console's music played through 130
 * such answers. Not a REJECT (0xFF), nor the DRDY wait's CD_STATUS_TIMEOUT (0xAA), which have the bit too. */
static bool
_waited(int ret)
{
    return (ret > 0) && (ret != CD_STATUS_REJECT) && (ret != CD_STATUS_TIMEOUT) && ((ret & CD_STATUS_WAIT) != 0);
}

/* The fields a wait has seen start: a V blank's start since the last look is one more (vdp2_tvmd_vblank_get()). A
 * look comes every command, far more often than the V blank's 2 ms or more. */
typedef struct {
    bool blank;
    uint32_t fields;
} _fields_t;

static void
_fields_start(_fields_t *fields)
{
    fields->blank = vdp2_tvmd_vblank_get();
    fields->fields = 0;
}

static bool
_fields_over(_fields_t *fields)
{
    const bool blank = vdp2_tvmd_vblank_get();

    if (blank && !fields->blank) {
        fields->fields++;
    }
    fields->blank = blank;

    return (fields->fields >= SECTOR_FIELDS_MAX);
}

/* The next sector of the partition, or its first length bytes, into output_buffer: the wait for it and the commands
 * the block answers WAIT are bounded by SECTOR_FIELDS_MAX. ready is how many sectors the partition is known to hold, 0
 * at the read's start: it is asked only then (Get Sector Number, a command waited for of some 9,500 cycles on the
 * native), and each sector taken is one less. Nothing else takes sectors out while a read runs, so what was there
 * still is (#963, Sebastian Toyos, 24-12-2026).
 *
 * With goes_on the Play is of a read before (cd-block_ahead.c, #1023), whose first sectors came, so a drive that has
 * stopped will give no more: CD_BLOCK_ERROR_STOPPED. The partition is counted once more after the status, for the last
 * sector may come between the two. */
static int
_sector_take(uint8_t *output_buffer, uint32_t length, uint32_t *ready, bool goes_on)
{
    WATCH_SCOPE("CD block: a sector");

    _fields_t fields;

    _fields_start(&fields);

    /* Wait until there's data ready */
    while (*ready == 0) {
        int number = cd_block_cmd_sector_number_get(0);

        if ((number <= 0) && goes_on) {
            uint8_t flags;

            if ((_status_flags_get(&flags) == 0) && __cd_block_status_stopped(flags) &&
              ((number = cd_block_cmd_sector_number_get(0)) <= 0)) {
                return CD_BLOCK_ERROR_STOPPED;
            }
        }

        if (number > 0) {
            *ready = (uint32_t)number;
        } else if (_fields_over(&fields)) {
            return CD_BLOCK_ERROR_TIMEOUT;
        }
    }

    for (;;) {
        /* One sector for each Get Then Delete Sector Data (0x63), however many are ready (#392, Sebastian Toyos,
         * 01-12-2026). A SAROO answers the command with its first sector and loads the next ones from an interrupt
         * while the SH-2 reads them, so an SH-2 that gets ahead reads old bytes with no error (docs/research.md;
         * the race itself wasn't measured): codec/stream.h's reads take one sector each for the same reason. The
         * whole file ready at once used to go in one command. */
        const int ret = cd_block_transfer_data(0, 0, output_buffer, length);

        if (!_waited(ret)) {
            (*ready)--;
            watch_progress();
            return ret;
        }

        if (_fields_over(&fields)) {
            return CD_BLOCK_ERROR_TIMEOUT;
        }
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

    /* The sector, its wait bounded as the reads' of several (#975, Sebastian Toyos, 22-12-2026) */
    uint32_t ready = 0;

    return _sector_take(output_buffer, CDFS_SECTOR_SIZE, &ready, false);
}

/* Bytes offset to offset + length of the count sectors a Play gives, offset less than a sector. With sector NULL (offset
 * 0) every sector goes straight to buffer, the last one's first bytes only, as cd_block_sectors_read() always took them.
 * With a sector, the first goes through it when the bytes start inside it, and the last always does, so it ends holding
 * the last sector whole. */
int
__cd_block_sectors_take(uint32_t offset, uint8_t *buffer, uint32_t length, uint32_t count, uint8_t *sector,
  uint32_t *ready, bool goes_on)
{
    const uint32_t end = offset + length;

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t from = (i == 0) ? offset : 0;
        const uint32_t to = (i == (count - 1)) ? (end - (i * CDFS_SECTOR_SIZE)) : CDFS_SECTOR_SIZE;
        const bool through = (sector != NULL) && ((from != 0) || (i == (count - 1)));

        int ret;

        if (through) {
            if ((ret = _sector_take(sector, CDFS_SECTOR_SIZE, ready, goes_on)) != 0) {
                return ret;
            }

            (void)memcpy(buffer, sector + from, to - from);
        } else if ((ret = _sector_take(buffer, to, ready, goes_on)) != 0) {
            return ret;
        }

        buffer += to - from;
    }

    return 0;
}

/* Bytes offset to offset + length of the sectors from fad (__cd_block_sectors_take()), with one Play for all the sectors
 * they touch (#911). */
static int
_range_read(fad_t fad, uint32_t offset, uint8_t *buffer, uint32_t length, uint32_t count, uint8_t *sector)
{
    int ret;

    if ((ret = cd_block_cmd_selector_reset(0, 0)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_cd_dev_connection_set(0)) != 0) {
        return ret;
    }

    if ((ret = cd_block_cmd_disk_play(0, fad, count)) != 0) {
        return ret;
    }

    uint32_t ready = 0;

    return __cd_block_sectors_take(offset, buffer, length, count, sector, &ready, false);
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

    /* Get the sector count from length */
    const uint32_t sector_count = (length + (CDFS_SECTOR_SIZE - 1)) / CDFS_SECTOR_SIZE;

    return _range_read(fad, 0, (uint8_t *)output_buffer, length, sector_count, NULL);
}

/* cd_block_bytes_read() while a hook is set: the hook reads whole sectors from a sector's start, so the first sector
 * when the bytes start inside it and the last one go through sector, and those between straight to buffer, at most
 * three calls. */
static int
_bytes_hooked(fad_t fad, uint32_t offset, uint8_t *buffer, uint32_t length, uint32_t count, uint8_t *sector)
{
    const uint32_t end = offset + length;

    uint32_t i = 0;
    int ret;

    if (offset != 0) {
        if ((ret = _read_hook(fad, sector, CDFS_SECTOR_SIZE)) != 0) {
            return ret;
        }

        const uint32_t to = (count == 1) ? end : CDFS_SECTOR_SIZE;

        (void)memcpy(buffer, sector + offset, to - offset);
        buffer += to - offset;
        i = 1;
    }

    if ((i + 1) < count) {
        const uint32_t between = count - 1 - i;

        if ((ret = _read_hook(fad + i, buffer, between * CDFS_SECTOR_SIZE)) != 0) {
            return ret;
        }

        buffer += between * CDFS_SECTOR_SIZE;
        i += between;
    }

    if (i < count) {
        if ((ret = _read_hook(fad + i, sector, CDFS_SECTOR_SIZE)) != 0) {
            return ret;
        }

        (void)memcpy(buffer, sector, end - (i * CDFS_SECTOR_SIZE));
    }

    return 0;
}

int
cd_block_bytes_read(fad_t fad, uint32_t offset, void *buffer, uint32_t length, void *sector)
{
    assert(fad >= 150);
    assert(buffer != NULL);
    assert(length > 0);
    assert(sector != NULL);
    assert(((uintptr_t)sector & 1) == 0);

    fad += offset / CDFS_SECTOR_SIZE;
    offset %= CDFS_SECTOR_SIZE;

    const uint32_t count = (offset + length + (CDFS_SECTOR_SIZE - 1)) / CDFS_SECTOR_SIZE;

    if (_read_hook != NULL) {
        return _bytes_hooked(fad, offset, (uint8_t *)buffer, length, count, (uint8_t *)sector);
    }

    int ret;

    /* As cd_block_sector_read(), which read() called for each sector before #911. */
    if ((ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048)) != 0) {
        return ret;
    }

    return _range_read(fad, offset, (uint8_t *)buffer, length, count, (uint8_t *)sector);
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

    _disc_mark++;
    cd_block_hirq_clear(DCHG | EFLS);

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
