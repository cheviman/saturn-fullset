/**
 *    Name:         main.c
 *    Description:  The save test disc (#35): writes, reads and deletes files in the console's backup memory
 *                  and a backup cartridge through the save API, and leaves the record in VDP2 VRAM for
 *                  sdk/tests/save.py to read from the emulator's dump.
 *    Version:      0.1.1
 *    Created:      29-11-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Which run it is comes from the devices, as after a power cycle: a device that already holds SAVE_B is run 2
 *    (list, verify and read what run 1 left), any other is run 1. The pad says what a player would: A held lets
 *    the program format a device the BIOS reports unformatted (never without it), B held runs only the name one
 *    character too long through save_write, C held deletes the test's own files (by name and comment) before the
 *    run, X held runs the whole test, which fills the memories (without it only A and B are written), Y held
 *    is the screen's control, and Z held stops at the format (with A) and writes no file. The screen says in fixed rows what runs now and how the run ended, and above them
 *    each step that did not give what the program expected.
 */

#include <janus.h>
#include <mm/lwram.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "save_test.h"

#define RECORD	((volatile uint16_t *)VDP2_VRAM_ADDR(0, SAVE_TEST_RECORD_OFFSET))
static uint32_t _entries;

static void
_rec(uint16_t tag, uint8_t device, uint8_t status, uint32_t a, uint32_t b, uint32_t c)
{
	if (_entries == SAVE_TEST_RECORD_MAX) {
		return;
	}
	RECORD[_entries * 8 + 0] = tag;
	RECORD[_entries * 8 + 1] = (uint16_t)((device << 8) | status);
	RECORD[_entries * 8 + 2] = (uint16_t)(a >> 16);
	RECORD[_entries * 8 + 3] = (uint16_t)(a & 0xFFFF);
	RECORD[_entries * 8 + 4] = (uint16_t)(b >> 16);
	RECORD[_entries * 8 + 5] = (uint16_t)(b & 0xFFFF);
	RECORD[_entries * 8 + 6] = (uint16_t)(c >> 16);
	RECORD[_entries * 8 + 7] = (uint16_t)(c & 0xFFFF);
	_entries++;
}

#define NO_DEVICE	0xFF
#define NO_STATUS	0xFF

static uint32_t
_pack4(const char *p)
{
	return ((uint32_t)(uint8_t)p[0] << 24) |
	       ((uint32_t)(uint8_t)p[1] << 16) |
	       ((uint32_t)(uint8_t)p[2] << 8) |
	       ((uint32_t)(uint8_t)p[3]);
}

static void
_rec_bytes(uint8_t table, const void *bytes, size_t n)
{
	const uint8_t *p = bytes;
	uint32_t chunk = 0;
	while (n > 0) {
		const uint32_t len = (n < 12) ? n : 12;
		// The last chunk is padded with 0 after its bytes, so every byte keeps its place in the 12.
		char padded[12] = { 0 };
		memcpy(padded, p, len);
		_rec(SAVE_TEST_TAG_RAW, table, (uint8_t)chunk, _pack4(padded), _pack4(padded + 4), _pack4(padded + 8));
		chunk++;
		p += len;
		n -= len;
	}
}

#define DATA_ROOM	0xE0000
static uint8_t *_data;

static void
_fill(uint32_t bytes, uint8_t seed)
{
	for (uint32_t i = 0; i < bytes; i++) {
		_data[i] = SAVE_TEST_BYTE(i, seed);
	}
}

static uint32_t
_diffs(uint32_t bytes, uint8_t seed, uint32_t *first)
{
	uint32_t count = 0;
	*first = 0xFFFFFFFF;
	for (uint32_t i = 0; i < bytes; i++) {
		if (_data[i] != SAVE_TEST_BYTE(i, seed)) {
			if (*first == 0xFFFFFFFF) {
				*first = i;
			}
			count++;
		}
	}
	return count;
}

