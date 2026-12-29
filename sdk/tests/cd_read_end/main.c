/**
 *    Name:         main.c
 *    Description:  A background read past the end of the disc (#1179). The disc is the program alone, so its end is
 *                  close; the program takes it from the TOC's lead-out. Reads that end on the last sector must end done
 *                  with the sectors' bytes, and those with a sector at the lead-out or past it must be refused, one
 *                  queued behind another read included. Built with CD_READ_END_OLD the start takes them, the control:
 *                  they don't end, and the wait gives up.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the master's SCI (and the screen), numbers decimal:
 *      "leadout <fad>"  the TOC's
 *      "case <name> <start> <state> <right>"  cd_read_start()'s result, the read's state once waited for (cd_read_state_t,
 *                  0 for one refused) and whether its bytes are right (0 where none are compared)
 *      "blocking <result> <fields>"  cd_block_sectors_read() of two sectors from the disc's last, and the fields it took
 *      "done"
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef CD_READ_END_OLD
#define VERSION		"cd_read_end old 0.1.0 (#1179)"
#else
#define VERSION		"cd_read_end 0.1.0 (#1179)"
#endif

// The TOC's lead-out: its last longword, the frame address in the low 24 bits (cd-block.h).
#define TOC_LEAD_OUT	(CD_BLOCK_TOC_ENTRIES - 1)
#define TOC_FAD_MASK	0x00FFFFFFUL
// The volume descriptor's sector: 150 sectors of pregap and ISO 9660's 16.
#define FIRST_FAD	(150U + 16U)
// The sectors the longer reads ask for.
#define SECTORS		16U
#define BYTES		(SECTORS * CDFS_SECTOR_SIZE)
// A read of these sectors ends in under a second: one that hasn't in this many fields never will.
#define WAIT_FIELDS	300U

static uint8_t _right[BYTES] __aligned(4);
static uint8_t _buffer[BYTES] __aligned(4);

static volatile uint32_t _fields;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
}

// One read, started and waited for. With compared, its bytes are checked against cd_block_sectors_read()'s of the same
// sectors, which is read first: it takes the drive.
static void
_case(const char *name, fad_t fad, uint32_t offset, uint32_t length, bool compared)
{
	char line[64];
	cd_read_t read = { .fad = fad, .offset = offset, .length = length, .buffer = _buffer };
	const uint32_t sectors = compared ? (offset + length + CDFS_SECTOR_SIZE - 1) / CDFS_SECTOR_SIZE : 0;

	memset(_right, 0, sizeof(_right));
	memset(_buffer, 0xA5, sizeof(_buffer));
	const bool have = compared && cd_block_sectors_read(fad, _right, sectors * CDFS_SECTOR_SIZE) == 0;

	const int32_t start = cd_read_start(&read);

	if (start == CD_READ_OK) {
		(void)cd_read_wait(&read, WAIT_FIELDS);
	}

	const bool right = have && memcmp(_buffer, _right + offset, length) == 0;

	snprintf(line, sizeof(line), "case %s %ld %u %u\n", name, (long)start, (unsigned int)read.state, right ? 1U : 0U);
	_print(line);
}

int
main(void)
{
	char line[64];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print(VERSION "\n");
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	cd_block_toc_t toc;

	if (cd_block_init() != 0 || cd_block_toc_get(&toc) != 0) {
		_print("no disc\ndone\n");
		while (true) {
		}
	}

	const fad_t end = toc.entries[TOC_LEAD_OUT] & TOC_FAD_MASK;

	snprintf(line, sizeof(line), "leadout %lu\n", (unsigned long)end);
	_print(line);

	// The last sector, and the last sixteen from a byte inside the first: both end where the disc does.
	_case("last", end - 1, 0, CDFS_SECTOR_SIZE, true);
	_case("tail", end - SECTORS, 100, BYTES - 100, true);
	// A byte more than the last sector, a start at the lead-out, and a range whose offset takes it there.
	_case("over", end - 1, 0, CDFS_SECTOR_SIZE + 1, false);
	_case("past", end, 0, 1, false);
#ifndef CD_READ_END_OLD
	// Only refused reads may be asked for these: taken, they would write past the buffer.
	_case("offset", end - 2, (2 * CDFS_SECTOR_SIZE) - 1, 2, false);
	_case("huge", FIRST_FAD, CDFS_SECTOR_SIZE, UINT32_MAX, false);

	// Behind a read under way, whose start read the TOC.
	cd_read_t first = { .fad = FIRST_FAD, .length = BYTES, .buffer = _buffer };
	cd_read_t over = { .fad = end - 1, .length = CDFS_SECTOR_SIZE + 1, .buffer = _right };
	const int32_t started = cd_read_start(&first);
	const int32_t refused = cd_read_start(&over);

	(void)cd_read_wait(&first, WAIT_FIELDS);
	snprintf(line, sizeof(line), "case queued %ld %u %u\n", (long)refused, (unsigned int)over.state,
	    (started == CD_READ_OK && first.state == CD_READ_STATE_DONE) ? 1U : 0U);
	_print(line);
#endif

	// The other way in: no refusal, the drive's sectors stop and the bound ends the wait.
	const uint32_t from = _fields;
	const int result = cd_block_sectors_read(end - 1, _buffer, 2 * CDFS_SECTOR_SIZE);

	snprintf(line, sizeof(line), "blocking %d %lu\n", result, (unsigned long)(_fields - from));
	_print(line);

	// The drive and the engine are right after all of them.
	_case("after", end - 1, 0, CDFS_SECTOR_SIZE, true);

	_print("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
