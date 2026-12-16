/**
 *    Name:         main.c
 *    Description:  #834's probe: Get Then Delete Sector Data (0x63) and End Data Transfer (0x06) at controlled
 *                  moments against the drive: with nothing to take, after the play ended, as it ends, as stream.c
 *                  takes a sector, at eight phases of the sector period after CSCT, and at stream.c's pace: two back
 *                  to back with the partition deep, its ranges played with sectors still held. Each WAIT is counted, with
 *                  the times it was asked again and the registers of the first. Every wait has a limit. It writes what
 *                  it read to VDP2 VRAM, which sdk/tests/cd_wait.py reads.
 *    Version:      0.2.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026 (0.2.0: B2, R1, R2, BE; the ticks from the last CSCT to PEND; P0-P7 on two rows)
 *    Author:       Sebastian Toyos
 *
 *    The cases and the record are in cd_wait_test.h, what the probes share in ../cd_probe. The disc judges nothing:
 *    when the console's own block answers WAIT is #834's question, END is the control.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../cd_probe/cd_probe.h"
#include "cd_wait_test.h"

#define VERSION			"cd_wait 0.2.0 (#834)"

#define REG16(off)		CD_PROBE_REG16(off)

#define CASE_FIRST_ROW		5
#define CASE_ROWS		2
#define FIRST63_ROW		27
#define FIRST06_ROW		28
#define NAME_TEXT		6

_Static_assert(CW_W_PERIOD == CP_W_PROBE, "the probe's words start where cd_probe.h leaves them");
_Static_assert(CW_RECORD_WORDS <= CP_RECORD_WORDS_MAX, "the record is longer than its room");
_Static_assert(CW_ANSWER_WORDS == CP_CMD_WORDS, "an answer is a command slot's size");
// The rows the page shows: END, PEND and POLL, P0-P7 together, then B2, R1, R2 and BE.
#define PAGE_CASES		(CW_CASES - CW_PHASES + 1)

_Static_assert(CASE_FIRST_ROW + PAGE_CASES * CASE_ROWS <= FIRST63_ROW, "the cases fit above the first WAITs");

static uint32_t _record[CW_RECORD_WORDS];

// Aligned: the DTR is read 16 bits at a time.
static _Alignas(4) uint8_t _sector[CP_SECTOR_BYTES];

// The case whose 0x63 and 0x06 were answered WAIT first, CW_CASES while none was.
static uint32_t _first63_case = CW_CASES;
static uint32_t _first06_case = CW_CASES;

// ------------------------------------------------------------------ the record

static void
_case_init(uint32_t *c)
{
	for (uint32_t w = 0; w < CW_CASE_WORDS; w++) {
		c[w] = 0;
	}
	c[CW_C_T63] = CP_NOT_WAITED;
	c[CW_C_DELAY] = CP_NOT_WAITED;
	c[CW_C_LAST] = CP_NOT_WAITED;
	c[CW_C_FIRST63 + CW_A_CR] = CP_NOT_WAITED;
	c[CW_C_FIRST06 + CW_A_CR] = CP_NOT_WAITED;
}

// A command's CR1-CR4 and HIRQ read right after them.
static void
_answer(uint32_t *answer, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_command(slot, cr1, cr2, cr3, cr4);
	answer[CW_A_HIRQ] = REG16(CP_HIRQ);
	for (uint32_t n = 0; n < 4; n++) {
		answer[CW_A_CR + n] = (slot[CP_C_FIELDS] == CP_TIMEOUT) ? CP_TIMEOUT : slot[CP_C_CR + n];
	}
}

static uint32_t
_answer_status(const uint32_t *answer)
{
	return (answer[CW_A_CR] >> CP_STATUS_SHIFT) & 0xFFUL;
}

// ------------------------------------------------------------------ one sector

// A command sent again while it is answered WAIT, at most CW_RETRY_MAX times in a row. Returns the WAITs, or
// CP_TIMEOUT when it never came back, was refused or was still WAIT after CW_RETRY_MAX; the first WAIT's answer is
// kept in first when that is still empty, and *ticks gets the FRT ticks from the first send to the answer that wasn't
// WAIT.
static uint32_t
_until_done(uint32_t *first, uint32_t *ticks, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	uint32_t answer[CW_ANSWER_WORDS];
	cp_ticks_t t;

	cp_ticks_start(&t);
	for (uint32_t waits = 0; waits <= CW_RETRY_MAX; waits++) {
		_answer(answer, cr1, cr2, cr3, cr4);
		if ((answer[CW_A_CR] == CP_TIMEOUT) || (_answer_status(answer) == CP_STATUS_REJECT)) {
			return CP_TIMEOUT;
		}
		if ((_answer_status(answer) & CP_STATUS_WAIT) == 0) {
			*ticks = cp_ticks_poll(&t);
			return waits;
		}
		if (first[CW_A_CR] == CP_NOT_WAITED) {
			for (uint32_t w = 0; w < CW_ANSWER_WORDS; w++) {
				first[w] = answer[w];
			}
		}
	}
	return CP_TIMEOUT;
}

// One sector: DRDY cleared, 0x63 of one sector until it isn't WAIT, DRDY, the words, 0x06 until it isn't WAIT, DRDY
// cleared, the sector told by its words. False when it couldn't be taken.
static bool
_take(uint32_t *c, uint32_t k)
{
	uint32_t ticks = 0;

	cp_hirq_clear(CP_HIRQ_DRDY);

	const uint32_t w63 = _until_done(&c[CW_C_FIRST63], &ticks, CP_CMD_GET_DELETE_DATA, 0,
	    CP_PARTITION << CP_OPERAND_SHIFT, 1);

	if (w63 == CP_TIMEOUT) {
		// Given up: still WAIT after CW_RETRY_MAX, refused or never answered; its WAITs aren't added to w, g says so.
		c[CW_C_GAVE_UP]++;
		return false;
	}
	if (w63 > 0) {
		c[CW_C_W63] += w63;
		c[CW_C_N63]++;
		if (w63 > c[CW_C_M63]) {
			c[CW_C_M63] = w63;
		}
		if ((c[CW_C_T63] == CP_NOT_WAITED) || (ticks > c[CW_C_T63])) {
			c[CW_C_T63] = ticks;
		}
		if (_first63_case == CW_CASES) {
			_first63_case = k;
		}
	}
	if (cp_hirq_wait(CP_HIRQ_DRDY, CP_DRDY_WAIT_FIELDS) == CP_TIMEOUT) {
		c[CW_C_TIMEOUTS]++;
		return false;
	}
	cp_sector_read(_sector);

	const uint32_t w06 = _until_done(&c[CW_C_FIRST06], &ticks, CP_CMD_END_TRANSFER, 0, 0, 0);

	cp_hirq_clear(CP_HIRQ_DRDY);
	if (w06 == CP_TIMEOUT) {
		c[CW_C_GAVE_UP]++;
	} else if (w06 > 0) {
		c[CW_C_W06] += w06;
		if (w06 > c[CW_C_M06]) {
			c[CW_C_M06] = w06;
		}
		if (_first06_case == CW_CASES) {
			_first06_case = k;
		}
	}

	const uint32_t index = cp_index_of(_sector, CW_SECTORS);

	if (index == CP_INDEX_BAD) {
		c[CW_C_BAD]++;
	} else {
		if ((c[CW_C_LAST] != CP_NOT_WAITED) && (index != c[CW_C_LAST] + 1)) {
			c[CW_C_SEQ]++;
		}
		c[CW_C_LAST] = index;
	}
	c[CW_C_GOT]++;
	return true;
}

// ------------------------------------------------------------------ the cases

// EMPTY: one 0x63 with nothing in the partition.
static void
_empty(void)
{
	cp_step("EMPTY", 0);
	cp_hirq_clear(CP_HIRQ_DRDY);
	_answer(&_record[CW_W_EMPTY], CP_CMD_GET_DELETE_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT, 1);
	// Whatever it started is ended before the cases: a transfer it may have opened is closed.
	(void)cp_hirq_wait(CP_HIRQ_DRDY, CP_POLL_FIELDS);
	cp_hirq_clear(CP_HIRQ_DRDY);

	uint32_t slot[CP_CMD_WORDS];

	cp_command(slot, CP_CMD_END_TRANSFER, 0, 0, 0);
}

// PEND after a Play (cp_play cleared it and CSCT): the FRT ticks from the last CSCT to it, CP_NOT_WAITED when no CSCT
// came before it, CP_TIMEOUT after CP_DRIVE_WAIT_FIELDS. A CSCT read with PEND counts as the last: 0.
static uint32_t
_pend_wait(void)
{
	cp_ticks_t ticks;
	cp_field_clock_t clock;
	uint32_t last = CP_NOT_WAITED;

	cp_ticks_start(&ticks);
	cp_field_clock_start(&clock);
	for (;;) {
		const uint16_t hirq = REG16(CP_HIRQ);
		const uint32_t now = cp_ticks_poll(&ticks);

		if ((hirq & CP_HIRQ_CSCT) != 0) {
			last = now;
			cp_hirq_clear(CP_HIRQ_CSCT);
		}
		if ((hirq & CP_HIRQ_PEND) != 0) {
			return (last == CP_NOT_WAITED) ? CP_NOT_WAITED : now - last;
		}
		cp_field_clock_poll(&clock);
		if (clock.fields >= CP_DRIVE_WAIT_FIELDS) {
			return CP_TIMEOUT;
		}
	}
}

// END and PEND: a play of CW_END_COUNT, then its sectors, after the drive's pause too for END.
static void
_after_play(uint32_t *c, uint32_t k, uint32_t fad, bool pause)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step(pause ? "END play" : "PEND play", 0);
	cp_connect();
	cp_play(slot, fad, CW_END_COUNT);
	c[CW_C_DELAY] = _pend_wait();
	if (c[CW_C_DELAY] == CP_TIMEOUT) {
		c[CW_C_TIMEOUTS]++;
	}
	if (pause && !cp_drive_wait()) {
		c[CW_C_TIMEOUTS]++;
	}

	const uint32_t held = cp_sectors_held();
	const uint32_t take = ((held == CP_TIMEOUT) || (held > CW_END_COUNT)) ? CW_END_COUNT : held;

	for (uint32_t n = 0; n < take; n++) {
		cp_step(pause ? "END take" : "PEND take", n);
		if (!_take(c, k)) {
			return;
		}
	}
}

// POLL: each sector as stream.c takes it, Get Sector Number until it holds one and 0x63 at once.
static void
_poll(uint32_t *c, uint32_t k, uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("POLL play", 0);
	cp_connect();
	cp_play(slot, fad, CW_POLL_COUNT);
	for (uint32_t n = 0; n < CW_POLL_COUNT; n++) {
		cp_field_clock_t clock;
		uint32_t held;

		cp_step("POLL take", n);
		cp_field_clock_start(&clock);
		while (((held = cp_sectors_held()) == 0) || (held == CP_TIMEOUT)) {
			cp_field_clock_poll(&clock);
			if (clock.fields >= CP_SECTOR_WAIT_FIELDS) {
				c[CW_C_TIMEOUTS]++;
				return;
			}
		}
		if (!_take(c, k)) {
			return;
		}
	}
}

// FRT ticks from now to the next CSCT, CSCT cleared first; CP_TIMEOUT after CP_SECTOR_WAIT_FIELDS.
static uint32_t
_csct_wait(void)
{
	cp_ticks_t ticks;
	cp_field_clock_t clock;

	cp_hirq_clear(CP_HIRQ_CSCT);
	cp_ticks_start(&ticks);
	cp_field_clock_start(&clock);
	while ((REG16(CP_HIRQ) & CP_HIRQ_CSCT) == 0) {
		(void)cp_ticks_poll(&ticks);
		cp_field_clock_poll(&clock);
		if (clock.fields >= CP_SECTOR_WAIT_FIELDS) {
			return CP_TIMEOUT;
		}
	}
	return cp_ticks_poll(&ticks);
}

// The sector period in FRT ticks: a play of CW_PERIOD_COUNT, the mean of CW_PERIOD_EDGES intervals between CSCTs after
// the first, nothing taken. The least and the most are kept beside it.
static void
_period(uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];
	uint32_t sum = 0;

	cp_step("period", 0);
	cp_connect();
	cp_play(slot, fad, CW_PERIOD_COUNT);
	_record[CW_W_PERIOD] = CP_TIMEOUT;
	_record[CW_W_PERIOD_MIN] = CP_TIMEOUT;
	_record[CW_W_PERIOD_MAX] = 0;
	if (_csct_wait() == CP_TIMEOUT) {
		return;
	}
	for (uint32_t n = 0; n < CW_PERIOD_EDGES; n++) {
		const uint32_t ticks = _csct_wait();

		if (ticks == CP_TIMEOUT) {
			return;
		}
		sum += ticks;
		if (ticks < _record[CW_W_PERIOD_MIN]) {
			_record[CW_W_PERIOD_MIN] = ticks;
		}
		if (ticks > _record[CW_W_PERIOD_MAX]) {
			_record[CW_W_PERIOD_MAX] = ticks;
		}
	}
	_record[CW_W_PERIOD] = sum / CW_PERIOD_EDGES;
}

// The sectors the partition holds deleted (0x62 of what Get Sector Number counts, sent again while WAIT), so the next
// CSCT's sector is the partition's only one. The last sector taken moves past them, so the order is still checked.
static void
_drain(uint32_t *c)
{
	const uint32_t held = cp_sectors_held();

	if ((held == CP_TIMEOUT) || (held == 0)) {
		return;
	}

	uint32_t first[CW_ANSWER_WORDS];
	uint32_t ticks = 0;

	first[CW_A_CR] = CP_NOT_WAITED;

	const uint32_t waits = _until_done(first, &ticks, CP_CMD_DELETE_DATA, 0, CP_PARTITION << CP_OPERAND_SHIFT,
	    (uint16_t)held);

	if (waits == CP_TIMEOUT) {
		c[CW_C_GAVE_UP]++;
		return;
	}
	c[CW_C_W62] += waits;
	if (c[CW_C_LAST] != CP_NOT_WAITED) {
		c[CW_C_LAST] += held;
	}
}

// P0-P7: each phase its own play of CW_PHASE_COUNT and CW_PHASE_TAKES sectors, each 0x63 sent the phase's delay
// after a CSCT, the partition emptied before each CSCT is waited for.
static void
_phases(uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];
	const uint32_t period = _record[CW_W_PERIOD];

	for (uint32_t i = 0; i < CW_PHASES; i++) {
		const uint32_t k = CW_CASE_PHASE + i;
		uint32_t * const c = &_record[CW_W_CASE + k * CW_CASE_WORDS];
		const uint32_t delay = ((period == CP_TIMEOUT) || (period == CP_NOT_WAITED)) ? 0 : (period * i) / CW_PHASES;

		cp_between();
		cp_step("phase play", i);
		cp_connect();
		cp_play(slot, fad, CW_PHASE_COUNT);
		c[CW_C_DELAY] = delay;
		for (uint32_t n = 0; n < CW_PHASE_TAKES; n++) {
			cp_step("phase take", i * CW_PHASE_TAKES + n);
			_drain(c);
			if (_csct_wait() == CP_TIMEOUT) {
				c[CW_C_TIMEOUTS]++;
				break;
			}

			cp_ticks_t ticks;

			cp_ticks_start(&ticks);
			while (cp_ticks_poll(&ticks) < delay) {
			}
			if (!_take(c, k)) {
				break;
			}
		}
	}
}

// n sectors back to back, no field waited between them; false when one couldn't be taken.
static bool
_takes(uint32_t *c, uint32_t k, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		if (!_take(c, k)) {
			return false;
		}
	}
	return true;
}

// Get Sector Number until the partition holds want, at most CP_SECTOR_WAIT_FIELDS; false when it ran out.
static bool
_held_wait(uint32_t *c, uint32_t want)
{
	cp_field_clock_t clock;
	uint32_t held;

	cp_field_clock_start(&clock);
	while (((held = cp_sectors_held()) == CP_TIMEOUT) || (held < want)) {
		cp_field_clock_poll(&clock);
		if (clock.fields >= CP_SECTOR_WAIT_FIELDS) {
			c[CW_C_TIMEOUTS]++;
			return false;
		}
	}
	return true;
}

// B2, R1 and R2's fields: one a field, Get Sector Number, at most per sectors taken back to back. ranges: R1 and R2,
// whose next range is played once the last has all come and the partition holds CW_DEEP_HELD or fewer.
static void
_paced(uint32_t *c, uint32_t k, uint32_t fad, uint32_t per, bool ranges)
{
	uint32_t slot[CP_CMD_WORDS];
	uint32_t requested = ranges ? CW_RANGE_FIRST : CW_POLL_COUNT;
	uint32_t idle = 0;

	cp_step("paced play", k);
	cp_connect();
	cp_play(slot, fad, requested);
	if (!ranges && !_held_wait(c, CW_DEEP_HELD)) {
		return;
	}
	while (c[CW_C_GOT] < CW_POLL_COUNT) {
		cp_step("paced take", c[CW_C_GOT]);

		const uint32_t held = cp_sectors_held();

		if (held == CP_TIMEOUT) {
			c[CW_C_TIMEOUTS]++;
			return;
		}
		if (ranges && (c[CW_C_GOT] + held == requested) && (held <= CW_DEEP_HELD) && (requested < CW_POLL_COUNT)) {
			uint32_t more = CW_RANGE_FIRST - held;

			if (requested + more > CW_POLL_COUNT) {
				more = CW_POLL_COUNT - requested;
			}
			cp_connect();
			cp_play(slot, fad + requested, more);
			requested += more;
		}

		uint32_t n = (held < per) ? held : per;

		if (n > CW_POLL_COUNT - c[CW_C_GOT]) {
			n = CW_POLL_COUNT - c[CW_C_GOT];
		}
		if (n == 0) {
			if (++idle >= CP_SECTOR_WAIT_FIELDS) {
				c[CW_C_TIMEOUTS]++;
				return;
			}
			continue;
		}
		idle = 0;
		if (!_takes(c, k, n)) {
			return;
		}
	}
}

// BE: a play of CW_POLL_COUNT, PEND waited for, then every sector back to back.
static void
_burst_after_end(uint32_t *c, uint32_t k, uint32_t fad)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("BE play", 0);
	cp_connect();
	cp_play(slot, fad, CW_POLL_COUNT);
	if (cp_hirq_wait(CP_HIRQ_PEND, CP_DRIVE_WAIT_FIELDS) == CP_TIMEOUT) {
		c[CW_C_TIMEOUTS]++;
	}

	const uint32_t held = cp_sectors_held();

	if (held == CP_TIMEOUT) {
		c[CW_C_TIMEOUTS]++;
		return;
	}
	cp_step("BE take", held);
	(void)_takes(c, k, (held > CW_POLL_COUNT) ? CW_POLL_COUNT : held);
}

// ------------------------------------------------------------------ the page

static void
_case_name(uint32_t k, char *text)
{
	if (k == CW_CASE_END) {
		(void)strcpy(text, "END");
	} else if (k == CW_CASE_PEND) {
		(void)strcpy(text, "PEND");
	} else if (k == CW_CASE_POLL) {
		(void)strcpy(text, "POLL");
	} else if (k == CW_CASE_B2) {
		(void)strcpy(text, "B2");
	} else if (k == CW_CASE_R1) {
		(void)strcpy(text, "R1");
	} else if (k == CW_CASE_R2) {
		(void)strcpy(text, "R2");
	} else if (k == CW_CASE_BE) {
		(void)strcpy(text, "BE");
	} else if (k < CW_CASES) {
		(void)snprintf(text, NAME_TEXT, "P%lu", (unsigned long)(k - CW_CASE_PHASE));
	} else {
		(void)strcpy(text, "-");
	}
}

static void
_first_row(uint32_t row, const char *what, uint32_t k, uint32_t first)
{
	char name[NAME_TEXT];

	_case_name(k, name);
	if (k == CW_CASES) {
		dbgio_printf("\x1b[%lu;1H1st %s none", (unsigned long)row, what);
		return;
	}

	const uint32_t * const a = &_record[CW_W_CASE + k * CW_CASE_WORDS + first];

	dbgio_printf("\x1b[%lu;1H1st %s %-4s %04lX %04lX %04lX %04lX h%04lX", (unsigned long)row, what, name,
	    a[CW_A_CR], a[CW_A_CR + 1], a[CW_A_CR + 2], a[CW_A_CR + 3], a[CW_A_HIRQ]);
}

// P0-P7 as one: the counts added, the most in a row and the most ticks the largest.
static void
_phases_sum(uint32_t *sum)
{
	_case_init(sum);
	sum[CW_C_T63] = CP_NOT_WAITED;
	for (uint32_t i = 0; i < CW_PHASES; i++) {
		const uint32_t * const c = &_record[CW_W_CASE + (CW_CASE_PHASE + i) * CW_CASE_WORDS];
		static const uint32_t added[] = {
			CW_C_GOT, CW_C_BAD, CW_C_SEQ, CW_C_TIMEOUTS, CW_C_GAVE_UP, CW_C_W63, CW_C_N63, CW_C_W06, CW_C_W62
		};

		for (uint32_t w = 0; w < sizeof(added) / sizeof(added[0]); w++) {
			sum[added[w]] += c[added[w]];
		}
		sum[CW_C_M63] = (c[CW_C_M63] > sum[CW_C_M63]) ? c[CW_C_M63] : sum[CW_C_M63];
		sum[CW_C_M06] = (c[CW_C_M06] > sum[CW_C_M06]) ? c[CW_C_M06] : sum[CW_C_M06];
		if ((c[CW_C_T63] != CP_NOT_WAITED) && ((sum[CW_C_T63] == CP_NOT_WAITED) || (c[CW_C_T63] > sum[CW_C_T63]))) {
			sum[CW_C_T63] = c[CW_C_T63];
		}
	}
}

// The period and EMPTY's answer; each case on two rows (P0-P7 added up on two, d * for their eight delays): its delay, the sectors taken and what went wrong (b not
// whole, q not in order, t a wait ran out, g given up), then 0x63's WAITs (w answers, s sectors, m most in a row, t
// most ticks), 0x06's (w, m) and the emptying 0x62's (w); the first WAIT to each, with its case.
static void
_page(void)
{
	char t1[CD_PROBE_NUMBER_TEXT];
	char t2[CD_PROBE_NUMBER_TEXT];
	char t3[CD_PROBE_NUMBER_TEXT];
	char name[NAME_TEXT];

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION);
	dbgio_printf("\x1b[2;1HSAROO %04lX CTRL %04lX init %ld", _record[CP_W_SAROO_ID], _record[CP_W_SAROO_CTRL],
	    (long)(int32_t)_record[CP_W_INIT]);
	dbgio_printf("\x1b[3;1HPAT.BIN FAD %06lX size %lu", _record[CP_W_FAD], _record[CP_W_SIZE]);
	dbgio_printf("\x1b[4;1Hper %s %s-%s empty %04lX h%04lX", cp_nt(_record[CW_W_PERIOD], t1),
	    cp_nt(_record[CW_W_PERIOD_MIN], t2), cp_nt(_record[CW_W_PERIOD_MAX], t3),
	    _record[CW_W_EMPTY + CW_A_CR], _record[CW_W_EMPTY + CW_A_HIRQ]);

	uint32_t row = CASE_FIRST_ROW;

	for (uint32_t k = 0; k < CW_CASES; k++) {
		const uint32_t *c = &_record[CW_W_CASE + k * CW_CASE_WORDS];
		uint32_t phases[CW_CASE_WORDS];

		if ((k > CW_CASE_PHASE) && (k < CW_CASE_PHASE + CW_PHASES)) {
			continue;
		}
		if (k == CW_CASE_PHASE) {
			_phases_sum(phases);
			c = phases;
			(void)strcpy(name, "P0-7");
		} else {
			_case_name(k, name);
		}
		dbgio_printf("\x1b[%lu;1H%-4s d %s n %lu b%lu q%lu t%lu g%lu", (unsigned long)row, name,
		    (k == CW_CASE_PHASE) ? "*" : cp_nt(c[CW_C_DELAY], t1), c[CW_C_GOT], c[CW_C_BAD], c[CW_C_SEQ],
		    c[CW_C_TIMEOUTS], c[CW_C_GAVE_UP]);
		dbgio_printf("\x1b[%lu;1H 63 w%lu s%lu m%lu t%s 06 w%lu m%lu 62 w%lu", (unsigned long)(row + 1),
		    c[CW_C_W63], c[CW_C_N63], c[CW_C_M63], cp_nt(c[CW_C_T63], t2), c[CW_C_W06], c[CW_C_M06], c[CW_C_W62]);
		row += CASE_ROWS;
	}
	_first_row(FIRST63_ROW, "63", _first63_case, CW_C_FIRST63);
	_first_row(FIRST06_ROW, "06", _first06_case, CW_C_FIRST06);
}

void
main(void)
{
	cp_start(_record, VERSION);

	for (uint32_t k = 0; k < CW_CASES; k++) {
		_case_init(&_record[CW_W_CASE + k * CW_CASE_WORDS]);
	}
	for (uint32_t w = 0; w < CW_ANSWER_WORDS; w++) {
		_record[CW_W_EMPTY + w] = CP_NOT_WAITED;
	}
	_record[CW_W_PERIOD] = CP_NOT_WAITED;
	_record[CW_W_PERIOD_MIN] = CP_NOT_WAITED;
	_record[CW_W_PERIOD_MAX] = CP_NOT_WAITED;

	if (_record[CP_W_FAD] != 0) {
		const uint32_t fad = _record[CP_W_FAD];

		cp_between();
		_empty();
		cp_between();
		_after_play(&_record[CW_W_CASE + CW_CASE_END * CW_CASE_WORDS], CW_CASE_END, fad, true);
		cp_between();
		_after_play(&_record[CW_W_CASE + CW_CASE_PEND * CW_CASE_WORDS], CW_CASE_PEND, fad, false);
		cp_between();
		_poll(&_record[CW_W_CASE + CW_CASE_POLL * CW_CASE_WORDS], CW_CASE_POLL, fad);
		cp_between();
		_period(fad);
		_phases(fad);
		cp_between();
		_paced(&_record[CW_W_CASE + CW_CASE_B2 * CW_CASE_WORDS], CW_CASE_B2, fad, CW_PAIR, false);
		cp_between();
		_paced(&_record[CW_W_CASE + CW_CASE_R1 * CW_CASE_WORDS], CW_CASE_R1, fad, CW_SINGLE, true);
		cp_between();
		_paced(&_record[CW_W_CASE + CW_CASE_R2 * CW_CASE_WORDS], CW_CASE_R2, fad, CW_PAIR, true);
		cp_between();
		_burst_after_end(&_record[CW_W_CASE + CW_CASE_BE * CW_CASE_WORDS], CW_CASE_BE, fad);
		cp_between();
	}
	_record[CW_W_DONE] = CP_DONE;

	cp_finish(_record, CW_RECORD_WORDS, _page);
}