static void
_frame(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

static bool
_list(save_device_t d)
{
	static save_file_t files[16];
	uint16_t count = 0;
	save_status_t status = save_list(d, files, 16, &count);
	_rec(SAVE_TEST_TAG_LIST, (uint8_t)d, (uint8_t)status, count, 0, 0);

	bool found_b = false;
	uint16_t limit = (count < 16) ? count : 16;
	for (uint16_t i = 0; i < limit; i++) {
		save_file_t *f = &files[i];
		_rec(SAVE_TEST_TAG_ENTRY, (uint8_t)d, NO_STATUS,
		    _pack4(f->filename + 0), _pack4(f->filename + 4), _pack4(f->filename + 8));
		_rec(SAVE_TEST_TAG_ENTRY2, (uint8_t)d, NO_STATUS,
		    _pack4(f->comment + 0), _pack4(f->comment + 4),
		    ((uint32_t)(uint8_t)f->comment[8] << 24) | ((uint32_t)(uint8_t)f->comment[9] << 16) |
		    ((uint32_t)(uint8_t)f->comment[10] << 8) | (uint32_t)f->language);
		_rec(SAVE_TEST_TAG_ENTRY3, (uint8_t)d, NO_STATUS,
		    f->date, f->data_size, f->block_size);
		if (strcmp(f->filename, SAVE_TEST_B_NAME) == 0) {
			found_b = true;
		}
	}
	return found_b;
}

// Whether B's name is in the console's own internal backup memory, read byte by byte (save_test.h says where and
// why): what tells, on the console, the BIOS's library from the SAROO's (#789).
static bool
_backup_ram_has_b(void)
{
	const volatile uint8_t *ram = (const volatile uint8_t *)SAVE_TEST_BACKUP_RAM;
	const char *name = SAVE_TEST_B_NAME;
	const uint32_t length = strlen(name);
	uint32_t matched = 0;
	for (uint32_t a = 1; a < SAVE_TEST_BACKUP_RAM_BYTES; a += 2) {
		const char c = (char)ram[a];
		if (c == name[matched]) {
			if (++matched == length) {
				return true;
			}
		} else {
			matched = (c == name[0]) ? 1 : 0;
		}
	}
	return false;
}

// ---- The screen, for the console --------------------------------------------------------------------------------

// What runs and what came back, in words, so that a run on the console can be read off the screen (#35): every
// step that does not give what the program expects is a line, and the last line says the run is over. The record
// stays the test's reference (save.py); dbgio's page is VDP2 VRAM's top 16 KB, past the record (save_test.h).
#define SAVE_TEST_ANY	((save_status_t)0xFF)	/* a step whose status is only shown: run 2's B, flipped by save.py */

static uint32_t _unexpected;

static const char *
_dev_name(save_device_t d)
{
	return (d == SAVE_DEVICE_INTERNAL) ? "INT" : "CART";
}

// Every line has its row and is cut to SCREEN_COLS, so none wraps: 224 lines of 8 show 28 rows of 40 cells, and
// dbgio drops what is written past the last (cons.c). The log's lines stop at SCREEN_LOG_LAST and are counted from
// there; what runs now and the result keep their own rows.
#define SCREEN_COLS		38
#define SCREEN_LOG_FIRST	3
#define SCREEN_LOG_LAST		21
#define SCREEN_MORE		22
#define SCREEN_STEP		24
#define SCREEN_RESULT		26

static uint32_t _log_row = SCREEN_LOG_FIRST;
static uint32_t _log_more;

static void
_row(uint32_t row, const char *text)
{
	char cut[SCREEN_COLS + 1];
	snprintf(cut, sizeof(cut), "%-*s", SCREEN_COLS, text);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)row, cut);
	dbgio_flush();
	_frame();
}

static void __printflike(1, 2)
_log(const char *format, ...)
{
	char text[SCREEN_COLS + 1];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	if (_log_row <= SCREEN_LOG_LAST) {
		_row(_log_row++, text);
		return;
	}
	_log_more++;
	snprintf(text, sizeof(text), "... AND %lu MORE", (unsigned long)_log_more);
	_row(SCREEN_MORE, text);
}

static void
_step(save_device_t d, const char *step, const char *name)
{
	char text[SCREEN_COLS + 1];
	snprintf(text, sizeof(text), "NOW: %s %s %s", _dev_name(d), step, name);
	_row(SCREEN_STEP, text);
}

