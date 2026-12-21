/**
 *    Name:         main.c
 *    Description:  The SAROO's switch to the console's own drive and an audio CD's track 1 (#902). On a console with
 *                  a SAROO it hands the CD block to the console's drive, plays track 1 of the music CD there, takes
 *                  the block back while it plays and reads a file from the SD, then does it again with a stop before
 *                  the take-back, tracing each hand-over field by field (#903); on the native (no SAROO) it checks
 *                  Janus's refusal, track 1 against the disc's own TOC and the block's off and on, traced, then
 *                  track 1 of the disc the drive holds after them (an audio CD with the native's --drive-disc,
 *                  chevoz#299). It leaves a record in VDP2 VRAM, which sdk/tests/saroo_cd.py reads, and the same words
 *                  on screen for the run sheet's photo.
 *    Version:      0.1.4
 *    Created:      20-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The paths, the steps, the waits, the file and the record are in saroo_cd_test.h.
 */

#include <janus.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "saroo_cd_test.h"

#define VERSION			"saroo_cd 0.1.4 (chevoz#299)"

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + SC_RECORD_OFFSET))

// Get Status's track over its index in a record word (saroo_cd_test.h's SC_W_P_TRACK_END).
#define TRACK_SHIFT		8

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define STEP_ROW		25
#define DONE_ROW		23
// The page is drawn again every two seconds: the words don't change once the steps are done.
#define PAGE_FIELDS		120
// The back screen: blue while the steps run, grey once the record is whole (as cd_onoff's), so a photo says which.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 8, 8, 8)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

static uint32_t _record[SC_RECORD_WORDS];
static uint32_t _file[SC_FILE_BYTES / sizeof(uint32_t)];
static cd_block_toc_t _toc;

static volatile uint32_t _fields;

// The trace (saroo_cd_test.h): HIRQ in the upper half, CR1 in the lower, once a field while _trace_on.
static volatile uint32_t _trace[SC_TRACE_FIELDS];
static volatile uint32_t _trace_n;
static volatile bool _trace_on;

static void
_vblank_in(void *work __unused)
{
	_fields++;

	if (_trace_on && (_trace_n < SC_TRACE_FIELDS)) {
		_trace[_trace_n] = ((uint32_t)MEMORY_READ(16, CD_BLOCK(SC_HIRQ)) << 16) |
		    (uint32_t)MEMORY_READ(16, CD_BLOCK(SC_CR1));
		_trace_n++;
	}
}

static void
_trace_start(void)
{
	_trace_n = 0;
	_trace_on = true;
}

static void
_trace_stop(void)
{
	_trace_on = false;
}

// The trace's marks into three record words: fields since the call, the first VBLANK-IN after it counted as 1.
static void
_marks(uint32_t w)
{
	uint32_t sig = SC_NONE;
	uint32_t pause = SC_NONE;
	uint32_t efls = SC_NONE;
	const uint32_t n = _trace_n;

	for (uint32_t i = 0; i < n; i++) {
		const uint32_t hirq = _trace[i] >> 16;
		const uint32_t cr1 = _trace[i] & 0xFFFFUL;

		if (sig == SC_NONE) {
			if (cr1 == SC_SIGNATURE_CR1) {
				sig = i + 1;
			}
		} else if ((pause == SC_NONE) && (cr1 != SC_HELD_READ)) {
			const uint32_t code = (cr1 >> 8) & SC_STATUS_CODE_MASK;

			if ((code == SC_STATUS_PAUSE) || (code == SC_STATUS_STANDBY)) {
				pause = i + 1;
			}
		}

		if ((i > 0) && ((hirq & SC_HIRQ_EFLS) != 0) && (((_trace[i - 1] >> 16) & SC_HIRQ_EFLS) == 0)) {
			efls = i + 1;
		}
	}

	_record[w + SC_M_SIG] = sig;
	_record[w + SC_M_PAUSE] = pause;
	_record[w + SC_M_EFLS] = efls;
}

static void
_field_next(void)
{
	const uint32_t now = _fields;

	while (_fields == now) {
	}
}

static void
_fields_wait(uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		_field_next();
	}
}

static void
_record_copy(void)
{
	for (uint32_t w = 0; w < SC_RECORD_WORDS; w++) {
		RECORD[w] = _record[w];
	}
}

static void _page(void);

