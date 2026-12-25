/**
 *    Name:         main.c
 *    Description:  A file read in pieces in one trip of the drive (#1023): FILE.BIN whole, in pieces with a Play each and
 *                  in pieces with cd_block_ahead_read() and fread(), timed, and then with everything else that uses the
 *                  CD block in the middle: another read, the program's own Play, its own partition, a pause, a file
 *                  opened, a background read, cd_block_init(). Every byte is checked against the file's pattern.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     25-12-2026 (0.1.1: the screen on, for a console's run)
 *    Author:       Sebastian Toyos
 *
 *    The controls: CD_AHEAD_PLAIN reads the pieces with cd_block_sectors_read(), a Play each, as before #1023;
 *    CD_AHEAD_STALE leaves the trip alone when another command comes, so the program's own Play gets its sectors.
 *
 *    The lines, on the master's SCI (and the screen): "case <number> <ok> <us>", cd_ahead_test.h's, and "done".
 */

#include <janus.h>

#include <cd-block/read.h>
#include <fs/cd/cdfs.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cd_ahead_test.h"

#define VERSION			"cd_ahead 0.1.1 (#1023)"

#define PIECE_BYTES		(CA_PIECE * CA_SECTOR_BYTES)

// The CD block's registers as cd_block_cmd_execute() takes them (libjanus's cd-block-internal.h, which a program doesn't
// see), as file_reads declares them: the marks.
struct cd_block_regs {
	uint16_t dtr;
	uint16_t hirq;
	uint16_t hirq_mask;
	uint16_t cr1;
	uint16_t cr2;
	uint16_t cr3;
	uint16_t cr4;
};

extern int cd_block_cmd_execute(struct cd_block_regs *regs, struct cd_block_regs *status);
#ifdef CD_AHEAD_STALE
extern void (*__cd_block_ahead_watch)(const struct cd_block_regs *regs);
#endif

// The CD block's registers themselves, for a command Janus doesn't see (the case "stopped").
#define CD_HIRQ			(*(volatile uint16_t *)0x25890008UL)
#define CD_CR(n)		(*(volatile uint16_t *)(0x25890018UL + (4UL * (n))))
#define HIRQ_CMOK		0x0001
#define SEEK_PAUSE_CR1		0x11FF
#define SEEK_PAUSE_CR2		0xFFFF

static _Alignas(4) uint8_t _piece[PIECE_BYTES];
static _Alignas(4) uint8_t _other[CA_OTHER_SIZE];
static _Alignas(4) uint8_t _sector[CA_SECTOR_BYTES];

static fad_t _file_fad;
static fad_t _other_fad;
static uint32_t _row = 3;
static volatile uint32_t _fields;
static volatile bool _asks;
static volatile bool _pauses;

static uint32_t
_word(uint32_t tag, uint32_t at)
{
	return tag | ((at / CA_SECTOR_BYTES) << CA_TAG_SECTOR_SHIFT) | ((at % CA_SECTOR_BYTES) / 4);
}

// Whether length bytes are the file's from at on, both multiples of 4.
static bool
_right(const void *bytes, uint32_t tag, uint32_t at, uint32_t length)
{
	const uint32_t * const words = bytes;

	for (uint32_t i = 0; i < length / 4; i++) {
		if (words[i] != _word(tag, at + (i * 4))) {
			return false;
		}
	}

	return true;
}

static void
_vblank_in(void *work __unused)
{
	_fields++;

	// The case "handler": a command from an interrupt handler between the reads' own.
	if (_asks) {
		cd_block_status_t status;

		(void)cd_block_cmd_status_get(&status);
	}

	// The case "crossed": one that takes the drive from the read under way.
	if (_pauses) {
		_pauses = false;
		(void)cd_block_cdda_pause();
	}
}

static void
_fields_wait(uint32_t fields)
{
	const uint32_t from = _fields;

	while ((_fields - from) < fields) {
	}
}

// The program's work with a piece.
static void
_work(void)
{
	const uint16_t from = cpu_frt_count_get();
	const uint32_t ticks = CA_WORK_US * (uint32_t)cpu_frt_count_1ms_get() / 1000;

	while ((uint16_t)(cpu_frt_count_get() - from) < ticks) {
	}
}