static void
_result(void)
{
	char text[SCREEN_COLS + 1];
	if (_unexpected == 0) {
		snprintf(text, sizeof(text), "SAVE TEST DONE: ALL AS EXPECTED");
	} else {
		snprintf(text, sizeof(text), "SAVE TEST DONE: %lu NOT AS EXPECTED", (unsigned long)_unexpected);
	}
	_row(SCREEN_STEP, "");
	_row(SCREEN_RESULT, text);
}

static save_status_t
_expect(save_device_t d, const char *step, const char *name, save_status_t got, save_status_t want)
{
	if (want == SAVE_TEST_ANY) {
		_log("%s %s %s: %s", _dev_name(d), step, name, save_status_string(got));
	} else if (got != want) {
		_unexpected++;
		_log("! %s %s %s: %s", _dev_name(d), step, name, save_status_string(got));
	}
	return got;
}

static save_status_t
_write(save_device_t d, uint32_t file, const char *name, const char *comment, uint8_t seed, uint32_t bytes,
    save_status_t want)
{
	_step(d, "WRITE", name);
	_fill(bytes, seed);
	save_status_t status = save_write(d, name, comment, SAVE_TEST_LANGUAGE, _data, bytes, false);
	_rec(SAVE_TEST_TAG_WRITE, (uint8_t)d, (uint8_t)status, file, bytes, 0);
	return _expect(d, "WRITE", name, status, want);
}

static void
_verify(save_device_t d, uint32_t file, const char *name, uint8_t seed, uint32_t bytes, save_status_t want)
{
	_step(d, "VERIFY", name);
	_fill(bytes, seed);
	save_status_t status = save_verify(d, name, _data);
	_rec(SAVE_TEST_TAG_VERIFY, (uint8_t)d, (uint8_t)status, file, 0, 0);
	_expect(d, "VERIFY", name, status, want);
}

// judged: every byte must be what was written; otherwise (run 2's B) how many differ is only shown.
static void
_read(save_device_t d, uint32_t file, const char *name, uint8_t seed, bool judged)
{
	_step(d, "READ", name);
	memset(_data, 0, DATA_ROOM);
	size_t got = 0;
	save_status_t status = save_read(d, name, _data, DATA_ROOM, &got);
	uint32_t first;
	uint32_t diffs = _diffs(got, seed, &first);
	_rec(SAVE_TEST_TAG_READ, (uint8_t)d, (uint8_t)status, file, got, diffs);
	if (diffs != 0) {
		_rec(SAVE_TEST_TAG_FIRSTDIFF, (uint8_t)d, NO_STATUS, file, first, _data[first]);
	}
	_expect(d, "READ", name, status, SAVE_OK);
	if (diffs != 0 || !judged) {
		if (judged) {
			_unexpected++;
		}
		_log("%s%s READ %s: %lu DIFFER", judged ? "! " : "", _dev_name(d), name, (unsigned long)diffs);
	}
}

static void
_delete(save_device_t d, uint32_t file, const char *name)
{
	_step(d, "DELETE", name);
	save_status_t status = save_delete(d, name);
	_rec(SAVE_TEST_TAG_DELETE, (uint8_t)d, (uint8_t)status, file, 0, 0);
	_expect(d, "DELETE", name, status, SAVE_OK);
}

static void
_pad_name(char *name, uint32_t k)
{
	strcpy(name, SAVE_TEST_PAD_NAME);
	const size_t len = strlen(SAVE_TEST_PAD_NAME);
	name[len] = (char)('0' + k / 10);
	name[len + 1] = (char)('0' + k % 10);
	name[len + 2] = '\0';
}

// Whether the library's count of what fits goes by the size asked for: a 1-byte file fits and one as large as the
// whole memory doesn't. The SAROO's gives half its free blocks for any size (docs/decisions.md); with nothing free it
// can't be told, and that is taken as no.
//? Not run on a SAROO: the native emulator's BIOS only shows the yes.
static bool
_sized(save_device_t d, uint32_t total_bytes)
{
	uint32_t one = 0, whole = 0;
	const bool asked = save_fits(d, 1, &one) == SAVE_OK && save_fits(d, total_bytes, &whole) == SAVE_OK;
	const bool sized = asked && one != 0 && whole == 0;
	_rec(SAVE_TEST_TAG_SIZED, (uint8_t)d, NO_STATUS, one, whole, sized);
	return sized;
}