// What has been measured goes to VRAM and to the page before every step, so a step that never returns still leaves
// the ones before it in the dump and on screen, and the screen says which step it is: the console run that stopped
// at B showed only the step (saroo_cd 0.1.0, #903).
static void
_step(const char *what)
{
	_record_copy();
	_page();
	dbgio_printf(AT(STEP_ROW, 1) "step %-34s", what);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t
_ret(int ret)
{
	return (uint32_t)(int32_t)ret;
}

// ------------------------------------------------------------------ the file, the status, the waits

static void
_file_read(uint32_t w)
{
	FILE * const f = fopen(SAROO_CD_FILE_NAME, "rb");

	if (f == NULL) {
		return;
	}

	const size_t bytes = fread(_file, 1, SC_FILE_BYTES, f);

	fclose(f);

	uint32_t bad = 0;

	// A word fread() didn't reach counts as bad: the buffer still holds the last read's.
	for (uint32_t i = 0; i < SC_FILE_BYTES / sizeof(uint32_t); i++) {
		if (((i * sizeof(uint32_t)) >= bytes) || (_file[i] != (uint32_t)(i * SC_FILE_MUL + SC_FILE_ADD))) {
			bad++;
		}
	}

	_record[w + SC_F_BYTES] = (uint32_t)bytes;
	_record[w + SC_F_BAD] = bad;
	_record[w + SC_F_FIRST] = _file[0];
}

static uint32_t
_status_word(cd_block_status_t *status)
{
	if (cd_block_cmd_status_get(status) != 0) {
		return SC_NONE;
	}

	return ((uint32_t)status->cd_status << SC_STATUS_SHIFT) | (status->fad & SC_FAD_MASK);
}

static bool
_status_playing(uint32_t word)
{
	return (word != SC_NONE) && (((word >> SC_STATUS_SHIFT) & SC_STATUS_CODE_MASK) == SC_STATUS_PLAY);
}

// Get Status once a field for at most limit fields: the fields until it first reads PLAY (SC_TIMEOUT if it never
// does) and its word then. With until_play the wait ends there; without it, it runs all limit fields.
static void
_play_watch(uint32_t limit, bool until_play, uint32_t *play_fields, uint32_t *status_first)
{
	*play_fields = SC_TIMEOUT;
	*status_first = SC_NONE;

	for (uint32_t field = 0; field < limit; field++) {
		cd_block_status_t status;
		const uint32_t word = _status_word(&status);

		if ((*play_fields == SC_TIMEOUT) && _status_playing(word)) {
			*play_fields = field;
			*status_first = word;

			if (until_play) {
				return;
			}
		}

		_field_next();
	}
}

static void
_toc_record(uint32_t w)
{
	const int ret = cd_block_toc_get(&_toc);

	// T's order (saroo_cd_test.h): SC_W_T_RET to SC_W_T_LEADOUT, and D's SC_TOC_WORDS from SC_W_D_T.
	_record[w + (SC_W_T_RET - SC_W_T_RET)] = _ret(ret);

	if (ret == 0) {
		_record[w + (SC_W_T_TRACK1 - SC_W_T_RET)] = _toc.entries[0];
		_record[w + (SC_W_T_TRACK2 - SC_W_T_RET)] = _toc.entries[1];
		_record[w + (SC_W_T_FIRST - SC_W_T_RET)] = _toc.entries[SC_TOC_FIRST];
		_record[w + (SC_W_T_LAST - SC_W_T_RET)] = _toc.entries[SC_TOC_LAST];
		_record[w + (SC_W_T_LEADOUT - SC_W_T_RET)] = _toc.entries[SC_TOC_LEADOUT];
	}
}

// Both CD channels at the loudest level, each on its own side, as P plays (saroo_cd_test.h).
static void
_cdda_level_up(void)
{
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_LEFT);
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_RIGHT);
}

// ------------------------------------------------------------------ the console path

static void
_console_play(void)
{
	_cdda_level_up();

	_step("P: cdda_play(1, 1, 0)");

	const int ret = cd_block_cdda_play(1, 1, 0);

	_record[SC_W_P_RET] = _ret(ret);

	if (ret != 0) {
		return;
	}

	_step("P: playing track 1");
	_play_watch(SC_PLAY_FIELDS, false, &_record[SC_W_P_PLAY_FIELDS], &_record[SC_W_P_STATUS_FIRST]);

	cd_block_status_t status;
	const uint32_t word = _status_word(&status);

	_record[SC_W_P_STATUS_END] = word;

	if (word != SC_NONE) {
		_record[SC_W_P_TRACK_END] = ((uint32_t)status.track_number << TRACK_SHIFT) |
		    (uint32_t)status.index_number;
	}
}

