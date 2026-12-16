/**
 *    Name:         main.c
 *    Description:  #652's probe: Play FAD S count N, then Play FAD S again while the first still reads, as Daytona
 *                  USA's loader does (#365). Each sector is told by its own words, so the record says which of the
 *                  file's sectors came after the second Play, in what order, and with what the block answered. Every
 *                  wait has a limit. It writes what it read to VDP2 VRAM, which sdk/tests/cd_replay.py reads.
 *    Version:      0.2.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026 (0.2.0: FAR, Daytona's race load after a far pause, its polls kept one a field)
 *    Author:       Sebastian Toyos
 *
 *    The cases and the record are in cd_replay_test.h, what the probes share in ../cd_probe. The disc judges nothing:
 *    what the console's own block delivers is #652's question, CTL is the control.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../cd_probe/cd_probe.h"
#include "cd_replay_test.h"

#define VERSION			"cd_replay 0.2.0 (#652)"

#define REG16(off)		CD_PROBE_REG16(off)

#define BYTE_MASK		0xFFUL
#define BYTE_BITS		8
#define INDEX_PER_WORD		4
#define CASE_FIRST_ROW		5
#define CASE_ROWS		3
#define TIMELINE_PER_ROW	8
#define STATUS_BYTE_MASK	0xFFUL
#define COUNT_MASK		0xFFFFUL
#define RUNS_TEXT		40
// RP_INDEX_NONE in each of a word's four bytes.
#define INDEX_NONE_WORD		(RP_INDEX_NONE * 0x01010101UL)

_Static_assert(RP_W_CASE == CP_W_PROBE, "the cases start where cd_probe.h leaves the probe's words");
_Static_assert(RP_C_INDEX - RP_C_PLAY2 == CP_CMD_WORDS, "the second Play's slot is a command slot");
_Static_assert(RP_RECORD_WORDS <= CP_RECORD_WORDS_MAX, "the record is longer than its room");
_Static_assert(RP_INDEX_SLOTS % INDEX_PER_WORD == 0, "the index slots fill whole words");
_Static_assert(RP_SECTORS < RP_INDEX_NONE, "a sector's index fits a byte below the marks");
_Static_assert(CASE_FIRST_ROW + RP_CASES * CASE_ROWS + RP_TIMELINE_POLLS / TIMELINE_PER_ROW <= CD_PROBE_STEP_ROW,
    "FAR's polls fit above the step row");
_Static_assert((RP_FAR_BACK >= RP_SECTORS) && (RP_FAR_BACK + RP_FAR_COUNT <= RP_SECTORS + RP_FILL_SECTORS),
    "FAR's play lands in ZFILL.BIN");

static uint32_t _record[RP_RECORD_WORDS];

// Aligned: the DTR is read 16 bits at a time.
static _Alignas(4) uint8_t _sector[CP_SECTOR_BYTES];

static const char * const _case_names[RP_CASES] = {
	"CTL", "D8", "D4", "D1", "D0", "NEXT", "FAR"
};

static const uint32_t _case_k[RP_CASES] = {
	RP_CTL_FIRST, RP_K_D8, RP_K_D4, RP_K_D1, RP_K_D0, RP_K_D4, RP_K_D0
};

// ------------------------------------------------------------------ the record

static void
_index_put(uint32_t *c, uint32_t index)
{
	const uint32_t n = c[RP_C_GOT];

	if (index == CP_INDEX_BAD) {
		c[RP_C_BAD]++;
		index = RP_INDEX_BAD;
	}
	if (n < RP_INDEX_SLOTS) {
		const uint32_t shift = (INDEX_PER_WORD - 1 - (n % INDEX_PER_WORD)) * BYTE_BITS;
		uint32_t * const word = &c[RP_C_INDEX + n / INDEX_PER_WORD];

		*word = (*word & ~(BYTE_MASK << shift)) | (index << shift);
	}
	c[RP_C_GOT] = n + 1;
}

static uint32_t
_index_at(const uint32_t *c, uint32_t n)
{
	const uint32_t shift = (INDEX_PER_WORD - 1 - (n % INDEX_PER_WORD)) * BYTE_BITS;

	return (c[RP_C_INDEX + n / INDEX_PER_WORD] >> shift) & BYTE_MASK;
}

static void
_case_init(uint32_t *c)
{
	for (uint32_t w = 0; w < RP_CASE_WORDS; w++) {
		c[w] = 0;
	}
	for (uint32_t w = 0; w < RP_INDEX_WORDS; w++) {
		c[RP_C_INDEX + w] = INDEX_NONE_WORD;
	}
	c[RP_C_HELD] = CP_NOT_WAITED;
	c[RP_C_STATUS] = CP_NOT_WAITED;
	c[RP_C_GAP] = CP_NOT_WAITED;
	c[RP_C_PLAY2 + CP_C_FIELDS] = CP_NOT_WAITED;
}

// ------------------------------------------------------------------ the commands

// A command sent again while the block answers WAIT, at most RP_RETRY_MAX times; true when it was answered and carried
// out. Each WAIT is counted in the case.
static bool
_command_done(uint32_t *c, uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	for (uint32_t n = 0; n <= RP_RETRY_MAX; n++) {
		cp_command(slot, cr1, cr2, cr3, cr4);
		if (slot[CP_C_FIELDS] == CP_TIMEOUT) {
			c[RP_C_TIMEOUTS]++;
			return false;
		}
		if (cp_status(slot) == CP_STATUS_REJECT) {
			return false;
		}
		if ((cp_status(slot) & CP_STATUS_WAIT) == 0) {
			return true;
		}
		c[RP_C_WAITS]++;
	}
	return false;
}

// The partition's sectors, waited for: Get Sector Number until it holds at least want, at most limit fields.
static uint32_t
_sectors_wait(uint32_t *c, uint32_t want, uint32_t limit)
{
	cp_field_clock_t clock;
	uint32_t held = 0;

	cp_field_clock_start(&clock);
	for (;;) {
		held = cp_sectors_held();
		if ((held != CP_TIMEOUT) && (held >= want)) {
			return held;
		}
		if (clock.fields >= limit) {
			c[RP_C_TIMEOUTS]++;
			return (held == CP_TIMEOUT) ? 0 : held;
		}
		cp_field_clock_poll(&clock);
	}
}

// DRDY, after a transfer command, at most CP_DRDY_WAIT_FIELDS.
static bool
_drdy_wait(uint32_t *c)
{
	if (cp_hirq_wait(CP_HIRQ_DRDY, CP_DRDY_WAIT_FIELDS) == CP_TIMEOUT) {
		c[RP_C_TIMEOUTS]++;
		return false;
	}
	return true;
}

// One sector by Get Then Delete Sector Data (cd_reads' pass R): DRDY cleared, the command, DRDY, the words, End Data
// Transfer, DRDY cleared.
static bool
_take_delete(uint32_t *c)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_hirq_clear(CP_HIRQ_DRDY);
	if (!_command_done(c, slot, CP_CMD_GET_DELETE_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT, 1) || !_drdy_wait(c)) {
		return false;
	}
	cp_sector_read(_sector);
	(void)_command_done(c, slot, CP_CMD_END_TRANSFER, 0, 0, 0);
	cp_hirq_clear(CP_HIRQ_DRDY);
	_index_put(c, cp_index_of(_sector, RP_SECTORS));
	return true;
}

// One sector as Daytona's loader takes it (#652): Get Sector Data, the words, End Data Transfer, Delete Sector Data.
static bool
_take_daytona(uint32_t *c)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_hirq_clear(CP_HIRQ_DRDY);
	if (!_command_done(c, slot, CP_CMD_GET_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT, 1) || !_drdy_wait(c)) {
		return false;
	}
	cp_sector_read(_sector);
	(void)_command_done(c, slot, CP_CMD_END_TRANSFER, 0, 0, 0);
	cp_hirq_clear(CP_HIRQ_DRDY);
	(void)_command_done(c, slot, CP_CMD_DELETE_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT, 1);
	_index_put(c, cp_index_of(_sector, RP_SECTORS));
	return true;
}

// FRT ticks from now to the next CSCT, at most RP_GAP_FIELDS (CSCT was cleared by the Play, cp_play).
static uint32_t
_gap(void)
{
	cp_ticks_t ticks;
	cp_field_clock_t clock;

	cp_ticks_start(&ticks);
	cp_field_clock_start(&clock);
	while ((REG16(CP_HIRQ) & CP_HIRQ_CSCT) == 0) {
		(void)cp_ticks_poll(&ticks);
		cp_field_clock_poll(&clock);
		if (clock.fields >= RP_GAP_FIELDS) {
			return CP_TIMEOUT;
		}
	}
	return cp_ticks_poll(&ticks);
}

// ------------------------------------------------------------------ the cases

static void _takes_settled(uint32_t *c);

// CTL: cd_reads' pass R, the same commands in the same order.
static void
_case_control(uint32_t *c, uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("CTL play", 0);
	cp_connect();
	cp_play(slot, fad, RP_CTL_COUNT);

	const uint32_t held = _sectors_wait(c, RP_CTL_FIRST, CP_SECTOR_WAIT_FIELDS);

	c[RP_C_HELD] = held;
	cp_step("CTL play again", held);
	cp_play(&c[RP_C_PLAY2], fad, (held < RP_CTL_COUNT) ? RP_CTL_COUNT - held : 1);
	c[RP_C_GAP] = _gap();

	// The count, until it stops moving for RP_SETTLE_FIELDS, at most RP_SETTLE_WAIT_FIELDS.
	uint32_t last = CP_TIMEOUT;
	uint32_t still = 0;

	for (uint32_t waited = 0; (still < RP_SETTLE_FIELDS) && (waited < RP_SETTLE_WAIT_FIELDS);
	    waited += CP_POLL_FIELDS) {
		const uint32_t now = cp_sectors_held();

		cp_fields_wait(CP_POLL_FIELDS);
		still = (now == last) ? still + CP_POLL_FIELDS : 0;
		last = now;
	}

	const uint32_t count = cp_sectors_held();
	const uint32_t take = (count == CP_TIMEOUT) ? 0 : ((count > RP_INDEX_SLOTS) ? RP_INDEX_SLOTS : count);

	for (uint32_t n = 0; n < take; n++) {
		cp_step("CTL take", n);
		if ((_sectors_wait(c, 1, CP_SECTOR_WAIT_FIELDS) == 0) || !_take_delete(c)) {
			return;
		}
	}
}

// D8, D4, D1, D0 and NEXT: Daytona's loader, the second Play from the same start, or from the next sector for NEXT.
static void
_case_daytona(uint32_t *c, uint32_t fad, uint32_t k, bool next)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("D play", k);
	cp_connect();
	cp_play(slot, fad, RP_D_COUNT);

	const uint32_t held = (k == 0) ? cp_sectors_held() : _sectors_wait(c, k, CP_SECTOR_WAIT_FIELDS);
	const uint32_t got = ((held == CP_TIMEOUT) || (held > RP_D_COUNT - 1)) ? 0 : held;

	c[RP_C_HELD] = held;
	cp_command(slot, CP_CMD_GET_STATUS, 0, 0, 0);
	c[RP_C_STATUS] = slot[CP_C_CR];
	cp_connect();
	cp_step("D play again", got);
	cp_play(&c[RP_C_PLAY2], next ? fad + got : fad, RP_D_COUNT - got);
	c[RP_C_GAP] = _gap();
	_takes_settled(c);
}

// FAR: Daytona's race load after a pause far past S, its polls one a field, the second Play after the first that
// holds a sector.
static void
_case_far(uint32_t *c, uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("FAR away", 0);
	cp_connect();
	cp_play(slot, fad + RP_FAR_BACK, RP_FAR_COUNT);
	if (cp_hirq_wait(CP_HIRQ_PEND, CP_DRIVE_WAIT_FIELDS) == CP_TIMEOUT) {
		c[RP_C_TIMEOUTS]++;
	}
	// Paused there, its sectors dropped (Reset Selector).
	cp_between();

	cp_step("FAR play", 0);
	cp_connect();
	cp_play(slot, fad, RP_D_COUNT);
	_record[RP_W_REPLAY_AT] = CP_NOT_WAITED;
	for (uint32_t n = 0; n < RP_TIMELINE_POLLS; n++) {
		if (n > 0) {
			cp_fields_wait(RP_TIMELINE_FIELDS);
		}
		cp_command(slot, CP_CMD_GET_SECTOR_NUMBER, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
		if (!cp_answered(slot)) {
			_record[RP_W_TIMELINE + n] = CP_TIMEOUT;
			continue;
		}

		const uint32_t held = slot[CP_C_CR + 3];

		_record[RP_W_TIMELINE + n] = (cp_status(slot) << RP_TIMELINE_SHIFT) | (held & COUNT_MASK);
		if ((_record[RP_W_REPLAY_AT] == CP_NOT_WAITED) && (held > 0)) {
			const uint32_t got = (held > RP_D_COUNT - 1) ? RP_D_COUNT - 1 : held;

			c[RP_C_HELD] = held;
			cp_command(slot, CP_CMD_GET_STATUS, 0, 0, 0);
			c[RP_C_STATUS] = slot[CP_C_CR];
			cp_connect();
			cp_play(&c[RP_C_PLAY2], fad, RP_D_COUNT - got);
			_record[RP_W_REPLAY_AT] = n;
		}
	}
	_takes_settled(c);
}

// Each sector as it comes, until none has come for RP_SETTLE_FIELDS or the slots are full.
static void
_takes_settled(uint32_t *c)
{
	cp_field_clock_t clock;

	cp_field_clock_start(&clock);
	while ((clock.fields < RP_SETTLE_FIELDS) && (c[RP_C_GOT] < RP_INDEX_SLOTS)) {
		const uint32_t now = cp_sectors_held();

		if ((now != CP_TIMEOUT) && (now > 0)) {
			cp_step("D take", c[RP_C_GOT]);
			if (!_take_daytona(c)) {
				return;
			}
			cp_field_clock_start(&clock);
		} else {
			cp_field_clock_poll(&clock);
		}
	}
}

// ------------------------------------------------------------------ the page

// The indices taken as runs, two hex digits each ("00-08 00-17"), FF a sector not whole; '+' when the row is full.
static void
_runs(const uint32_t *c, char *text)
{
	const uint32_t shown = (c[RP_C_GOT] < RP_INDEX_SLOTS) ? c[RP_C_GOT] : RP_INDEX_SLOTS;
	uint32_t at = 0;

	text[0] = '\0';
	for (uint32_t i = 0; i < shown;) {
		const uint32_t first = _index_at(c, i);
		uint32_t j = i + 1;

		while ((first != RP_INDEX_BAD) && (j < shown) && (_index_at(c, j) == first + (j - i))) {
			j++;
		}

		char run[8];
		const int len = (j - i > 1) ?
		    snprintf(run, sizeof(run), "%02lX-%02lX ", (unsigned long)first, (unsigned long)_index_at(c, j - 1)) :
		    snprintf(run, sizeof(run), "%02lX ", (unsigned long)first);

		if (at + (uint32_t)len >= RUNS_TEXT - 2) {
			text[at] = '+';
			text[at + 1] = '\0';
			return;
		}
		(void)memcpy(&text[at], run, (size_t)len + 1);
		at += (uint32_t)len;
		i = j;
	}
}

// Each case: its counts, what it held and Get CD Status's status byte; the second Play's answer and the FRT ticks to
// the next sector; the sectors taken as runs.
static void
_page(void)
{
	char t1[CD_PROBE_NUMBER_TEXT];
	char t2[CD_PROBE_NUMBER_TEXT];
	char runs[RUNS_TEXT];

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION);
	dbgio_printf("\x1b[2;1HSAROO %04lX CTRL %04lX init %ld", _record[CP_W_SAROO_ID], _record[CP_W_SAROO_CTRL],
	    (long)(int32_t)_record[CP_W_INIT]);
	dbgio_printf("\x1b[3;1HPAT.BIN FAD %06lX size %lu", _record[CP_W_FAD], _record[CP_W_SIZE]);

	for (uint32_t k = 0; k < RP_CASES; k++) {
		const uint32_t * const c = &_record[RP_W_CASE + k * RP_CASE_WORDS];
		const uint32_t row = CASE_FIRST_ROW + k * CASE_ROWS;
		const uint32_t * const p = &c[RP_C_PLAY2];

		dbgio_printf("\x1b[%lu;1H%-4s got %lu bad %lu to %lu w %lu held %s st %s", (unsigned long)row,
		    _case_names[k], c[RP_C_GOT], c[RP_C_BAD], c[RP_C_TIMEOUTS], c[RP_C_WAITS], cp_nt(c[RP_C_HELD], t1),
		    (c[RP_C_STATUS] == CP_NOT_WAITED) ? "-" : cp_ht(c[RP_C_STATUS] >> CP_STATUS_SHIFT, t2) + 2);
		dbgio_printf("\x1b[%lu;1H p2 %04lX %04lX %04lX %04lX %s %s", (unsigned long)(row + 1),
		    p[CP_C_CR], p[CP_C_CR + 1], p[CP_C_CR + 2], p[CP_C_CR + 3], (k == RP_CASE_FAR) ? "at" : "gap",
		    cp_nt((k == RP_CASE_FAR) ? _record[RP_W_REPLAY_AT] : c[RP_C_GAP], t1));
		_runs(c, runs);
		dbgio_printf("\x1b[%lu;1H %s", (unsigned long)(row + 2), runs);
	}
	// FAR's polls, eight a row: status byte and count in hex ("0002" status 00 BUSY, 2 sectors), TO one that didn't
	// come back.
	for (uint32_t n = 0; n < RP_TIMELINE_POLLS; n++) {
		const uint32_t t = _record[RP_W_TIMELINE + n];
		const uint32_t row = CASE_FIRST_ROW + RP_CASES * CASE_ROWS + n / TIMELINE_PER_ROW;

		if (t == CP_TIMEOUT) {
			dbgio_printf("\x1b[%lu;%luH  TO ", (unsigned long)row, (unsigned long)(1 + (n % TIMELINE_PER_ROW) * 5));
		} else {
			dbgio_printf("\x1b[%lu;%luH%02lX%02lX ", (unsigned long)row, (unsigned long)(1 + (n % TIMELINE_PER_ROW) * 5),
			    (t >> RP_TIMELINE_SHIFT) & STATUS_BYTE_MASK, t & STATUS_BYTE_MASK);
		}
	}
}

void
main(void)
{
	cp_start(_record, VERSION);

	if (_record[CP_W_FAD] != 0) {
		const uint32_t fad = _record[CP_W_FAD];

		for (uint32_t k = 0; k < RP_CASES; k++) {
			uint32_t * const c = &_record[RP_W_CASE + k * RP_CASE_WORDS];

			_case_init(c);
			cp_between();
			if (k == RP_CASE_CTL) {
				_case_control(c, fad);
			} else if (k == RP_CASE_FAR) {
				_case_far(c, fad);
			} else {
				_case_daytona(c, fad, _case_k[k], k == RP_CASE_NEXT);
			}
		}
	}
	_record[RP_W_DONE] = CP_DONE;

	cp_finish(_record, RP_RECORD_WORDS, _page);
}