// C held: the test's own files go first, those whose name and comment are both the test's, and nothing else.
static bool
_clean_one(save_device_t d, const char *name, const char *comment, bool large)
{
	save_file_t f;
	if (save_find(d, name, &f) != SAVE_OK || strcmp(f.comment, comment) != 0) {
		return false;
	}
	if (!large && f.data_size > SAVE_TEST_CLEAN_MAX) {
		_log("%s %s: LARGE, LEFT", _dev_name(d), name);
		return false;
	}
	_step(d, "DELETE", name);
	return save_delete(d, name) == SAVE_OK;
}

static uint32_t
_clean(save_device_t d, bool large)
{
	uint32_t deleted = 0;
	deleted += _clean_one(d, SAVE_TEST_A_NAME, SAVE_TEST_A_COMMENT, large);
	deleted += _clean_one(d, SAVE_TEST_B_NAME, SAVE_TEST_B_COMMENT, large);
	deleted += _clean_one(d, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_COMMENT, large);
	deleted += _clean_one(d, SAVE_TEST_LESS_NAME, SAVE_TEST_FILL_COMMENT, large);
	for (uint32_t k = 0; k < SAVE_TEST_PAD_MAX; k++) {
		char name[SAVE_NAME_MAX + 1];
		_pad_name(name, k);
		deleted += _clean_one(d, name, SAVE_TEST_PAD_COMMENT, large);
	}
	return deleted;
}

static void
_sweep(save_device_t d)
{
	// Straight through bup.h, not save_write: what the BIOS does with each character is the measurement.
	for (uint32_t c = SAVE_TEST_SWEEP_FIRST; c <= SAVE_TEST_SWEEP_LAST; c++) {
		char name[12] = { 0 };
		strncpy(name, SAVE_TEST_SWEEP_PREFIX, sizeof(name) - 1);
		name[strlen(SAVE_TEST_SWEEP_PREFIX)] = (char)c;
		name[11] = 0;

		bup_directory_t entry;
		memset(&entry, 0, sizeof(entry));
		memcpy(entry.filename, name, 12);
		entry.language = SAVE_TEST_LANGUAGE;
		entry.data_size = 1;
		entry.date = 0;

		strncpy(entry.comment, SAVE_TEST_SWEEP_COMMENT, sizeof(entry.comment) - 1);
		entry.comment[strlen(SAVE_TEST_SWEEP_COMMENT)] = (char)c;

		const uint8_t one = 0x5A;
		bup_status_t w = bup_write((bup_device_t)d, &entry, &one, BUP_WRITE_MODE_PROTECT);

		bup_directory_t back;
		memset(&back, 0, sizeof(back));
		int32_t n = bup_dir((bup_device_t)d, name, 1, &back);
		uint32_t same = (n != 0 && memcmp(back.filename, name, 12) == 0) ? 1 : 0;
		if (n != 0 && memcmp(back.comment, entry.comment, sizeof(entry.comment)) == 0)
			same |= 2;

		// A name that was already there is another program's file: it is neither written over nor deleted.
		bup_status_t del = (w == BUP_OK) ? bup_delete((bup_device_t)d, name) : w;

		_rec(SAVE_TEST_TAG_SWEEP, (uint8_t)d, (uint8_t)del, c, (uint32_t)w, same);
	}
}

static uint32_t
_fill_size(save_device_t d, uint32_t total)
{
	uint32_t lo = 1, hi = total, best = 0;
	while (lo <= hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		uint32_t count = 0;
		save_status_t status = save_fits(d, mid, &count);
		if (status == SAVE_OK && count >= 1) {
			best = mid;
			lo = mid + 1;
		} else {
			if (mid == 0) {
				break;
			}
			hi = mid - 1;
		}
	}
	return best;
}

static save_status_t
_space(save_device_t d, save_space_t *sp)
{
	save_status_t status = save_space(d, sp);
	_rec(SAVE_TEST_TAG_SPACE, (uint8_t)d, (uint8_t)status, sp->total_bytes, sp->block_bytes, sp->free_blocks);
	_rec(SAVE_TEST_TAG_SPACE2, (uint8_t)d, (uint8_t)status, sp->total_blocks, sp->free_bytes, 0);
	return status;
}

