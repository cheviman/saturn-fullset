/**
 *    Name:         cd-block_ahead.c
 *    Description:  A file read in pieces, in order, in one trip of the drive (#1023): see cd_block_ahead_read()
 *                  (cd-block.h).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Every read of cd_block_sectors_read()'s is a Play of its own that ends with it, so the drive pauses and the next
 *    piece of the same file waits for a Play from a pause again: 131 ms on the console's drive with the pickup where it
 *    was left (saturn-chevoz's CD_SEEK_CONSOLE_US at 0 sectors, cd_play 0.1.2, a US Model 2), as long as 19 sectors take.
 *    Here the Play goes on past the piece, up to where the caller says it will read, and the sectors wait in partition 0,
 *    the one the blocking reads use, for the next piece.
 *
 *    A trip is that Play. What it leaves in the CD block is nobody else's, so it ends before any command of another that
 *    would meet it (_watch(), which cd_block_cmd_execute() and cd_block_cmd_post() call while there is a trip): the drive
 *    is paused, looked at until it has stopped, and the partition emptied, and the command finds the CD block as one of
 *    those reads leaves it. A read hook ends it too (cd_block_read_hook_set()), and so does CDOFF.
 *
 *    The CD block holds 200 sectors. A reader slower than the drive fills it, and the drive pauses until there is room.
 *    //? Neither that pause nor how the drive goes on from it has been measured on the console. The read doesn't depend on
 *    it: a drive found stopped with the partition empty and sectors still to come is asked for them again.
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cd-block.h>

#include <cpu/intc.h>

#include "cd-block-internal.h"

/* The partition and filter of the blocking reads (cd-block_init.c). */
#define PARTITION		0

#define CMD_SHIFT		8
/* The commands that leave a trip as it is, CR1's high byte (cd-block_cmds.c's): the ones that only ask, but for a
 * partition's count, and End Data Transfer, which between two pieces has no transfer of the trip's to end. */
#define CMD_GET_STATUS		0x00
#define CMD_GET_HARDWARE_INFO	0x01
#define CMD_GET_TOC		0x02
#define CMD_GET_SESSION_INFO	0x03
#define CMD_END_TRANSFER	0x06
#define CMD_GET_SUBCODE		0x20
#define CMD_GET_FILTER_RANGE	0x41
#define CMD_GET_FILTER_SUBHEADER	0x43
#define CMD_GET_FILTER_MODE	0x45
#define CMD_GET_FILTER_CONNECTION	0x47
#define CMD_IS_AUTHENTICATED	0xE1
/* And the ones on a partition, CR3's high byte, when it isn't the trip's: a program that keeps its own sectors in
 * another looks at them and takes them meanwhile. */
#define CMD_GET_SECTOR_NUMBER	0x51
#define CMD_GET_DATA		0x61
#define CMD_DELETE_DATA		0x62
#define CMD_GET_DELETE_DATA	0x63

static struct {
	bool open;
	/* The next piece's first sector; how many of the Play's come from it on, not taken yet; and how many of those the
	 * partition is known to hold (#963). */
	fad_t next;
	uint32_t left;
	uint32_t ready;
	/* The disc they come from (__cd_block_disc_mark_get()). */
	uint32_t mark;
	/* This file's own commands are being sent, from code that runs at this interrupt mask; and one of an interrupt
	 * handler's came between them that would have ended the trip. */
	bool own;
	uint8_t level;
	volatile bool crossed;
} _trip;

static void _watch(const cd_block_regs_t *regs);

/* Whether the command meets what the trip has in the CD block: the drive, its connection, filter 0 or partition 0. */
static bool
_meets(const cd_block_regs_t *regs)
{
	switch (regs->cr1 >> CMD_SHIFT) {
	case CMD_GET_STATUS:
	case CMD_GET_HARDWARE_INFO:
	case CMD_GET_TOC:
	case CMD_GET_SESSION_INFO:
	case CMD_END_TRANSFER:
	case CMD_GET_SUBCODE:
	case CMD_GET_FILTER_RANGE:
	case CMD_GET_FILTER_SUBHEADER:
	case CMD_GET_FILTER_MODE:
	case CMD_GET_FILTER_CONNECTION:
	case CMD_IS_AUTHENTICATED:
		return false;
	case CMD_GET_SECTOR_NUMBER:
	case CMD_GET_DATA:
	case CMD_DELETE_DATA:
	case CMD_GET_DELETE_DATA:
		return ((regs->cr3 >> CMD_SHIFT) == PARTITION);
	default:
		return true;
	}
}

