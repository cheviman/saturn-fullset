/**
 *    Name:         main.c
 *    Description:  #833's probe: a Play from a pause, polled as a file loader polls it (Virtua Cop's boot, by its bus
 *                  traffic on the native), Get Sector Number at each SCDQ the block raises, until the play's sectors
 *                  are in, with Get CD Status between them as the loader sent it. Each poll keeps when it came, the
 *                  status byte, the count and whether SCDQ came before it; each change of Get CD Status's status or
 *                  FAD is kept with when it came.
 *                  Every wait has a limit. It writes what it read to VDP2 VRAM, which sdk/tests/cd_seek.py reads.
 *                  Started from SAROO's SD it first hands the CD block to the console's own drive.
 *    Version:      0.3.0
 *    Created:      16-12-2026
 *    Modified:     22-12-2026 (0.3.0: the hand-over; 0.2.0 only read SAROO's control register, so from the SD it would
 *                  have timed SAROO's block and not the console's)
 *    Author:       Sebastian Toyos
 *
 *    The cases and the record are in cd_seek_test.h, what the probes share in ../cd_probe. The disc judges nothing:
 *    what the console's own block delivers is #833's question, CTL is the control.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../cd_probe/cd_probe.h"
#include "cd_seek_test.h"

#define VERSION			"cd_seek 0.3.0 (#833)"

#define REG16(off)		CD_PROBE_REG16(off)

// SCDQ, the Q subcode decoded (the CD block's HIRQ bit 10, as the native's CD_HIRQ_SCDQ).
#define HIRQ_SCDQ		0x0400UL

#define WORD_SHIFT		16	// the FAD and the count, 16 bits a word
#define WORD_MASK		0xFFFFUL

// cd_replay's RP_TIMELINE_FIELDS: its FAR polled once a field.
#define CTL_POLL_FIELDS		1

#define CASE_FIRST_ROW		4
#define EVENTS_PER_ROW		4
#define EVENT_COLUMNS		10	// "ttt SSCC*" and a space
#define BYTE_MASK		0xFFUL
#define CHANGES_PER_ROW		2
#define CHANGE_COLUMNS		14	// "ttt SS FFFFFF" and a space
// Each page is shown PAGE_TURNS of cp_finish's redraws (30 fields each): 8 s, a photo of each at any time.
#define PAGE_TURNS		16
#define PAGES			2
#define CASE_ROWS			(1 + SK_EVENTS / EVENTS_PER_ROW)
// FRT ticks (phi/32) a ms: 26.85 MHz / 32, the NTSC console's (cd_wait's sector period, 5,595 ticks for 6.67 ms).
#define TICKS_PER_MS		839
#define MS_TEXT			999	// the ms as 3 digits, 999 at most

_Static_assert(SK_W_CASE == CP_W_PROBE, "the cases start where cd_probe.h leaves the probe's words");
_Static_assert(SK_C_EVENT - SK_C_PLAY >= CP_CMD_WORDS, "the Play's slot is a command slot");
_Static_assert(SK_RECORD_WORDS <= CP_RECORD_WORDS_MAX, "the record is longer than its room");
_Static_assert(CASE_FIRST_ROW + SK_CASES * CASE_ROWS <= CD_PROBE_STEP_ROW, "the events fit above the step row");
_Static_assert(CASE_FIRST_ROW + (SK_CASES - 1) * (1 + SK_CHANGES / CHANGES_PER_ROW) <= CD_PROBE_STEP_ROW,
    "the changes fit above the step row");

static uint32_t _record[SK_RECORD_WORDS];

// Aligned: the DTR is read 16 bits at a time.
static _Alignas(4) uint8_t _sector[CP_SECTOR_BYTES];

static const char * const _case_names[SK_CASES] = {
	"CTL", "B265", "F2813"
};

// ------------------------------------------------------------------ the record

static void
_case_init(uint32_t *c)
{
	for (uint32_t w = 0; w < SK_CASE_WORDS; w++) {
		c[w] = 0;
	}
	c[SK_C_PLAY + CP_C_FIELDS] = CP_NOT_WAITED;
	c[SK_C_PAUSE_SCDQ] = CP_NOT_WAITED;
}

// ------------------------------------------------------------------ the commands

// A command sent again while the block answers WAIT, at most SK_RETRY_MAX times; true when it was answered and carried
// out. Each WAIT is counted in the case.
static bool
_command_done(uint32_t *c, uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	for (uint32_t n = 0; n <= SK_RETRY_MAX; n++) {
		cp_command(slot, cr1, cr2, cr3, cr4);
		if (slot[CP_C_FIELDS] == CP_TIMEOUT) {
			c[SK_C_TIMEOUTS]++;
			return false;
		}
		if (cp_status(slot) == CP_STATUS_REJECT) {
			return false;
		}
		if ((cp_status(slot) & CP_STATUS_WAIT) == 0) {
			return true;
		}
		c[SK_C_WAITS]++;
	}
	return false;
}

// One sector by Get Then Delete Sector Data (cd_replay's pass R): DRDY cleared, the command, DRDY, the words, End Data
// Transfer, DRDY cleared.
static bool
_take_delete(uint32_t *c)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_hirq_clear(CP_HIRQ_DRDY);
	if (!_command_done(c, slot, CP_CMD_GET_DELETE_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT, 1) ||
	    (cp_hirq_wait(CP_HIRQ_DRDY, CP_DRDY_WAIT_FIELDS) == CP_TIMEOUT)) {
		return false;
	}
	cp_sector_read(_sector);
	(void)_command_done(c, slot, CP_CMD_END_TRANSFER, 0, 0, 0);
	cp_hirq_clear(CP_HIRQ_DRDY);
	return true;
}

// The loader's filter commands before its Play (the bus traffic, #833), then Set CD Device Connection 0.
static void
_filters(uint32_t *c, uint32_t fad, uint32_t count)
{
	uint32_t slot[CP_CMD_WORDS];

	(void)_command_done(c, slot, SK_FILTER_MODE_1, 0, 0, 0);
	(void)_command_done(c, slot, SK_FILTER_SUBHEADER_ZERO, 0, 0, 0);
	(void)_command_done(c, slot, SK_FILTER_CONNECTION, SK_FILTER_CONNECTION_CR2, 0, 0);
	(void)_command_done(c, slot, SK_FILTER_MODE_41, 0, 0, 0);
	(void)_command_done(c, slot, SK_FILTER_SUBHEADER_ALL, SK_FILTER_SUBHEADER_ALL_CR2, 0,
	    SK_FILTER_SUBHEADER_ALL_CR4);
	// Set Filter Range: the play's FAD and count, filter 0 in CR3's upper byte.
	(void)_command_done(c, slot, (uint16_t)(SK_FILTER_RANGE | (fad >> WORD_SHIFT)), (uint16_t)(fad & WORD_MASK),
	    (uint16_t)(count >> WORD_SHIFT), (uint16_t)(count & WORD_MASK));
	(void)_command_done(c, slot, CP_CMD_GET_SECTOR_NUMBER, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	(void)_command_done(c, slot, SK_FILTER_CONNECTION, SK_FILTER_CONNECTION_CR2, 0, 0);
	cp_connect();
}

// One poll: Get Sector Number, its FRT ticks from the Play and the flags above, then the status byte and the count.
// The count, CP_TIMEOUT when the poll didn't come back.
static uint32_t
_event(uint32_t *c, uint32_t n, uint32_t ticks, uint32_t flags)
{
	uint32_t slot[CP_CMD_WORDS];
	uint32_t * const e = &c[SK_C_EVENT + n * SK_E_WORDS];

	cp_command(slot, CP_CMD_GET_SECTOR_NUMBER, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	if (!cp_answered(slot)) {
		e[0] = CP_TIMEOUT;
		e[1] = CP_TIMEOUT;
		c[SK_C_EVENTS] = n + 1;
		return CP_TIMEOUT;
	}

	e[0] = (flags << SK_E_FLAGS_SHIFT) | (ticks & SK_E_TICKS_MASK);
	e[1] = (cp_status(slot) << SK_E_STATUS_SHIFT) | (slot[CP_C_CR + 3] & SK_E_COUNT_MASK);
	c[SK_C_EVENTS] = n + 1;
	return slot[CP_C_CR + 3];
}

// The flags a poll carries: SK_E_SCDQ when SCDQ came since the one before, SK_E_CSCT when CSCT did; both cleared.
static uint32_t
_flags(void)
{
	const uint16_t h = REG16(CP_HIRQ);
	uint32_t flags = 0;

	if (h & HIRQ_SCDQ) {
		flags |= SK_E_SCDQ;
	}
	if (h & CP_HIRQ_CSCT) {
		flags |= SK_E_CSCT;
	}
	cp_hirq_clear(HIRQ_SCDQ | CP_HIRQ_CSCT);
	return flags;
}

// The loader's pause, until clock has counted fields: the SCDQs that come in it are counted, each cleared when seen.
// Reading HIRQ and clearing its bit is all it does, so the drive's pause is the loader's.
static void
_pause(uint32_t *c, cp_field_clock_t *clock, uint32_t fields)
{
	c[SK_C_PAUSE_SCDQ] = 0;
	while (clock->fields < fields) {
		if (REG16(CP_HIRQ) & HIRQ_SCDQ) {
			c[SK_C_PAUSE_SCDQ]++;
			cp_hirq_clear(HIRQ_SCDQ);
		}
		cp_field_clock_poll(clock);
	}
}

// One Get CD Status: its status byte and FAD kept when either differs from the change kept before it.
static void
_track(uint32_t *c, cp_ticks_t *ticks)
{
	uint32_t slot[CP_CMD_WORDS];
	const uint32_t n = c[SK_C_CHANGES];

	cp_command(slot, CP_CMD_GET_STATUS, 0, 0, 0);
	if (!cp_answered(slot) || (n >= SK_CHANGES)) {
		return;
	}

	const uint32_t st = cp_status(slot);
	const uint32_t fad = ((slot[CP_C_CR + 2] & BYTE_MASK) << WORD_SHIFT) | (slot[CP_C_CR + 3] & WORD_MASK);
	const uint32_t * const last = &c[SK_C_CHANGE + (n - 1) * SK_G_WORDS];

	if ((n > 0) && ((last[0] >> SK_E_FLAGS_SHIFT) == st) && (last[1] == fad)) {
		return;
	}
	c[SK_C_CHANGE + n * SK_G_WORDS] = (st << SK_E_FLAGS_SHIFT) | (cp_ticks_poll(ticks) & SK_E_TICKS_MASK);
	c[SK_C_CHANGE + n * SK_G_WORDS + 1] = fad;
	c[SK_C_CHANGES] = n + 1;
}

// ------------------------------------------------------------------ the cases

// CTL: cd_replay's FAR, the same commands at the same pace, its polls kept one a field.
static void
_case_ctl(uint32_t *c, uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];
	cp_ticks_t ticks;

	cp_step("CTL away", 0);
	cp_connect();
	cp_play(slot, fad + SK_CTL_BACK, SK_CTL_AWAY_COUNT);
	if (cp_hirq_wait(CP_HIRQ_PEND, SK_PEND_WAIT_FIELDS) == CP_TIMEOUT) {
		c[SK_C_TIMEOUTS]++;
	}
	cp_between();
	cp_step("CTL play", 0);
	cp_connect();
	cp_hirq_clear(HIRQ_SCDQ | CP_HIRQ_CSCT);
	cp_play(&c[SK_C_PLAY], fad, SK_CTL_COUNT);
	cp_ticks_start(&ticks);
	for (uint32_t n = 0; n < SK_CTL_POLLS; n++) {
		if (n > 0) {
			cp_fields_wait(CTL_POLL_FIELDS);
		}
		_event(c, n, cp_ticks_poll(&ticks), _flags());
	}
}

// The loader's polls after its Play: three at once, then one each time SCDQ comes, at most SK_SCDQ_WAIT_FIELDS fields
// of waiting, Get CD Status over and over in between (each turn polls the FRT too, so a long wait doesn't wrap
// unseen); the polls end when every one of the play's sectors is in, one didn't come back, or SK_EVENTS are kept.
static void
_loader_polls(uint32_t *c, cp_ticks_t *ticks, uint32_t count)
{
	cp_field_clock_t clock;

	_track(c, ticks);
	for (uint32_t n = 0; (n < SK_QUICK_POLLS) && (n < SK_EVENTS); n++) {
		_event(c, n, cp_ticks_poll(ticks), _flags());
		_track(c, ticks);
	}
	for (;;) {
		const uint32_t n = c[SK_C_EVENTS];

		if (n >= SK_EVENTS) {
			return;
		}
		cp_field_clock_start(&clock);
		while ((REG16(CP_HIRQ) & HIRQ_SCDQ) == 0) {
			_track(c, ticks);
			cp_field_clock_poll(&clock);
			if (clock.fields >= SK_SCDQ_WAIT_FIELDS) {
				break;
			}
		}
		const uint32_t held = _event(c, n, cp_ticks_poll(ticks), _flags());

		if (held == CP_TIMEOUT) {
			return;
		}
		if (held >= count) {
			return;
		}
	}
}

// B265: a loader's Play 265 sectors back from where its last play ended, its sectors taken as they come until the
// play's end, then the loader's pause and its Play back to the start of that play.
static void
_case_b265(uint32_t *c)
{
	uint32_t slot[CP_CMD_WORDS];
	cp_field_clock_t clock;
	cp_ticks_t ticks;

	cp_step("B265 away", 0);
	cp_connect();
	cp_play(slot, SK_B265_AWAY_FAD, SK_B265_AWAY_COUNT);
	cp_field_clock_start(&clock);
	for (;;) {
		const uint32_t held = cp_sectors_held();

		if ((held != CP_TIMEOUT) && (held > 0) && !_take_delete(c)) {
			return;
		}
		if (REG16(CP_HIRQ) & CP_HIRQ_PEND) {
			break;
		}
		cp_field_clock_poll(&clock);
		if (clock.fields >= SK_PEND_WAIT_FIELDS) {
			c[SK_C_TIMEOUTS]++;
			break;
		}
	}
	// The ones still held, the play's end.
	for (uint32_t held = cp_sectors_held(); (held != CP_TIMEOUT) && (held > 0); held = cp_sectors_held()) {
		if (!_take_delete(c)) {
			return;
		}
	}

	// The loader's pause: the filter dropped, every partition and filter reset, then its filter commands.
	cp_field_clock_start(&clock);
	(void)_command_done(c, slot, CP_CMD_SET_CONNECTION, 0, SK_DISCONNECT_CR3, 0);
	(void)_command_done(c, slot, CP_CMD_RESET_SELECTOR, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	(void)_command_done(c, slot, CP_CMD_RESET_SELECTOR, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	_pause(c, &clock, SK_B265_PAUSE_FIELDS);
	cp_step("B265 play", 0);
	_filters(c, SK_B265_FAD, SK_B265_COUNT);
	cp_fields_wait(SK_LOADER_GAP_FIELDS);
	cp_hirq_clear(HIRQ_SCDQ | CP_HIRQ_CSCT);
	cp_play(&c[SK_C_PLAY], SK_B265_FAD, SK_B265_COUNT);
	cp_ticks_start(&ticks);
	_loader_polls(c, &ticks, SK_B265_COUNT);
}

// F2813: a loader's Play 2813 sectors ahead after a one-sector read paused by Seek FFFFFFH.
static void
_case_f2813(uint32_t *c)
{
	uint32_t slot[CP_CMD_WORDS];
	cp_field_clock_t clock;
	cp_ticks_t ticks;

	cp_step("F2813 read", 0);
	cp_connect();
	cp_play(slot, SK_F2813_READ_FAD, 1);
	cp_field_clock_start(&clock);
	for (;;) {
		const uint32_t held = cp_sectors_held();

		if ((held != CP_TIMEOUT) && (held > 0)) {
			if (!_take_delete(c)) {
				return;
			}
			break;
		}
		cp_field_clock_poll(&clock);
		if (clock.fields >= CP_SECTOR_WAIT_FIELDS) {
			c[SK_C_TIMEOUTS]++;
			break;
		}
	}

	// Seek FFFFFFH: the pickup pauses where it is, the partitions and filters reset around it.
	(void)_command_done(c, slot, CP_CMD_RESET_SELECTOR, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	(void)_command_done(c, slot, SK_SEEK_PAUSE_CR1, SK_SEEK_PAUSE_CR2, 0, 0);
	(void)_command_done(c, slot, CP_CMD_RESET_SELECTOR, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	cp_field_clock_start(&clock);
	_pause(c, &clock, SK_F2813_PAUSE_FIELDS);
	cp_step("F2813 play", 0);
	_filters(c, SK_F2813_FAD, SK_F2813_COUNT);
	cp_fields_wait(SK_LOADER_GAP_FIELDS);
	cp_hirq_clear(HIRQ_SCDQ | CP_HIRQ_CSCT);
	cp_play(&c[SK_C_PLAY], SK_F2813_FAD, SK_F2813_COUNT);
	cp_ticks_start(&ticks);
	_loader_polls(c, &ticks, SK_F2813_COUNT);
}

// ------------------------------------------------------------------ the console's own drive

// A program started from SAROO's SD finds SAROO's block on the bus (its control register's bit 15 set): handed to the
// console's own drive, whose disc is what this probe times. From a CD-R SAROO's menu has done it already, and with no
// SAROO there is nothing to hand: SK_SWITCH_NONE then, and the block is left alone. True when the cases can run.
static bool
_console_drive(void)
{
	if (!saroo_detect() || ((MEMORY_READ(16, SAROO_CTRL_ADDR) & SAROO_CTRL_CD_BLOCK) == 0)) {
		_record[SK_W_SWITCH] = SK_SWITCH_NONE;
		return true;
	}

	const int ret = saroo_cd_block_console();

	_record[SK_W_SWITCH] = (uint32_t)ret;
	return ret == 0;
}

// The hand-over failed (no disc, or the drive stuck in BUSY after CDON, #909): its return on the screen, nothing timed.
static void __noreturn
_console_drive_failed(void)
{
	vdp2_sync();
	vdp2_sync_wait();
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\x1b[3;1HNOT RUN: the console's drive, %ld"
	    "\x1b[4;1HPower off, check the disc, try again", (long)(int32_t)_record[SK_W_SWITCH]);
	dbgio_flush();
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

// ------------------------------------------------------------------ the page

// Page 1, each case: its Play's answer (CR1-CR4), the commands answered WAIT, the waits that ran out and the SCDQs in
// the pause before the Play ("q-" for CTL), then its polls four to a row: the ms from the Play as 3 digits, a space, the
// status byte and the count's low byte in hex ("0400": SEEK, no sector), then '*' when SCDQ came before the poll else
// '-'; "  timeout" where the poll didn't come back.
static void
_page_polls(void)
{
	for (uint32_t k = 0; k < SK_CASES; k++) {
		const uint32_t * const c = &_record[SK_W_CASE + k * SK_CASE_WORDS];
		const uint32_t * const p = &c[SK_C_PLAY];
		const uint32_t row = CASE_FIRST_ROW + k * CASE_ROWS;
		char q[CD_PROBE_NUMBER_TEXT];

		dbgio_printf("\x1b[%lu;1H%-5s %04lX %04lX %04lX %04lX w%lu t%lu q%s", (unsigned long)row,
		    _case_names[k], p[CP_C_CR], p[CP_C_CR + 1], p[CP_C_CR + 2], p[CP_C_CR + 3], c[SK_C_WAITS],
		    c[SK_C_TIMEOUTS], cp_nt(c[SK_C_PAUSE_SCDQ], q));
		for (uint32_t n = 0; n < c[SK_C_EVENTS]; n++) {
			const uint32_t * const e = &c[SK_C_EVENT + n * SK_E_WORDS];
			const uint32_t at = (n % EVENTS_PER_ROW) * EVENT_COLUMNS;
			const uint32_t ms = (e[0] & SK_E_TICKS_MASK) / TICKS_PER_MS;

			if (e[0] == CP_TIMEOUT) {
				dbgio_printf("\x1b[%lu;%luH  timeout", (unsigned long)(row + 1 + n / EVENTS_PER_ROW),
				    (unsigned long)(1 + at));
				continue;
			}
			dbgio_printf("\x1b[%lu;%luH%03lu %02lX%02lX%c", (unsigned long)(row + 1 + n / EVENTS_PER_ROW),
			    (unsigned long)(1 + at), (unsigned long)((ms > MS_TEXT) ? MS_TEXT : ms),
			    (e[1] >> SK_E_STATUS_SHIFT) & BYTE_MASK, e[1] & BYTE_MASK,
			    ((e[0] >> SK_E_FLAGS_SHIFT) & SK_E_SCDQ) ? '*' : '-');
		}
	}
}

// Page 2, B265 and F2813: Get CD Status's changes two to a row: the ms from the Play as 3 digits, the status byte
// and the FAD in hex.
static void
_page_status(void)
{
	for (uint32_t k = SK_CASE_B265; k < SK_CASES; k++) {
		const uint32_t * const c = &_record[SK_W_CASE + k * SK_CASE_WORDS];
		const uint32_t row = CASE_FIRST_ROW + (k - SK_CASE_B265) * (1 + SK_CHANGES / CHANGES_PER_ROW);

		dbgio_printf("\x1b[%lu;1H%-5s Get CD Status, %lu changes", (unsigned long)row, _case_names[k],
		    c[SK_C_CHANGES]);
		for (uint32_t n = 0; n < c[SK_C_CHANGES]; n++) {
			const uint32_t * const g = &c[SK_C_CHANGE + n * SK_G_WORDS];
			const uint32_t ms = (g[0] & SK_E_TICKS_MASK) / TICKS_PER_MS;

			dbgio_printf("\x1b[%lu;%luH%03lu %02lX %06lX", (unsigned long)(row + 1 + n / CHANGES_PER_ROW),
			    (unsigned long)(1 + (n % CHANGES_PER_ROW) * CHANGE_COLUMNS),
			    (unsigned long)((ms > MS_TEXT) ? MS_TEXT : ms), g[0] >> SK_E_FLAGS_SHIFT, g[1] & SK_G_FAD_MASK);
		}
	}
}

// The two pages in turn, each PAGE_TURNS of cp_finish's redraws.
static void
_page(void)
{
	static uint32_t turn;
	const uint32_t page = (turn++ / PAGE_TURNS) % PAGES;

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION " page %lu/%lu", (unsigned long)(page + 1), (unsigned long)PAGES);
	dbgio_printf("\x1b[2;1HSAROO %04lX CTRL %04lX init %ld sw %s", _record[CP_W_SAROO_ID], _record[CP_W_SAROO_CTRL],
	    (long)(int32_t)_record[CP_W_INIT], (_record[SK_W_SWITCH] == SK_SWITCH_NONE) ? "-" : "0");
	dbgio_printf("\x1b[3;1HPAT.BIN FAD %06lX size %lu", _record[CP_W_FAD], _record[CP_W_SIZE]);
	if (page == 0) {
		_page_polls();
	} else {
		_page_status();
	}
}

void
main(void)
{
	if (!_console_drive()) {
		_console_drive_failed();
	}
	cp_start(_record, VERSION);

	// CTL needs this disc's PAT.BIN and fill; B265 and F2813 run on any disc whose data track holds Virtua Cop's FADs.
	for (uint32_t k = 0; k < SK_CASES; k++) {
		uint32_t * const c = &_record[SK_W_CASE + k * SK_CASE_WORDS];

		_case_init(c);
		if ((k == SK_CASE_CTL) && (_record[CP_W_FAD] == 0)) {
			continue;
		}
		cp_between();
		if (k == SK_CASE_CTL) {
			_case_ctl(c, _record[CP_W_FAD]);
		} else if (k == SK_CASE_B265) {
			_case_b265(c);
		} else {
			_case_f2813(c);
		}
	}
	_record[SK_W_DONE] = CP_DONE;

	cp_finish(_record, SK_RECORD_WORDS, _page);
}