// The watch (saroo_cd_test.h): after a hand-over that timed out, the fields until the drive is neither busy, seeking
// nor retrying, and Get Status then.
static void
_watch(uint32_t w_fields, uint32_t w_status)
{
	cd_block_status_t status;

	_record[w_fields] = SC_TIMEOUT;

	for (uint32_t field = 1; field <= SC_WATCH_FIELDS; field++) {
		_field_next();

		const uint32_t word = _status_word(&status);

		_record[w_status] = word;

		if (word == SC_NONE) {
			continue;
		}

		const uint32_t code = (word >> SC_STATUS_SHIFT) & SC_STATUS_CODE_MASK;

		if ((code != SC_STATUS_BUSY) && (code != SC_STATUS_SEEK) && (code != SC_STATUS_RETRY)) {
			_record[w_fields] = field;

			return;
		}
	}
}

// saroo_cd_block_console(), traced: its return, the fields it took, the control register and Get Status after, the
// trace's marks, and the watch when it timed out.
static int
_console_on(uint32_t w_ret, uint32_t w_fields, uint32_t w_ctrl, uint32_t w_status, uint32_t w_marks,
    uint32_t w_watch_fields, uint32_t w_watch_status)
{
	cd_block_status_t status;
	const uint32_t start = _fields;

	_trace_start();

	const int ret = saroo_cd_block_console();

	_trace_stop();
	_record[w_ret] = _ret(ret);
	_record[w_fields] = _fields - start;
	_record[w_ctrl] = MEMORY_READ(16, SAROO_CTRL_ADDR);
	_record[w_status] = _status_word(&status);
	_marks(w_marks);

	if (ret == CD_BLOCK_ERROR_TIMEOUT) {
		_watch(w_watch_fields, w_watch_status);
	}

	return ret;
}

// saroo_cd_block_saroo(): its return, the fields it took, the control register and HIRQ after.
static void
_saroo_back(uint32_t w_ret, uint32_t w_fields, uint32_t w_ctrl, uint32_t w_hirq)
{
	const uint32_t start = _fields;

	_record[w_ret] = _ret(saroo_cd_block_saroo());
	_record[w_fields] = _fields - start;
	_record[w_ctrl] = MEMORY_READ(16, SAROO_CTRL_ADDR);
	_record[w_hirq] = MEMORY_READ(16, CD_BLOCK(SC_HIRQ));
}

static void
_path_console(void)
{
	cd_block_status_t status;

	_record[SC_W_PATH] = SC_PATH_SAROO;
	_record[SC_W_CTRL_START] = MEMORY_READ(16, SAROO_CTRL_ADDR);

	_step("F0: the file, from the SD");
	_file_read(SC_W_F0);

	_step("P0: cdda_play(1, 1, 0), own disc");
	_record[SC_W_P0_RET] = _ret(cd_block_cdda_play(1, 1, 0));

	_step("C: saroo_cd_block_console()");

	// No disc in the console's drive, or the lid open: nothing to read or play, and the block still goes back.
	if (_console_on(SC_W_C_RET, SC_W_C_FIELDS, SC_W_C_CTRL, SC_W_C_STATUS, SC_W_C_MARKS, SC_W_C_WATCH_FIELDS,
	    SC_W_C_WATCH_STATUS) == 0) {
		_step("T: the music CD's TOC");
		_toc_record(SC_W_T_RET);

		_console_play();
	}

	// No stop: the drive still plays when CDOFF holds its block (#903).
	_step("B: saroo_cd_block_saroo(), playing");
	_saroo_back(SC_W_B_RET, SC_W_B_FIELDS, SC_W_B_CTRL, SC_W_B_HIRQ);

	_step("L: listen: does the drive spin?");
	_fields_wait(SC_LISTEN_FIELDS);

	_step("F1: the file, from the SD again");
	_file_read(SC_W_F1);

	_step("C2: saroo_cd_block_console() again");

	if (_console_on(SC_W_C2_RET, SC_W_C2_FIELDS, SC_W_C2_CTRL, SC_W_C2_STATUS, SC_W_C2_MARKS, SC_W_C2_WATCH_FIELDS,
	    SC_W_C2_WATCH_STATUS) == 0) {
		_step("S: cdda_stop()");
		_record[SC_W_S_RET] = _ret(cd_block_cdda_stop());
		_fields_wait(SC_STOP_FIELDS);
		_record[SC_W_S_STATUS] = _status_word(&status);
	}

	_step("B2: saroo_cd_block_saroo()");
	_saroo_back(SC_W_B2_RET, SC_W_B2_FIELDS, SC_W_B2_CTRL, SC_W_B2_HIRQ);

	_step("F2: the file, from the SD a third time");
	_file_read(SC_W_F2);
}