static void
_line(const char *line)
{
	printf("%s\n", line);
	dbgio_printf("\x1b[%lu;1H%.39s", (unsigned long)_row, line);
	_row++;
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_mark(uint32_t number)
{
	struct cd_block_regs regs = { .cr1 = CA_GET_MODE, .cr3 = (uint16_t)(number << 8) };
	struct cd_block_regs status = { 0 };

	(void)cd_block_cmd_execute(&regs, &status);
}

static uint32_t
_piece_length(uint32_t piece)
{
	const uint32_t left = CA_FILE_SIZE - (piece * PIECE_BYTES);

	return (left < PIECE_BYTES) ? left : PIECE_BYTES;
}

// FILE.BIN's piece, with the rest of the file announced, and its bytes.
static bool
_piece_read(uint32_t piece)
{
	const uint32_t length = _piece_length(piece);
	const fad_t fad = _file_fad + (piece * CA_PIECE);

#ifdef CD_AHEAD_PLAIN
	const int ret = cd_block_sectors_read(fad, _piece, length);
#else
	const uint32_t after = (piece + 1) * CA_PIECE;
	const int ret = cd_block_ahead_read(fad, 0, _piece, length, NULL,
	    (after < CA_FILE_SECTORS) ? (CA_FILE_SECTORS - after) : 0);
#endif
	const bool ok = (ret == 0) && _right(_piece, CA_FILE_TAG, piece * PIECE_BYTES, length);

	_work();
	return ok;
}

// What comes between two pieces, by the case.
static bool
_between(uint32_t number, uint32_t piece)
{
	switch (number) {
	case CA_SLOW:
		if (piece == 0) {
			_fields_wait(CA_SLOW_FIELDS);
		}
		return true;
	case CA_STOPPED:
		// The drive paused by a command Janus doesn't see, as one that never went on after the CD block was full.
		if (piece == 0) {
			while ((CD_HIRQ & HIRQ_CMOK) == 0) {
			}
			CD_HIRQ = (uint16_t)~HIRQ_CMOK;
			CD_CR(0) = SEEK_PAUSE_CR1;
			CD_CR(1) = SEEK_PAUSE_CR2;
			CD_CR(2) = 0;
			CD_CR(3) = 0;
			while ((CD_HIRQ & HIRQ_CMOK) == 0) {
			}
		}
		return true;
	case CA_READ:
		if ((piece % 8) == 0) {
			return (cd_block_sector_read(_other_fad + (piece / 8), _sector) == 0) &&
			    _right(_sector, CA_OTHER_TAG, (piece / 8) * CA_SECTOR_BYTES, CA_SECTOR_BYTES);
		}
		return true;
	case CA_PLAYED:
		// The program's own Play to partition 0, which it takes for empty: every read leaves it so.
		if (piece == 3) {
#ifdef CD_AHEAD_STALE
			__cd_block_ahead_watch = NULL;
#endif
			if ((cd_block_cmd_cd_dev_connection_set(0) != 0) ||
			    (cd_block_cmd_disk_play(0, _other_fad, CA_OWN_SECTORS) != 0)) {
				return false;
			}
			while (cd_block_cmd_sector_number_get(0) < CA_OWN_SECTORS) {
			}
			const bool ok = (cd_block_transfer_data(0, 0, _other, CA_OWN_SECTORS * CA_SECTOR_BYTES) == 0) &&
			    _right(_other, CA_OTHER_TAG, 0, CA_OWN_SECTORS * CA_SECTOR_BYTES);

			return (cd_block_cmd_sector_number_get(0) == 0) && ok;
		}
		return true;
	case CA_OWN:
		// A sector of the ones the program keeps in its own partition.
		if (piece < CA_OWN_SECTORS) {
			return (cd_block_cmd_sector_number_get(CA_OWN_PARTITION) == (int)(CA_OWN_SECTORS - piece)) &&
			    (cd_block_transfer_data(0, CA_OWN_PARTITION, _sector, CA_SECTOR_BYTES) == 0) &&
			    _right(_sector, CA_OTHER_TAG, piece * CA_SECTOR_BYTES, CA_SECTOR_BYTES);
		}
		return true;
	case CA_FOPEN:
		if (piece == 2) {
			FILE * const f = fopen("OTHER.BIN", "rb");

			if (f == NULL) {
				return false;
			}

			const size_t got = fread(_other, 1, CA_OTHER_SIZE, f);

			fclose(f);
			return (got == CA_OTHER_SIZE) && _right(_other, CA_OTHER_TAG, 0, CA_OTHER_SIZE);
		}
		return true;
	case CA_BACKGROUND:
		if (piece == 2) {
			cd_read_t read = { .fad = _other_fad, .length = CA_OTHER_SIZE, .buffer = _other };

			(void)memset(_other, 0, sizeof(_other));
			if (cd_read_start(&read) != CD_READ_OK) {
				return false;
			}
			const cd_read_state_t state = cd_read_wait(&read, 0);

			// The engine lets the drive go at its next updates.
			while (cd_read_busy()) {
				cd_read_update();
			}
			cd_read_update();
			return (state == CD_READ_STATE_DONE) && _right(_other, CA_OTHER_TAG, 0, CA_OTHER_SIZE);
		}
		return true;
	case CA_CROSSED:
		// The next piece's sectors take two fields to come, less the work.
		_pauses = (piece == 2);
		return true;
	case CA_INIT:
		return (piece != 2) || (cd_block_init() == 0);
	default:
		return true;
	}
}

static void
_case_end(uint32_t number, bool ok, cpu_perf_t *perf)
{
	char line[64];

	cpu_perf_stop(perf);
	snprintf(line, sizeof(line), "case %lu %d %lu", (unsigned long)number, ok ? 1 : 0,
	    (unsigned long)cpu_perf_us_get(perf));
	_line(line);
}

// The file by pieces, in order, with the case's other use of the CD block between them.
static void
_pieces(uint32_t number)
{
#ifdef CD_AHEAD_PLAIN
	// Only the cases this control is for, 10 s of the drive each.
	if ((number != CA_PIECED) && (number != CA_HANDLER) && (number != CA_SLOW) && (number != CA_OWN)) {
		return;
	}
#endif
	cpu_perf_t perf;
	bool ok = true;

	_mark(number);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t piece = 0; piece < CA_PIECES; piece++) {
		// Every byte is looked at, and every case goes to its end.
		ok = _piece_read(piece) && ok;
		ok = _between(number, piece) && ok;
	}
	_case_end(number, ok, &perf);
}