static void
_own_begin(void)
{
	_trip.level = cpu_intc_mask_get();
	_trip.crossed = false;
	_trip.own = true;
}

static void
_close(void)
{
	__cd_block_ahead_watch = NULL;
	_trip.open = false;
	_trip.own = false;
}

/* The drive stopped, unless the Play's sectors have all come, and the partition emptied. A drive paused for want of room
 * isn't stopped: it would go on as soon as the partition is emptied. */
static void
_end(void)
{
	_own_begin();

	/* 0 for a command that failed too. */
	if ((uint32_t)cd_block_cmd_sector_number_get(PARTITION) < _trip.left) {
		__cd_block_drive_halt();
	}
	(void)cd_block_cmd_selector_reset(0, PARTITION);

	_close();
}

/* While there is a trip, called before each command, and with NULL to end it. */
static void
_watch(const cd_block_regs_t *regs)
{
	if (_trip.own) {
		/* An interrupt handler's command between a read's own goes as it always did, and the trip ends with the piece:
		 * the drive may be the handler's now. */
		if ((cpu_intc_mask_get() > _trip.level) && ((regs == NULL) || _meets(regs))) {
			_trip.crossed = true;
		}
		return;
	}

	if ((regs == NULL) || _meets(regs)) {
		_end();
	}
}

/* A piece's sectors, with the trip's state after them. */
static int
_piece_take(uint32_t offset, uint8_t *buffer, uint32_t length, uint32_t count, uint8_t *sector, bool goes_on)
{
	const int ret = __cd_block_sectors_take(offset, buffer, length, count, sector, &_trip.ready, goes_on);

	if (_trip.crossed) {
		/* Whatever the drive does now, it isn't the trip's: only the partition is emptied. */
		(void)cd_block_cmd_selector_reset(0, PARTITION);
		_close();
		return ret;
	}

	if (ret != 0) {
		_end();
		return ret;
	}

	_trip.next += count;
	_trip.left -= count;
	_trip.own = false;

	if (_trip.left == 0) {
		_close();
	}

	return 0;
}

/* The Play, from the piece's first sector to the last one announced. */
static int
_play(fad_t fad, uint32_t count)
{
	int ret;

	if ((ret = cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048)) != 0) {
		return ret;
	}

	if ((ret = cd_block_cmd_selector_reset(0, PARTITION)) != 0) {
		return ret;
	}

	if ((ret = cd_block_cmd_cd_dev_connection_set(PARTITION)) != 0) {
		return ret;
	}

	return cd_block_cmd_disk_play(0, fad, (int32_t)count);
}

int
cd_block_ahead_read(fad_t fad, uint32_t offset, void *buffer, uint32_t length, void *sector, uint32_t ahead)
{
	assert(fad >= 150);
	assert(buffer != NULL);
	assert(length > 0);
	assert((sector != NULL) || ((offset % CDFS_SECTOR_SIZE) == 0));
	assert(((uintptr_t)sector & 1) == 0);

	fad += offset / CDFS_SECTOR_SIZE;
	offset %= CDFS_SECTOR_SIZE;

	const uint32_t count = (offset + length + (CDFS_SECTOR_SIZE - 1)) / CDFS_SECTOR_SIZE;
	/* 0 with a hook set, or when the disc may have changed: then nothing may be kept. */
	const uint32_t mark = __cd_block_disc_mark_get();

	/* From here on an interrupt handler's command can't end the trip between a look at it and the piece. */
	_own_begin();

	if (_trip.open) {
		if ((mark != 0) && (mark == _trip.mark) && (fad == _trip.next) && (count <= _trip.left)) {
			const int ret = _piece_take(offset, buffer, length, count, sector, true);

			if (ret != CD_BLOCK_ERROR_STOPPED) {
				return ret;
			}
			/* The drive stopped on the way: the piece again from its first sector, with another Play. */
		} else {
			_end();
		}
	}

	if ((mark == 0) || (ahead == 0)) {
		_trip.own = false;
		return (sector == NULL) ? cd_block_sectors_read(fad, buffer, length) :
		    cd_block_bytes_read(fad, offset, buffer, length, sector);
	}

	_own_begin();
	_trip.next = fad;
	_trip.left = count + ahead;
	_trip.ready = 0;
	_trip.mark = mark;
	_trip.open = true;
	__cd_block_ahead_watch = _watch;

	const int ret = _play(fad, _trip.left);

	if (ret != 0) {
		_end();
		return ret;
	}

	return _piece_take(offset, buffer, length, count, sector, false);
}

void
cd_block_ahead_end(void)
{
	__cd_block_ahead_end();
}