// ------------------------------------------------------------------ the native path

static void
_path_native(void)
{
	cd_block_status_t status;

	_record[SC_W_PATH] = SC_PATH_NATIVE;

	_step("N: the switch, refused");
	_record[SC_W_N_CONSOLE_RET] = _ret(saroo_cd_block_console());
	_record[SC_W_N_SAROO_RET] = _ret(saroo_cd_block_saroo());

	_step("F0: the file");
	_file_read(SC_W_F0);

	_step("T: the disc's TOC");
	_toc_record(SC_W_T_RET);

	_step("A: cdda_play's track 1");
	_record[SC_W_A_PLAY0_RET] = _ret(cd_block_cdda_play(0, 1, 0));
	_record[SC_W_A_PLAY1_RET] = _ret(cd_block_cdda_play(1, 1, 0));

	const int play2 = cd_block_cdda_play(2, 2, 0);

	_record[SC_W_A_PLAY2_RET] = _ret(play2);

	if (play2 == 0) {
		uint32_t first;

		_play_watch(SC_PLAY_WAIT_FIELDS, true, &_record[SC_W_A_PLAY2_FIELDS], &first);
	}

	_record[SC_W_A_STOP_RET] = _ret(cd_block_cdda_stop());

	_step("O: cd_block_off()");
	cd_block_off();
	_record[SC_W_O_SNAP + 0] = MEMORY_READ(16, CD_BLOCK(SC_CR1));
	_record[SC_W_O_SNAP + 1] = MEMORY_READ(16, CD_BLOCK(SC_CR2));
	_record[SC_W_O_SNAP + 2] = MEMORY_READ(16, CD_BLOCK(SC_CR3));
	_record[SC_W_O_SNAP + 3] = MEMORY_READ(16, CD_BLOCK(SC_CR4));
	_record[SC_W_O_SNAP + 4] = MEMORY_READ(16, CD_BLOCK(SC_HIRQ));

	_step("E: cd_block_on()");

	const uint32_t e_start = _fields;

	_trace_start();
	_record[SC_W_E_RET] = _ret(cd_block_on());
	_trace_stop();
	_record[SC_W_E_FIELDS] = _fields - e_start;
	_record[SC_W_E_STATUS] = _status_word(&status);
	_marks(SC_W_E_MARKS);

	_step("E: cd_block_on(), the block up");

	const uint32_t e2_start = _fields;

	_record[SC_W_E2_RET] = _ret(cd_block_on());
	_record[SC_W_E2_FIELDS] = _fields - e2_start;

	_step("F1: the file again");
	_file_read(SC_W_F1);

	// D (chevoz#299): the disc the drive holds now. The native's --drive-disc put an audio CD there at cd_block_off();
	// without it this disc is still there, and its track 1 is refused as in A.
	_step("D: the drive's disc, track 1");
	_toc_record(SC_W_D_T);
	_cdda_level_up();

	const int play = cd_block_cdda_play(1, 1, 0);

	_record[SC_W_D_PLAY_RET] = _ret(play);

	if (play == 0) {
		uint32_t first;

		_play_watch(SC_D_PLAY_FIELDS, false, &_record[SC_W_D_PLAY_FIELDS], &first);
	}

	_record[SC_W_D_STOP_RET] = _ret(cd_block_cdda_stop());
}

// ------------------------------------------------------------------ the page