void
main(void)
{
	vdp2_tvmd_display_set();
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	dbgio_dev_font_load();
	dbgio_puts("SATURN-FULLSET SAVE TEST (#35)\n\n"
	    "HOLD A: FORMAT A MEMORY THE BIOS\n"
	    "        REPORTS UNFORMATTED\n"
	    "HOLD B: ONLY THE NAME TOO LONG\n"
	    "HOLD C: FIRST DELETE THIS TEST'S\n"
	    "        OWN FILES\n"
	    "HOLD X: THE WHOLE TEST. IT FILLS\n"
	    "        THE MEMORIES: NOT WITH A SAROO\n"
	    "HOLD Y: SCREEN CONTROL\n"
	    "HOLD Z: NO FILES, ONLY A'S FORMAT\n");
	dbgio_flush();
	_frame();

	input_init();
	while (smpc_rtc_time_get()->year == 0) {
		_frame();
		input_update();
	}

	// A button counts if it is held in any of the frames of the window (save_test.h says why the window).
	smpc_peripheral_digital_t pad;
	uint16_t held = 0;
	for (uint32_t i = 0; i < SAVE_TEST_PAD_FRAMES; i++) {
		_frame();
		input_update();
		smpc_peripheral_digital_port(1, &pad);
		held |= pad.pressed.raw;
	}
	bool format_allowed = (held & PERIPHERAL_DIGITAL_A) != 0;
	const bool long_name_only = (held & PERIPHERAL_DIGITAL_B) != 0;
	const bool clean = (held & PERIPHERAL_DIGITAL_C) != 0;
	const bool full = (held & PERIPHERAL_DIGITAL_X) != 0;
	const bool format_only = (held & PERIPHERAL_DIGITAL_Z) != 0;
	const bool screen_control = (held & PERIPHERAL_DIGITAL_Y) != 0;
	dbgio_puts("\x1b[H\x1b[2J");
	_row(1, "SATURN-FULLSET SAVE TEST (#35)");
	_log("HELD:%s%s%s%s%s%s", format_allowed ? " A" : "", long_name_only ? " B" : "", clean ? " C" : "",
	    full ? " X" : "", screen_control ? " Y" : "", format_only ? " Z" : "");
	for (uint32_t i = 0; screen_control && i < SAVE_TEST_SCREEN_LINES; i++) {
		_log("SCREEN CONTROL, LINE %lu", (unsigned long)i);
	}

	// Janus's VBLANK-IN sends no INTBACK while a collection waits to be taken in (smpc_peripheral.c's
	// _collection_complete), so from here the SMPC is idle and the BIOS's library has it for its RESDISA
	// and RESENAB; the clock stays at what was read, which is the date of every write.
	_frame();
	_frame();

	_rec(SAVE_TEST_TAG_START, NO_DEVICE, NO_STATUS, format_allowed, held, 0);
	const smpc_time_t *t = smpc_rtc_time_get();
	_rec(SAVE_TEST_TAG_CLOCK, NO_DEVICE, NO_STATUS, t->year,
	     (t->month << 24) | (t->day << 16) | (t->hours << 8) | t->minutes, t->week_day);

	save_work_t *work = lwram_malloc(sizeof(save_work_t));
	_data = lwram_malloc(DATA_ROOM);

	// bup_init is called once on its own first, so the table it leaves is recorded as it is (bup.c turns the
	// BIOS's own layout into bup_devices_t; the table filled with SAVE_TEST_RAW_FILL first shows what it left
	// untouched); save_init then calls it again on the same work area.
	bup_devices_t probe;
	memset(&probe, SAVE_TEST_RAW_FILL, sizeof(probe));
	bup_init(work, &probe);
	_rec_bytes(SAVE_TEST_RAW_DEVICES, &probe, sizeof(probe));
	// Where the library's function table is (#789): the BIOS's init leaves it where its library is; another library
	// that takes the BIOS's place (the SAROO's) leaves its own. Shown with the program's library area beside it.
	extern bup_stub_t *__bup_stub;
	_log("BUP TABLE %08lX LIB %08lX", (unsigned long)(uintptr_t)__bup_stub,
	    (unsigned long)(uintptr_t)work->lib);
	save_status_t init_status = save_init(work);
	_rec(SAVE_TEST_TAG_INIT, NO_DEVICE, (uint8_t)init_status, 0, 0, 0);
	_expect(SAVE_DEVICE_INTERNAL, "INIT", "", init_status, SAVE_OK);

	// B held: only the name one character too long, through save_write. libjanus keeps its asserts in Release
	// (LIBJANUS_DEBUG_RELEASE, sdk/cmake/libjanus.cmake), and there save_write stops at its named assert, which
	// resets the VDP2 to print it; without them (LIBJANUS_DEBUG_RELEASE=0) it returns SAVE_BAD_NAME. A mode of its
	// own, so the stop takes nothing else of the run with it.
	if (long_name_only) {
		_write(SAVE_DEVICE_INTERNAL, SAVE_TEST_FILE_LONG, SAVE_TEST_LONG_NAME, SAVE_TEST_A_COMMENT,
		    SAVE_TEST_A_SEED, SAVE_TEST_A_BYTES, SAVE_BAD_NAME);
		_rec(SAVE_TEST_TAG_END, NO_DEVICE, NO_STATUS, _entries, _unexpected, 0);
		_result();
		while (true) {
		}
	}

	for (int di = 0; di < 2; di++) {
		save_device_t d = (di == 0) ? SAVE_DEVICE_INTERNAL : SAVE_DEVICE_CARTRIDGE;
		_rec(SAVE_TEST_TAG_DEVICE, (uint8_t)d, NO_STATUS, save_connected(d), save_partitions(d), 0);
		if (!save_connected(d)) {
			_log("%s: NOT CONNECTED", _dev_name(d));
			continue;
		}

		save_space_t sp = { 0 };
		save_status_t status = _space(d, &sp);

		if (status == SAVE_UNFORMATTED) {
			_fill(SAVE_TEST_A_BYTES, SAVE_TEST_A_SEED);
			save_status_t wst = save_write(d, SAVE_TEST_A_NAME, SAVE_TEST_A_COMMENT, SAVE_TEST_LANGUAGE,
			    _data, SAVE_TEST_A_BYTES, false);
			_rec(SAVE_TEST_TAG_UNFORMAT, (uint8_t)d, (uint8_t)wst, 0, 0, 0);
			_expect(d, "WRITE", SAVE_TEST_A_NAME, wst, SAVE_UNFORMATTED);
			if (!format_allowed) {
				_log("%s: UNFORMATTED, LEFT AS IT IS", _dev_name(d));
				continue;
			}
			_step(d, "FORMAT", "");
			save_status_t fmt_status = save_format(d);
			_rec(SAVE_TEST_TAG_FORMAT, (uint8_t)d, (uint8_t)fmt_status, 0, 0, 0);
			_expect(d, "FORMAT", "", fmt_status, SAVE_OK);
			status = _space(d, &sp);
		}

		if (_expect(d, "SPACE", "", status, SAVE_OK) != SAVE_OK) {
			continue;
		}

		if (format_only) {
			_log("%s: FORMATTED, NO FILES WRITTEN", _dev_name(d));
			continue;
		}

		// Large files are written and deleted only with X, and only when the library counts with their size.
		const bool large = full && _sized(d, sp.total_bytes);
		if (full && !large) {
			_unexpected++;
			_log("! %s SIZE NOT COUNTED: NOT FILLED", _dev_name(d));
		}

		if (clean) {
			uint32_t deleted = _clean(d, large);
			_rec(SAVE_TEST_TAG_CLEAN, (uint8_t)d, NO_STATUS, deleted, 0, 0);
			_log("%s: %lu OF THIS TEST'S FILES DELETED", _dev_name(d), (unsigned long)deleted);
			_space(d, &sp);
		}

		bool is_run2 = _list(d);
		_log("%s: RUN %d...", _dev_name(d), is_run2 ? 2 : 1);
		if (is_run2) {
			_rec(SAVE_TEST_TAG_RUN, (uint8_t)d, NO_STATUS, 2, 0, 0);
			_verify(d, SAVE_TEST_FILE_B, SAVE_TEST_B_NAME, SAVE_TEST_B_SEED, SAVE_TEST_B_BYTES, SAVE_TEST_ANY);

			save_file_t f;
			memset(&f, 0, sizeof(f));
			save_status_t st = save_find(d, SAVE_TEST_FILL_NAME, &f);
			_rec(SAVE_TEST_TAG_FITS, (uint8_t)d, (uint8_t)st, f.data_size, 0, 0);
			if (st == SAVE_NOT_FOUND) {
				_log("%s NO SAVE_FILL (RUN 1 WITHOUT X)", _dev_name(d));
			} else if (_expect(d, "FIND", SAVE_TEST_FILL_NAME, st, SAVE_OK) == SAVE_OK) {
				_verify(d, SAVE_TEST_FILE_FILL, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_SEED, f.data_size, SAVE_OK);
				_read(d, SAVE_TEST_FILE_FILL, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_SEED, true);
			}
			_read(d, SAVE_TEST_FILE_B, SAVE_TEST_B_NAME, SAVE_TEST_B_SEED, false);
		} else {
			_rec(SAVE_TEST_TAG_RUN, (uint8_t)d, NO_STATUS, 1, 0, 0);
			if (large && d == SAVE_DEVICE_INTERNAL) {
				_step(d, "CHARACTER SWEEP", "");
				_sweep(d);
			}

			save_status_t name_status_long = save_name_check(SAVE_TEST_LONG_NAME);
			_rec(SAVE_TEST_TAG_NAME, (uint8_t)d, (uint8_t)name_status_long, 1, 0, 0);
			_expect(d, "NAME CHECK", SAVE_TEST_LONG_NAME, name_status_long, SAVE_BAD_NAME);
			save_status_t name_status_a = save_name_check(SAVE_TEST_A_NAME);
			_rec(SAVE_TEST_TAG_NAME, (uint8_t)d, (uint8_t)name_status_a, 0, 0, 0);
			_expect(d, "NAME CHECK", SAVE_TEST_A_NAME, name_status_a, SAVE_OK);

			// Only what this run wrote is deleted: a file already there under A's name is another program's.
			const bool a_ours = _write(d, SAVE_TEST_FILE_A, SAVE_TEST_A_NAME, SAVE_TEST_A_COMMENT,
			    SAVE_TEST_A_SEED, SAVE_TEST_A_BYTES, SAVE_OK) == SAVE_OK;
			_write(d, SAVE_TEST_FILE_B, SAVE_TEST_B_NAME, SAVE_TEST_B_COMMENT, SAVE_TEST_B_SEED,
			       SAVE_TEST_B_BYTES, SAVE_OK);
			_list(d);

			// A prefix: bup_dir counts what it matches (save_find's exact compare holds either way).
			bup_directory_t prefix[4];
			int32_t matched = bup_dir((bup_device_t)d, SAVE_TEST_PREFIX, 4, prefix);
			_rec(SAVE_TEST_TAG_PREFIX, (uint8_t)d, NO_STATUS, (uint32_t)matched, 0, 0);

			save_file_t a_entry;
			memset(&a_entry, 0, sizeof(a_entry));
			if (save_find(d, SAVE_TEST_A_NAME, &a_entry) == SAVE_OK) {
				_rec_bytes(SAVE_TEST_RAW_DIRENTRY, &a_entry, sizeof(a_entry));
			}

			_space(d, &sp);
			uint32_t n = 0;
			bool room = false;
			if (large) {
				n = _fill_size(d, sp.total_bytes);
				uint32_t pads = 0;
				for (uint32_t k = 0; k < SAVE_TEST_PAD_MAX && n + sp.block_bytes > DATA_ROOM; k++) {
					char pad_name[SAVE_NAME_MAX + 1];
					_pad_name(pad_name, k);
					_step(d, "WRITE", pad_name);
					_fill(SAVE_TEST_PAD_BYTES, (uint8_t)(SAVE_TEST_PAD_SEED + k));
					save_status_t pst = save_write(d, pad_name, SAVE_TEST_PAD_COMMENT, SAVE_TEST_LANGUAGE, _data,
					    SAVE_TEST_PAD_BYTES, false);
					_rec(SAVE_TEST_TAG_WRITE, (uint8_t)d, (uint8_t)pst, SAVE_TEST_FILE_PAD, SAVE_TEST_PAD_BYTES, k);
					if (_expect(d, "WRITE", pad_name, pst, SAVE_OK) != SAVE_OK) {
						break;
					}
					pads++;
					n = _fill_size(d, sp.total_bytes);
				}
				if (pads != 0) {
					_log("%s: %lu PAD FILES", _dev_name(d), (unsigned long)pads);
				}
				uint32_t c1 = 0, c2 = 0;
				save_fits(d, n, &c1);
				save_fits(d, n + 1, &c2);
				room = n != 0 && n + sp.block_bytes <= DATA_ROOM;
				_rec(SAVE_TEST_TAG_FITS, (uint8_t)d, (uint8_t)(room ? SAVE_OK : SAVE_TOO_SMALL), n, c1, c2);
				if (!room) {
					_unexpected++;
					_log("%s: THE FILL FILE (%lu BYTES) DOES NOT FIT THE BUFFER", _dev_name(d),
					    (unsigned long)n);
				}
			}

			if (room) {
				// The listing just before the write refused as no space, to compare with the one after it.
				_list(d);
				_write(d, SAVE_TEST_FILE_OVER, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_COMMENT,
				       SAVE_TEST_FILL_SEED, n + sp.block_bytes, SAVE_NO_SPACE);
				_list(d);
				const bool less_ours = _write(d, SAVE_TEST_FILE_LESS, SAVE_TEST_LESS_NAME,
				    SAVE_TEST_FILL_COMMENT, SAVE_TEST_LESS_SEED, n - sp.block_bytes, SAVE_OK) == SAVE_OK;
				_verify(d, SAVE_TEST_FILE_LESS, SAVE_TEST_LESS_NAME, SAVE_TEST_LESS_SEED,
					n - sp.block_bytes, SAVE_OK);
				if (less_ours) {
					_delete(d, SAVE_TEST_FILE_LESS, SAVE_TEST_LESS_NAME);
				}
				_write(d, SAVE_TEST_FILE_FILL, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_COMMENT,
				       SAVE_TEST_FILL_SEED, n, SAVE_OK);
				_space(d, &sp);
				if (sp.free_blocks != 0) {
					_unexpected++;
					_log("%s: %lu BLOCKS FREE AFTER THE FILL", _dev_name(d),
					    (unsigned long)sp.free_blocks);
				}
			}

			_verify(d, SAVE_TEST_FILE_A, SAVE_TEST_A_NAME, SAVE_TEST_A_SEED, SAVE_TEST_A_BYTES, SAVE_OK);
			_verify(d, SAVE_TEST_FILE_B, SAVE_TEST_B_NAME, SAVE_TEST_B_SEED, SAVE_TEST_B_BYTES, SAVE_OK);
			if (room) {
				_verify(d, SAVE_TEST_FILE_FILL, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_SEED, n, SAVE_OK);
			}

			_read(d, SAVE_TEST_FILE_A, SAVE_TEST_A_NAME, SAVE_TEST_A_SEED, true);
			_read(d, SAVE_TEST_FILE_B, SAVE_TEST_B_NAME, SAVE_TEST_B_SEED, true);
			if (room) {
				_read(d, SAVE_TEST_FILE_FILL, SAVE_TEST_FILL_NAME, SAVE_TEST_FILL_SEED, true);
			}

			if (a_ours) {
				_delete(d, SAVE_TEST_FILE_A, SAVE_TEST_A_NAME);
			}
			_list(d);
		}
		_log("%s: DONE", _dev_name(d));
		if (d == SAVE_DEVICE_INTERNAL) {
			_log("CONSOLE'S INT RAM: SAVE_B %s", _backup_ram_has_b() ? "IN IT" : "NOT IN IT");
		}
	}

	_rec(SAVE_TEST_TAG_END, NO_DEVICE, NO_STATUS, _entries, _unexpected, 0);
	_result();
	while (true) {
	}
}