// The screen on, for a console's photo of the lines: the emulator's are read from the SCI.
void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION);

	cpu_perf_init();

	cdfs_path_entry_t entry;
	cpu_perf_t perf;
	uint8_t * const whole = (uint8_t *)LWRAM(0);

	if ((cd_block_init() != 0) || (cdfs_path_find("OTHER.BIN", &entry) != 0)) {
		_line("no OTHER.BIN");
		return;
	}
	_other_fad = entry.starting_fad;
	if (cdfs_path_find("FILE.BIN", &entry) != 0) {
		_line("no FILE.BIN");
		return;
	}
	_file_fad = entry.starting_fad;

	// In one go.
	_mark(CA_WHOLE);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	int ret = cd_block_sectors_read(_file_fad, whole, CA_FILE_SIZE);
	_case_end(CA_WHOLE, ret == 0, &perf);
	if (!_right(whole, CA_FILE_TAG, 0, CA_FILE_SIZE)) {
		_line("the whole file's bytes are wrong");
	}

	// In pieces, a Play each: what the trip saves.
	bool ok = true;

	_mark(CA_PLAIN);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t piece = 0; piece < CA_PIECES; piece++) {
		ret = cd_block_sectors_read(_file_fad + (piece * CA_PIECE), _piece, _piece_length(piece));
		ok = (ret == 0) && _right(_piece, CA_FILE_TAG, piece * PIECE_BYTES, _piece_length(piece)) && ok;
		_work();
	}
	_case_end(CA_PLAIN, ok, &perf);

	_pieces(CA_PIECED);

	// stdio's, a sector at a time, with no more work than looking at it.
	_mark(CA_FREAD);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);

	FILE * const f = fopen("FILE.BIN", "rb");
	uint32_t at = 0;

	ok = (f != NULL);
	while (ok && (at < CA_FILE_SIZE)) {
		const uint32_t left = CA_FILE_SIZE - at;
		const uint32_t length = (left < CA_SECTOR_BYTES) ? left : CA_SECTOR_BYTES;

		const size_t got = fread(_piece, 1, CA_SECTOR_BYTES, f);

		ok = (got == length) && _right(_piece, CA_FILE_TAG, at, length);
		at += length;
	}
	if (f != NULL) {
		fclose(f);
	}
	_case_end(CA_FREAD, ok, &perf);

	_asks = true;
	_pieces(CA_HANDLER);
	_asks = false;

	_pieces(CA_SLOW);
	_pieces(CA_STOPPED);

	// Out of order: each piece from the last to the first, the rest of the file announced every time.
	_mark(CA_BACK);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	ok = true;
	for (uint32_t piece = 8; piece > 0; piece--) {
		ok = _piece_read(piece - 1) && ok;
	}
	_case_end(CA_BACK, ok, &perf);

	_pieces(CA_READ);
	_pieces(CA_PLAYED);

	// The program's own sectors, there before the trip: their Play is no case's.
	_mark(CA_CASES + 1);
	ret = cd_block_cmd_selector_reset(0, CA_OWN_PARTITION);
	if ((ret == 0) && ((ret = cd_block_cmd_cd_dev_connection_set(CA_OWN_PARTITION)) == 0) &&
	    ((ret = cd_block_cmd_disk_play(0, _other_fad, CA_OWN_SECTORS)) == 0)) {
		while (cd_block_cmd_sector_number_get(CA_OWN_PARTITION) < CA_OWN_SECTORS) {
		}
	}
	_pieces(CA_OWN);

	_pieces(CA_FOPEN);
	_pieces(CA_BACKGROUND);
	_pieces(CA_INIT);
	_pieces(CA_CROSSED);
	_mark(CA_CASES + 1);

	_line("done");
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