static void
_page_file(uint32_t row, const char *name, uint32_t w)
{
	/* 40 columns: the bytes, the words that differ, the first word. */
	dbgio_printf("\x1b[%lu;1H %s %08lX bad %08lX %08lX", (unsigned long)row, name,
	    (unsigned long)_record[w + SC_F_BYTES], (unsigned long)_record[w + SC_F_BAD],
	    (unsigned long)_record[w + SC_F_FIRST]);
}

static void
_page_toc(uint32_t row)
{
	dbgio_printf("\x1b[%lu;1H T  %08lX t1 %08lX t2 %08lX", (unsigned long)row,
	    (unsigned long)_record[SC_W_T_RET], (unsigned long)_record[SC_W_T_TRACK1],
	    (unsigned long)_record[SC_W_T_TRACK2]);
	dbgio_printf("\x1b[%lu;1H    first %08lX last %08lX", (unsigned long)(row + 1),
	    (unsigned long)_record[SC_W_T_FIRST], (unsigned long)_record[SC_W_T_LAST]);
	dbgio_printf("\x1b[%lu;1H    lead-out %08lX", (unsigned long)(row + 2),
	    (unsigned long)_record[SC_W_T_LEADOUT]);
}

static void
_page_marks(uint32_t row, uint32_t w)
{
	// Fields as signed decimals: a mark never seen (SC_NONE) reads -1.
	dbgio_printf("\x1b[%lu;1H    sig %ld pause %ld efls %ld", (unsigned long)row,
	    (long)(int32_t)_record[w + SC_M_SIG], (long)(int32_t)_record[w + SC_M_PAUSE],
	    (long)(int32_t)_record[w + SC_M_EFLS]);
}

static void
_page_on(uint32_t row, const char *name, uint32_t w_ret, uint32_t w_fields, uint32_t w_ctrl, uint32_t w_status,
    uint32_t w_marks, uint32_t w_watch_fields, uint32_t w_watch_status)
{
	dbgio_printf("\x1b[%lu;1H %-2s %08lX %lu f ctrl %04lX", (unsigned long)row, name,
	    (unsigned long)_record[w_ret], (unsigned long)_record[w_fields], (unsigned long)_record[w_ctrl]);
	// The watch's fields as a signed decimal: -1 not run, -2 the drive never settled in it.
	dbgio_printf("\x1b[%lu;1H    status %08lX w %ld %08lX", (unsigned long)(row + 1),
	    (unsigned long)_record[w_status], (long)(int32_t)_record[w_watch_fields],
	    (unsigned long)_record[w_watch_status]);
	_page_marks(row + 2, w_marks);
}

static void
_page_back(uint32_t row, const char *name, uint32_t w_ret, uint32_t w_fields, uint32_t w_ctrl, uint32_t w_hirq)
{
	dbgio_printf("\x1b[%lu;1H %-2s %08lX %lu f ctrl %04lX h %04lX", (unsigned long)row, name,
	    (unsigned long)_record[w_ret], (unsigned long)_record[w_fields], (unsigned long)_record[w_ctrl],
	    (unsigned long)_record[w_hirq]);
}

