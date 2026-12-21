/**
 *    Name:         main.c
 *    Description:  fread of a pattern file through Janus's read() (#911): one byte, part of a sector, across a
 *                  sector's end, whole sectors, a record, reads into an odd address, reads in turns, the file's end,
 *                  a read hook, reads within the buffer's sector, the whole file into the 4 MB cartridge and reads
 *                  at places, every byte against the pattern. Each check prints a line through stdout (the master's
 *                  SCI) and on the screen; file_reads.py reads the lines and counts the CD block's Plays between the
 *                  marks.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <dram-cart.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "file_reads_test.h"

#define VERSION			"file_reads 0.1.0 (#911)"
#define PATTERN_PATH		"PATTERN.BIN"

// The largest read that isn't the whole file is FR_WHOLE_LENGTH; +4 leaves room for the odd destination.
#define BUFFER_BYTES		(FR_WHOLE_LENGTH + 4)

static _Alignas(4) uint8_t _buffer[BUFFER_BYTES];

static int _checks;
static int _passed;
static uint32_t _row = 3;

// The CD block's registers as cd_block_cmd_execute() takes them (libjanus's cd-block-internal.h, which a program
// doesn't see), as cd_load declares them: the test asks the CD block itself for its marks.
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

// The pattern's byte at file offset p: word i of sector k is FR_TAG | k << FR_TAG_SECTOR_SHIFT | i, big-endian, so
// the byte's place in the word picks the shift.
static uint8_t
_pattern_byte(uint32_t p)
{
	const uint32_t word = FR_TAG | ((p / FR_SECTOR_BYTES) << FR_TAG_SECTOR_SHIFT) | ((p % FR_SECTOR_BYTES) / 4);

	return (uint8_t)(word >> (8 * (3 - (p % 4))));
}

static uint32_t
_first_wrong(const uint8_t *got, uint32_t at, uint32_t length)
{
	for (uint32_t i = 0; i < length; i++) {
		if (got[i] != _pattern_byte(at + i)) {
			return i;
		}
	}

	return length;
}

static void
_show(const char *text)
{
	printf("%s\n", text);
	dbgio_printf("\x1b[%lu;1H%.39s", (unsigned long)_row, text);
	_row++;
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_check(uint32_t number, const char *name, bool ok, const char *detail)
{
	_checks++;

	char text[160];

	if (ok) {
		_passed++;
		snprintf(text, sizeof(text), "ok %lu %s", (unsigned long)number, name);
	} else {
		snprintf(text, sizeof(text), "FAIL %lu %s: %s", (unsigned long)number, name, detail);
	}

	_show(text);
}

// The script's mark in the native's --events: Get Filter Mode for the filter of the check's number, which nothing
// else asks for.
static void
_mark(uint32_t number)
{
	struct cd_block_regs regs = { .cr1 = FR_GET_MODE, .cr3 = (uint16_t)(number << 8) };
	struct cd_block_regs status = { 0 };

	(void)cd_block_cmd_execute(&regs, &status);
}

// Reads as the CD block does with no hook, as cd-block_read.c's _hook does, and counts its calls.
static uint32_t _hook_calls;

static int
_hook(fad_t fad, void *output_buffer, uint32_t length)
{
	_hook_calls++;
	cd_block_read_hook_set(NULL);
	const int ret = cd_block_sectors_read(fad, output_buffer, length);
	cd_block_read_hook_set(_hook);

	return ret;
}

static bool
_read(FILE *f, uint32_t at, uint32_t length, uint8_t *dst, char *detail, size_t detail_size)
{
	if (fseek(f, (long)at, SEEK_SET) != 0) {
		snprintf(detail, detail_size, "at %lu: fseek failed", (unsigned long)at);
		return false;
	}

	const size_t got = fread(dst, 1, length, f);
	const uint32_t wrong = _first_wrong(dst, at, (uint32_t)got);
	const long tell = ftell(f);

	if ((got == length) && (wrong == got) && (tell == (long)(at + length))) {
		return true;
	}

	snprintf(detail, detail_size, "at %lu: fread gave %lu of %lu, the first wrong byte at %lu, ftell %ld",
	    (unsigned long)at, (unsigned long)got, (unsigned long)length, (unsigned long)(at + wrong), tell);

	return false;
}

static void
_read_check(FILE *f, uint32_t number, const char *name, uint32_t at, uint32_t length, uint32_t dst_offset)
{
	char detail[120] = "";

	_mark(number);
	const bool ok = _read(f, at, length, _buffer + dst_offset, detail, sizeof(detail));
	_check(number, name, ok, detail);
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION);

	cpu_perf_init();
	dram_cart_init();

	FILE * const f = fopen(PATTERN_PATH, "r");

	if (f == NULL) {
		_check(0, "fopen", false, "PATTERN.BIN not opened");

		char summary[80];

		snprintf(summary, sizeof(summary), "file_reads: %d of %d", _passed, _checks);
		_show(summary);

		while (true) {
			dbgio_flush();
			vdp2_sync();
			vdp2_sync_wait();
		}
	}

	_read_check(f, FR_CHECK_ONE, "one byte", FR_ONE_AT, FR_ONE_LENGTH, 0);
	_read_check(f, FR_CHECK_PART, "part of a sector", FR_PART_AT, FR_PART_LENGTH, 0);
	_read_check(f, FR_CHECK_ACROSS, "across a sector's end", FR_ACROSS_AT, FR_ACROSS_LENGTH, 0);
	_read_check(f, FR_CHECK_WHOLE, "whole sectors", FR_WHOLE_AT, FR_WHOLE_LENGTH, 0);
	_read_check(f, FR_CHECK_RECORD, "a record", FR_RECORD_AT, FR_RECORD_LENGTH, 0);
	_read_check(f, FR_CHECK_ODD, "into an odd address", FR_ODD_AT, FR_ODD_LENGTH, 1);
	_read_check(f, FR_CHECK_ODD_WHOLE, "whole sectors into an odd address", FR_ODD_WHOLE_AT, FR_ODD_WHOLE_LENGTH, 1);

	// FR_CHECK_TURNS: FR_TURNS_COUNT reads of FR_TURNS_LENGTH in a row, each where the last ended, one check for
	// all of them with the first that fails as the reason.
	{
		char detail[160] = "";
		char full[160];
		bool ok = true;

		_mark(FR_CHECK_TURNS);

		for (uint32_t n = 0; n < FR_TURNS_COUNT; n++) {
			if (!_read(f, FR_TURNS_AT + n * FR_TURNS_LENGTH, FR_TURNS_LENGTH, _buffer, detail, sizeof(detail))) {
				snprintf(full, sizeof(full), "read %lu, %s", (unsigned long)n, detail);
				snprintf(detail, sizeof(detail), "%s", full);
				ok = false;
				break;
			}
		}

		_check(FR_CHECK_TURNS, "reads in turns", ok, detail);
	}

	// FR_CHECK_END: FR_END_BEFORE come, then a read gets none.
	{
		char detail[160] = "";

		_mark(FR_CHECK_END);
		fseek(f, FR_FILE_SIZE - FR_END_BEFORE, SEEK_SET);

		const size_t got = fread(_buffer, 1, FR_END_ASKED, f);
		const uint32_t wrong = _first_wrong(_buffer, FR_FILE_SIZE - FR_END_BEFORE, (uint32_t)got);
		const size_t again = fread(_buffer, 1, FR_END_ASKED, f);
		const int eof = feof(f) != 0;

		snprintf(detail, sizeof(detail), "gave %lu of %lu, the first wrong at %lu, then %lu, feof %d",
		    (unsigned long)got, (unsigned long)FR_END_ASKED,
		    (unsigned long)(FR_FILE_SIZE - FR_END_BEFORE + wrong), (unsigned long)again, eof);

		_check(FR_CHECK_END, "the file's end",
		    (got == FR_END_BEFORE) && (wrong == FR_END_BEFORE) && (again == 0) && eof, detail);
	}

	// FR_CHECK_HOOK: a record into an odd address with a read hook set, which counts its calls.
	{
		_hook_calls = 0;
		cd_block_read_hook_set(_hook);
		_read_check(f, FR_CHECK_HOOK, "with a read hook", FR_HOOK_AT, FR_HOOK_LENGTH, 1);
		cd_block_read_hook_set(NULL);

		char text[80];

		snprintf(text, sizeof(text), "hook calls %lu", (unsigned long)_hook_calls);
		_show(text);
	}

	// FR_CHECK_BUFFERED: two reads in one sector, the second the file's buffer's, with no command.
	{
		char detail[160] = "";

		_mark(FR_CHECK_BUFFERED);

		const bool first = _read(f, FR_BUFFERED_AT, FR_BUFFERED_LENGTH, _buffer, detail, sizeof(detail));
		const bool second = first && _read(f, FR_BUFFERED_AT + FR_BUFFERED_STEP, FR_BUFFERED_LENGTH, _buffer, detail,
		    sizeof(detail));

		_check(FR_CHECK_BUFFERED, "within the buffer's sector", first && second, detail);
	}

	// FR_CHECK_ALL: the whole file in one fread, into the 4 MB RAM cartridge, as the port's picture disc reads its
	// pack; timed, so the read's rate is known.
	{
		if (dram_cart_size_get() < FR_FILE_SIZE) {
			_check(FR_CHECK_ALL, "the whole file", false, "no 4 MB RAM cartridge");
		} else {
			uint8_t * const cart = dram_cart_area_get();

			_mark(FR_CHECK_ALL);
			fseek(f, 0, SEEK_SET);

			cpu_perf_t perf;

			cpu_perf_clear(&perf);
			cpu_perf_start(&perf);
			const size_t got = fread(cart, 1, FR_FILE_SIZE, f);
			cpu_perf_stop(&perf);
			const uint32_t us = cpu_perf_us_get(&perf);

			const uint32_t wrong = _first_wrong(cart, 0, (uint32_t)got);
			const long tell = ftell(f);

			char detail[160];

			snprintf(detail, sizeof(detail), "at 0: fread gave %lu of %lu, the first wrong byte at %lu, ftell %ld",
			    (unsigned long)got, (unsigned long)FR_FILE_SIZE, (unsigned long)wrong, tell);

			_check(FR_CHECK_ALL, "the whole file",
			    (got == FR_FILE_SIZE) && (wrong == FR_FILE_SIZE) && (tell == (long)FR_FILE_SIZE), detail);

			char text[80];

			snprintf(text, sizeof(text), "time all %lu us", (unsigned long)us);
			_show(text);
		}
	}

	// FR_CHECK_PLACES: reads at places the generator picks, the same on every run, timed each.
	{
		uint32_t x = FR_LCG_SEED;
		char detail[200] = "";
		bool ok = true;

		_mark(FR_CHECK_PLACES);

		for (uint32_t n = 0; n < FR_PLACES_COUNT; n++) {
			x = x * FR_LCG_A + FR_LCG_C;
			const uint32_t at = x % (FR_FILE_SIZE - FR_PLACES_LENGTH);

			char read_detail[160] = "";
			cpu_perf_t perf;

			// The timer around the _read call only, so the timing lines are the read's and nothing else.
			cpu_perf_clear(&perf);
			cpu_perf_start(&perf);
			const bool read_ok = _read(f, at, FR_PLACES_LENGTH, _buffer, read_detail, sizeof(read_detail));
			cpu_perf_stop(&perf);
			const uint32_t us = cpu_perf_us_get(&perf);

			char text[80];

			snprintf(text, sizeof(text), "time place %lu at %lu: %lu us", (unsigned long)n, (unsigned long)at,
			    (unsigned long)us);
			_show(text);

			if (!read_ok && ok) {
				snprintf(detail, sizeof(detail), "place %lu, %s", (unsigned long)n, read_detail);
				ok = false;
			}
		}

		_check(FR_CHECK_PLACES, "places", ok, detail);
	}

	_mark(FR_MARK_END);
	fclose(f);

	char summary[80];

	snprintf(summary, sizeof(summary), "file_reads: %d of %d", _passed, _checks);
	_show(summary);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}