// Every record word in hex, as saroo_cd.py prints them: the photo is read against #902's run sheet.
static void
_page(void)
{
	dbgio_puts("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) " ID %04lX detect %lu path %lu", (unsigned long)_record[SC_W_ID],
	    (unsigned long)_record[SC_W_DETECT], (unsigned long)_record[SC_W_PATH]);

	if (_record[SC_W_PATH] == SC_PATH_SAROO) {
		dbgio_printf(AT(3, 1) " ctrl %04lX P0 %08lX", (unsigned long)_record[SC_W_CTRL_START],
		    (unsigned long)_record[SC_W_P0_RET]);
		_page_file(4, "F0", SC_W_F0);
		_page_on(5, "C", SC_W_C_RET, SC_W_C_FIELDS, SC_W_C_CTRL, SC_W_C_STATUS, SC_W_C_MARKS, SC_W_C_WATCH_FIELDS,
		    SC_W_C_WATCH_STATUS);
		_page_toc(8);
		dbgio_printf(AT(11, 1) " P  %08lX play %08lX", (unsigned long)_record[SC_W_P_RET],
		    (unsigned long)_record[SC_W_P_PLAY_FIELDS]);
		dbgio_printf(AT(12, 1) "    first %08lX end %08lX", (unsigned long)_record[SC_W_P_STATUS_FIRST],
		    (unsigned long)_record[SC_W_P_STATUS_END]);
		dbgio_printf(AT(13, 1) "    track %08lX", (unsigned long)_record[SC_W_P_TRACK_END]);
		_page_back(14, "B", SC_W_B_RET, SC_W_B_FIELDS, SC_W_B_CTRL, SC_W_B_HIRQ);
		_page_file(15, "F1", SC_W_F1);
		_page_on(16, "C2", SC_W_C2_RET, SC_W_C2_FIELDS, SC_W_C2_CTRL, SC_W_C2_STATUS, SC_W_C2_MARKS,
		    SC_W_C2_WATCH_FIELDS, SC_W_C2_WATCH_STATUS);
		dbgio_printf(AT(19, 1) " S  %08lX status %08lX", (unsigned long)_record[SC_W_S_RET],
		    (unsigned long)_record[SC_W_S_STATUS]);
		_page_back(20, "B2", SC_W_B2_RET, SC_W_B2_FIELDS, SC_W_B2_CTRL, SC_W_B2_HIRQ);
		_page_file(21, "F2", SC_W_F2);
	} else {
		dbgio_printf(AT(3, 1) " N  %08lX %08lX", (unsigned long)_record[SC_W_N_CONSOLE_RET],
		    (unsigned long)_record[SC_W_N_SAROO_RET]);
		_page_file(4, "F0", SC_W_F0);
		_page_toc(5);
		dbgio_printf(AT(8, 1) " A  %08lX %08lX %08lX", (unsigned long)_record[SC_W_A_PLAY0_RET],
		    (unsigned long)_record[SC_W_A_PLAY1_RET], (unsigned long)_record[SC_W_A_PLAY2_RET]);
		dbgio_printf(AT(9, 1) "    play %08lX stop %08lX", (unsigned long)_record[SC_W_A_PLAY2_FIELDS],
		    (unsigned long)_record[SC_W_A_STOP_RET]);
		dbgio_printf(AT(10, 1) " O  %04lX %04lX %04lX %04lX %04lX", (unsigned long)_record[SC_W_O_SNAP + 0],
		    (unsigned long)_record[SC_W_O_SNAP + 1], (unsigned long)_record[SC_W_O_SNAP + 2],
		    (unsigned long)_record[SC_W_O_SNAP + 3], (unsigned long)_record[SC_W_O_SNAP + 4]);
		dbgio_printf(AT(11, 1) " E  %08lX %lu f status %08lX", (unsigned long)_record[SC_W_E_RET],
		    (unsigned long)_record[SC_W_E_FIELDS], (unsigned long)_record[SC_W_E_STATUS]);
		_page_marks(12, SC_W_E_MARKS);
		dbgio_printf(AT(13, 1) " E2 %08lX %lu f", (unsigned long)_record[SC_W_E2_RET],
		    (unsigned long)_record[SC_W_E2_FIELDS]);
		_page_file(14, "F1", SC_W_F1);
		dbgio_printf(AT(15, 1) " D  toc %08lX track 1 %08lX", (unsigned long)_record[SC_W_D_T],
		    (unsigned long)_record[SC_W_D_T + (SC_W_T_TRACK1 - SC_W_T_RET)]);
		dbgio_printf(AT(16, 1) "    play %08lX %08lX stop %08lX", (unsigned long)_record[SC_W_D_PLAY_RET],
		    (unsigned long)_record[SC_W_D_PLAY_FIELDS], (unsigned long)_record[SC_W_D_STOP_RET]);
	}

	dbgio_printf("\x1b[%lu;1H done %08lX", (unsigned long)DONE_ROW, (unsigned long)_record[SC_W_DONE]);
}

// ------------------------------------------------------------------ main

int
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	for (uint32_t w = 0; w < SC_RECORD_WORDS; w++) {
		_record[w] = SC_NONE;
	}

	_record[SC_W_ID] = MEMORY_READ(16, SAROO_ID_ADDR);

	const bool saroo = saroo_detect();

	_record[SC_W_DETECT] = saroo ? 1 : 0;

	if (saroo) {
		_path_console();
	} else {
		_path_native();
	}

	_record[SC_W_DONE] = SC_DONE;
	_record_copy();
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		_fields_wait(PAGE_FIELDS);
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();

	vdp_sync_vblank_in_set(_vblank_in, NULL);

	scsp_sound_init();
}
