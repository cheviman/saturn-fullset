/**
 *    Name:         main.c
 *    Description:  The CD block's conformance cases (cheviman/saturn-chevoz#208) run on the CD block of the machine the
 *                  disc runs on, through its host registers, as chevoz's tests/cd/conformance.cpp runs them on the
 *                  native. The cases are chevoz's, compiled in by make_cases.py.
 *
 *                  The disc in the drive is one of the cases' images (make_cases.py images), chosen with the pad: the
 *                  program is in work RAM, so the disc can be changed once it shows the menu. UP and DOWN choose, A
 *                  runs the cases of that image; the others are counted as skipped. A case starts by releasing the CD
 *                  block anew (SMPC CDOFF, CDON), which stands for the console just switched on. Cases that need a
 *                  hand at the tray are skipped. Interrupts are masked while a case runs.
 *
 *                  Verdicts: a case fails on a wrong answer, HIRQ, word of data or an end never reached. A "within" or
 *                  "about" time is not judged on the screen: its page gives the measured cycles of the CD block's
 *                  20 MHz clock beside the expected range, "!" outside the runner's tolerance (the native runner's).
 *                  Every line goes to the SCI too. L and R turn the pages.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

typedef struct step {
	uint8_t op;
	uint16_t line;
	uint16_t count;
	uint32_t first;
} step_t;

typedef struct case_desc {
	const char *name;
	uint8_t disc;
	uint8_t start;
	// 0: not a control; 1: must pass; 2: must fail
	uint8_t control;
	uint8_t timed;
	uint8_t hands;
	uint16_t steps;
	uint16_t first;
} case_t;

#include "cases.h"

#define VERSION			"cd_conformance 0.1.0 (#208)"

// The host registers (spec/cdblock/interface.md 1) and SMPC's COMREG and SF (ST-169-R1 Figure 2.2).
#define DTR			(0x25818000UL)
#define DTR_MIRROR		(0x25898000UL)
#define HIRQ_ADDRESS		(0x25890008UL)
#define HIRQ_MASK_ADDRESS	(0x2589000CUL)
#define CR_ADDRESS(i)		(0x25890018UL + 4 * (i))
#define REG16(a)		(*(volatile uint16_t *)(a))
#define SMPC_COMREG		(*(volatile uint8_t *)0x2010001FUL)
#define SMPC_SF			(*(volatile uint8_t *)0x20100063UL)
#define SMPC_CDON		0x08
#define SMPC_CDOFF		0x09

// The CD block's clock, the unit of the cases' times, and the FRT's: clock / 32 at the 320 modes' 26.874 MHz (NTSC).
#define CD_HZ			20000000ULL
#define CPU_HZ			26874100ULL
#define FRT_DIVIDE		32ULL
#define LIMIT_CMOK		2000000UL
#define LIMIT_WAIT		100000000UL
#define LIMIT_BOOT		200000000UL
#define LIMIT_AUTH		500000000UL

#define SKIP_PATTERN		0x0000FFFFUL
#define RAW			2352
#define SECTORS_MAX		32
#define TIMES_MAX		64
#define WHY_SIZE		64
#define ROWS			27

typedef enum { RESULT_PASS, RESULT_FAIL, RESULT_SKIP_DISC, RESULT_SKIP_HANDS } result_t;

typedef struct time_row {
	uint16_t number;
	uint32_t got;
	uint32_t low;
	uint32_t high;
	bool outside;
} time_row_t;

static smpc_peripheral_digital_t _digital;
static uint8_t _results[CASE_COUNT];
static time_row_t _times[TIMES_MAX];
static uint32_t _time_count;
static uint32_t _disc;

// The running case.
static uint64_t _ticks;
static uint16_t _frt_last;
static uint64_t _sent;
static uint64_t _origin;
static uint64_t _measured;		// ticks
static uint16_t _answer[4];
static uint32_t _port;
static bool _long_held;
static uint16_t _long_low;
static char _why[WHY_SIZE];
static bool _failed;
static bool _aborted;
static uint16_t _raw[RAW / 2];

// ---------- Time ----------
static uint64_t
_now(void)
{
	const uint16_t count = cpu_frt_count_get();

	_ticks += (uint16_t)(count - _frt_last);
	_frt_last = count;

	return _ticks;
}

static uint64_t
_to_ticks(uint32_t cycles)
{
	return (uint64_t)cycles * CPU_HZ / (CD_HZ * FRT_DIVIDE);
}

static uint32_t
_to_cycles(uint64_t ticks)
{
	return (uint32_t)(ticks * CD_HZ * FRT_DIVIDE / CPU_HZ);
}

static void
_pause(uint32_t cycles)
{
	const uint64_t end = _now() + _to_ticks(cycles);

	while (_now() < end) {
	}
}

// ---------- Failures ----------
static void
_fail(uint32_t line, const char *what, uint32_t got, uint32_t want)
{
	if (!_failed) {
		(void)snprintf(_why, sizeof(_why), "line %lu %s %04lx want %04lx", (unsigned long)line, what,
		    (unsigned long)got, (unsigned long)want);
	}
	_failed = true;
}

static void
_abort(uint32_t line, const char *what, uint32_t got)
{
	_fail(line, what, got, 0);
	_aborted = true;
}

// ---------- The registers ----------
static void
_hirq_clear(uint16_t bits)
{
	REG16(HIRQ_ADDRESS) = (uint16_t)~bits;
}

static void
_cr_write(const uint16_t *words, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		REG16(CR_ADDRESS(i)) = words[i];
	}
}

static bool
_matches(uint32_t pattern, uint16_t value)
{
	return (value & (pattern >> 16)) == (pattern & 0xFFFF);
}

static void
_command(uint32_t line, const uint16_t *words, bool read)
{
	_hirq_clear(0x0001);
	_sent = _now();
	_cr_write(words, 4);

	const uint64_t limit = _to_ticks(LIMIT_CMOK);

	while ((REG16(HIRQ_ADDRESS) & 0x0001) == 0) {
		if ((_now() - _sent) >= limit) {
			_abort(line, "no CMOK", words[0]);
			return;
		}
	}
	_origin = _now();
	_measured = _origin - _sent;
	if (read) {
		for (uint32_t i = 0; i < 4; i++) {
			_answer[i] = REG16(CR_ADDRESS(i));
		}
	}
}

static void
_command4(uint32_t line, uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
	const uint16_t words[4] = { a, b, c, d };

	_command(line, words, true);
}

static void
_hirq_wait(uint32_t line, uint16_t bits, uint32_t cycles)
{
	const uint64_t from = _now();
	const uint64_t limit = _to_ticks(cycles);

	while ((REG16(HIRQ_ADDRESS) & bits) != bits) {
		if ((_now() - from) >= limit) {
			_abort(line, "HIRQ never", REG16(HIRQ_ADDRESS));
			return;
		}
	}
	_measured = _now() - _origin;
}

// CR1-CR4 as they read now against four patterns; a '----' register is not read.
static bool
_report(const uint32_t *patterns, uint32_t *bad)
{
	bool ok = true;

	for (uint32_t i = 0; i < 4; i++) {
		if (patterns[i] == SKIP_PATTERN) {
			continue;
		}

		const uint16_t value = REG16(CR_ADDRESS(i));

		if (!_matches(patterns[i], value)) {
			*bad = value;
			ok = false;
		}
	}

	return ok;
}

static uint16_t
_data_read(void)
{
	if (_port == 1) {
		return REG16(DTR_MIRROR);
	}
	if (_port != 2) {
		return REG16(DTR);
	}
	if (_long_held) {
		_long_held = false;
		return _long_low;
	}

	const uint32_t value = *(volatile uint32_t *)DTR;

	_long_low = (uint16_t)value;
	_long_held = true;

	return (uint16_t)(value >> 16);
}

// ---------- The sectors ----------
static uint8_t
_bcd(uint32_t v)
{
	return (uint8_t)(((v / 10) << 4) | (v % 10));
}

// conformance.cpp's rawSector, with the four bytes a mode 1 put gives as the first of its user data.
static void
_sector_make(uint32_t fad, uint32_t mode, const uint32_t *sub)
{
	uint8_t * const s = (uint8_t *)_raw;

	(void)memset(s, 0, RAW);
	for (uint32_t i = 1; i <= 10; i++) {
		s[i] = 0xFF;
	}
	s[12] = _bcd(fad / 4500);
	s[13] = _bcd((fad / 75) % 60);
	s[14] = _bcd(fad % 75);
	s[15] = (uint8_t)mode;

	const uint32_t user = (mode == 2) ? 24 : 16;
	const uint32_t size = (mode == 2) ? 2324 : 2048;

	for (uint32_t i = 0; i < size; i++) {
		s[user + i] = (uint8_t)(fad * 7 + i);
	}
	if (sub != NULL) {
		for (uint32_t i = 0; i < 4; i++) {
			s[16 + i] = (uint8_t)sub[i];
			if (mode == 2) {
				s[20 + i] = (uint8_t)sub[i];
			}
		}
	}
}

// What a get of _raw sends at a get length (spec/cdblock/buffer.md, "Sector layout"): the first word and the count.
static void
_sector_window(uint32_t length, uint32_t *first, uint32_t *words)
{
	const uint8_t * const s = (const uint8_t *)_raw;
	uint32_t from = 0;
	uint32_t bytes = RAW;

	if (length == 0) {
		from = (s[15] == 1) ? 16 : 24;
		bytes = ((s[15] == 2) && ((s[18] & 0x20) != 0)) ? 2324 : 2048;
	} else if (length == 1) {
		from = 16;
		bytes = 2336;
	} else if (length == 2) {
		from = 12;
		bytes = 2340;
	}
	*first = from / 2;
	*words = bytes / 2;
}

static void
_sector_compare(uint32_t line, uint32_t length)
{
	uint32_t first;
	uint32_t words;
	uint32_t wrong = 0;
	uint16_t got = 0;
	uint16_t want = 0;

	_sector_window(length, &first, &words);
	for (uint32_t i = 0; i < words; i++) {
		const uint16_t value = _data_read();

		if ((value != _raw[first + i]) && (wrong++ == 0)) {
			got = value;
			want = _raw[first + i];
		}
	}
	if (wrong != 0) {
		_fail(line, "sector", got, want);
	}
}

// A put of whole raw sectors through a filter (buffer.md 0x64 at put length 3): _raw made anew for each.
static void
_sectors_put(uint32_t line, uint32_t filter, uint32_t fad, uint32_t count, uint32_t mode, const uint32_t *sub)
{
	_command4(line, 0x60FF, 0x0300, 0, 0);
	_hirq_clear(0x0002);
	_command4(line, 0x6400, 0, (uint16_t)(filter << 8), (uint16_t)count);
	if (((_answer[0] >> 8) == 0xFF) || ((_answer[0] & 0x8000) != 0)) {
		_abort(line, "put refused", _answer[0]);
		return;
	}
	_hirq_wait(line, 0x0002, LIMIT_WAIT);
	for (uint32_t n = 0; (n < count) && !_aborted; n++) {
		_sector_make(fad + n, mode, sub);
		for (uint32_t i = 0; i < RAW / 2; i++) {
			REG16(DTR) = _raw[i];
		}
	}
	_hirq_clear(0x0080);
	_command4(line, 0x0600, 0, 0, 0);
	_hirq_wait(line, 0x0080, LIMIT_WAIT);
}

// ---------- A case's start ----------
static void
_smpc(uint32_t line, uint8_t command)
{
	const uint64_t from = _now();
	const uint64_t limit = _to_ticks(LIMIT_WAIT);

	while ((SMPC_SF & 0x01) != 0) {
		if ((_now() - from) >= limit) {
			_abort(line, "SF stuck", command);
			return;
		}
	}
	SMPC_SF = 0x01;
	SMPC_COMREG = command;
}

static void
_release(void)
{
	_smpc(0, SMPC_CDOFF);
	_smpc(0, SMPC_CDON);
	_origin = _sent = _now();
}

// The setup's wait for a drive paused at frame 150: Get CD Status until it answers so.
static void
_paused_wait(void)
{
	const uint64_t from = _now();
	const uint64_t limit = _to_ticks(LIMIT_BOOT);

	while (!_aborted) {
		// CDON may take longer than a command's limit: CMOK missing is waited out here.
		_command4(0, 0, 0, 0, 0);
		if (((_answer[0] >> 8) == 0x01) && ((_answer[2] & 0xFF) == 0x00) && (_answer[3] == 0x0096)) {
			return;
		}
		if ((_now() - from) >= limit) {
			_abort(0, "never paused", _answer[0]);
			return;
		}
		_pause(CD_HZ / 200);
	}
}

static void
_start(const case_t *c)
{
	_release();
	if (c->start == START_CDON) {
		return;
	}
	if ((c->start == START_BOOT) || (c->start == START_POWER)) {
		if (c->start == START_BOOT) {
			_hirq_clear(0xFFFF);
			_hirq_wait(0, 0x0001, LIMIT_BOOT);
		}
		return;
	}
	// ready and auth: the release takes the block a while before it answers.
	_hirq_clear(0xFFFF);
	_hirq_wait(0, 0x0001, LIMIT_BOOT);
	_paused_wait();
	if (c->start == START_AUTH) {
		_hirq_clear(0x0200);
		_command4(0, 0xE000, 0, 0, 0);
		_hirq_wait(0, 0x0200, LIMIT_AUTH);
		_paused_wait();
	}
}

// ---------- A step ----------
static void
_time_add(uint32_t number, uint32_t got, uint32_t low, uint32_t high, bool outside)
{
	if (_time_count < TIMES_MAX) {
		_times[_time_count++] = (time_row_t){ (uint16_t)number, got, low, high, outside };
	}
	printf("cd_conformance: time %lu got %lu want %lu %lu%s\n", (unsigned long)number, (unsigned long)got,
	    (unsigned long)low, (unsigned long)high, outside ? " OUTSIDE" : "");
}

static void
_step(uint32_t number, const step_t *step)
{
	const uint32_t * const v = &_values[step->first];
	const uint32_t line = step->line;

	switch (step->op) {
	case OP_CMD:
	case OP_CMDHOLD:
	case OP_SEL:
	case OP_SEND:
	case OP_SEND3: {
		const uint16_t words[4] = { (uint16_t)v[0], (uint16_t)v[1], (uint16_t)v[2],
		    (uint16_t)((step->count > 3) ? v[3] : 0) };

		if (step->op == OP_SEND) {
			_sent = _now();
			_cr_write(words, 4);
		} else if (step->op == OP_SEND3) {
			_cr_write(words, 3);
		} else if (step->op == OP_SEL) {
			_hirq_clear(0x0040);
			_command(line, words, true);
			_hirq_wait(line, 0x0040, LIMIT_WAIT);
		} else {
			_command(line, words, step->op == OP_CMD);
		}
		break;
	}
	case OP_ANS:
		for (uint32_t i = 0; i < 4; i++) {
			if (!_matches(v[i], _answer[i])) {
				_fail(line, "answer", _answer[i], v[i] & 0xFFFF);
			}
		}
		break;
	case OP_PEEK: {
		uint32_t bad = 0;

		if (!_report(v, &bad)) {
			_fail(line, "CR", bad, 0);
		}
		break;
	}
	case OP_WAITREPORT:
	case OP_AVOID: {
		const bool avoid = (step->op == OP_AVOID);
		const uint32_t * const patterns = avoid ? &v[1] : v;
		const uint64_t from = _now();
		const uint64_t limit = _to_ticks(avoid ? v[5] : v[4]);
		uint32_t bad = 0;
		bool seen = false;

		while (true) {
			if (_report(patterns, &bad)) {
				seen = true;
				break;
			}
			if (avoid && ((REG16(HIRQ_ADDRESS) & v[0]) == v[0])) {
				break;
			}
			if ((_now() - from) >= limit) {
				_abort(line, avoid ? "HIRQ never" : "no report", bad);
				return;
			}
		}
		if (avoid && seen) {
			_fail(line, "seen", v[1] & 0xFFFF, 0);
		}
		_measured = _now() - _origin;
		break;
	}
	case OP_HIRQ: {
		const uint16_t value = REG16(HIRQ_ADDRESS);

		if (((value & v[0]) != v[0]) || ((value & v[1]) != 0)) {
			_fail(line, "HIRQ", value, v[0]);
		}
		break;
	}
	case OP_CLEAR:
		_hirq_clear((uint16_t)v[0]);
		break;
	case OP_WAITHIRQ:
		_hirq_wait(line, (uint16_t)v[0], v[1]);
		break;
	case OP_WITHIN:
	case OP_ABOUT: {
		// The native runner's tolerance: 4% or 10%, its step (1/500 of the wait, 2 to 2000 cycles), and a tick.
		const uint32_t got = _to_cycles(_measured);
		const uint32_t percent = (step->op == OP_WITHIN) ? 4 : 10;
		uint32_t slack = got / 500;

		slack = (slack < 2) ? 2 : ((slack > 2000) ? 2000 : slack);
		slack += _to_cycles(1);

		const uint32_t low = (uint32_t)((uint64_t)v[0] * (100 - percent) / 100);
		const uint32_t high = (uint32_t)((uint64_t)v[1] * (100 + percent) / 100);

		_time_add(number, got, v[0], v[1], ((got + slack) < low) || (got > (high + slack)));
		break;
	}
	case OP_MARK:
		_origin = _now();
		break;
	case OP_FROMCMD:
		_origin = _sent;
		break;
	case OP_WAIT:
		_pause(v[0]);
		break;
	case OP_MASK:
		REG16(HIRQ_MASK_ADDRESS) = (uint16_t)v[0];
		break;
	case OP_MASKIS:
		if (REG16(HIRQ_MASK_ADDRESS) != v[0]) {
			_fail(line, "mask", REG16(HIRQ_MASK_ADDRESS), v[0]);
		}
		break;
	case OP_PORT:
		_port = v[0];
		break;
	case OP_READ: {
		uint32_t wrong = 0;
		uint16_t got = 0;
		uint16_t want = 0;

		for (uint32_t run = 0; run < step->count; run += 2) {
			for (uint32_t i = 0; i < v[run + 1]; i++) {
				const uint16_t value = _data_read();

				if ((value != v[run]) && (wrong++ == 0)) {
					got = value;
					want = (uint16_t)v[run];
				}
			}
		}
		if (wrong != 0) {
			_fail(line, "data", got, want);
		}
		break;
	}
	case OP_SKIP:
		for (uint32_t i = 0; i < v[0]; i++) {
			(void)_data_read();
		}
		break;
	case OP_WRITE:
		for (uint32_t i = 0; i < v[0]; i++) {
			REG16(DTR) = (uint16_t)v[1];
		}
		break;
	case OP_READSEC:
		// A sector of the disc: the data image's pattern (the case reads none of the file system's).
		_sector_make(v[0], 1, NULL);
		_sector_compare(line, v[1]);
		break;
	case OP_PUT:
		_sectors_put(line, v[0], v[1], 1, v[2], &v[3]);
		break;
	case OP_READPUT:
		_sector_make(v[0], v[2], &v[3]);
		_sector_compare(line, v[1]);
		break;
	case OP_PUTN:
		_sectors_put(line, v[0], v[1], v[2], 1, NULL);
		break;
	default:
		_abort(line, "directive", step->op);
		break;
	}
}

static result_t
_case_run(uint32_t index)
{
	const case_t * const c = &_cases[index];
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);

	_failed = false;
	_aborted = false;
	_why[0] = '\0';
	_port = 0;
	_long_held = false;
	(void)memset(_answer, 0, sizeof(_answer));
	_frt_last = cpu_frt_count_get();

	_start(c);
	for (uint32_t s = 0; (s < c->steps) && !_aborted; s++) {
		_step(index + 1, &_steps[c->first + s]);
	}

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return _failed ? RESULT_FAIL : RESULT_PASS;
}

// ---------- The screen ----------
static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_pad_read(void)
{
	vdp2_sync();
	vdp2_sync_wait();
	(void)smpc_peripheral_process();
	smpc_peripheral_digital_port(1, &_digital);
}

static const char * const _disc_names[] = { "data", "audio", "late", "xa", "saturn", "hdr15", "hdr16", "none" };

static void
_menu(void)
{
	uint32_t held = 0;

	while (true) {
		dbgio_printf("\x1b[H\x1b[2J" VERSION "\n\n%u cases. Put the image in the drive,\n"
		    "choose it (UP/DOWN) and press A:\n\n", (unsigned int)CASE_COUNT);
		for (uint32_t i = 0; i <= DISC_NONE; i++) {
			dbgio_printf("%s %s\n", (i == _disc) ? ">" : " ", _disc_names[i]);
		}
		_screen_show();
		_pad_read();

		const uint32_t now = (_digital.held.button.up ? 1 : 0) | (_digital.held.button.down ? 2 : 0) |
		    (_digital.held.button.a ? 4 : 0);
		const uint32_t pressed = now & ~held;

		held = now;
		if ((pressed & 1) != 0) {
			_disc = (_disc + DISC_NONE) % (DISC_NONE + 1);
		}
		if ((pressed & 2) != 0) {
			_disc = (_disc + 1) % (DISC_NONE + 1);
		}
		if ((pressed & 4) != 0) {
			return;
		}
	}
}

#define NUMBERS_A_ROW		9
#define NUMBER_ROWS		18
#define TIME_ROWS		22

static uint32_t _failing[CASE_COUNT];
static uint32_t _failing_count;
static uint32_t _passed;
static uint32_t _skipped_disc;
static uint32_t _skipped_hands;
static bool _controls_ok = true;

static uint32_t
_pages_fail(void)
{
	return (_failing_count == 0) ? 1 : ((_failing_count - 1) / (NUMBERS_A_ROW * NUMBER_ROWS)) + 1;
}

static void
_page_show(uint32_t page)
{
	const uint32_t fail_pages = _pages_fail();
	const uint32_t pages = fail_pages + ((_time_count + TIME_ROWS - 1) / TIME_ROWS);

	dbgio_printf("\x1b[H\x1b[2J" VERSION " %s\n", _disc_names[_disc]);
	dbgio_printf("pass %lu fail %lu  controls %s\n", (unsigned long)_passed, (unsigned long)_failing_count,
	    _controls_ok ? "OK" : "BAD");
	dbgio_printf("skipped: disc %lu hands %lu\n", (unsigned long)_skipped_disc, (unsigned long)_skipped_hands);
	dbgio_printf("page %lu/%lu (L R)\n", (unsigned long)(page + 1), (unsigned long)pages);

	if (page < fail_pages) {
		dbgio_printf("failing cases:\n");

		const uint32_t first = page * NUMBERS_A_ROW * NUMBER_ROWS;

		for (uint32_t i = first; (i < _failing_count) && (i < first + NUMBERS_A_ROW * NUMBER_ROWS); i++) {
			dbgio_printf("%3lu%s", (unsigned long)_failing[i], ((i % NUMBERS_A_ROW) == 8) ? "\n" : " ");
		}
	} else {
		dbgio_printf("case   measured     expected\n");

		const uint32_t first = (page - fail_pages) * TIME_ROWS;

		for (uint32_t i = first; (i < _time_count) && (i < first + TIME_ROWS); i++) {
			const time_row_t * const t = &_times[i];

			if (t->low == t->high) {
				dbgio_printf("%3u %10lu %10lu%s\n", t->number, (unsigned long)t->got,
				    (unsigned long)t->low, t->outside ? " !" : "");
			} else {
				dbgio_printf("%3u %10lu %lu-%lu%s\n", t->number, (unsigned long)t->got,
				    (unsigned long)t->low, (unsigned long)t->high, t->outside ? " !" : "");
			}
		}
	}
	_screen_show();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	smpc_peripheral_init();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	printf("cd_conformance: menu\n");
	_menu();

	for (uint32_t index = 0; index < CASE_COUNT; index++) {
		const case_t * const c = &_cases[index];
		result_t result;

		if (c->disc != _disc) {
			result = RESULT_SKIP_DISC;
			_skipped_disc++;
		} else if (c->hands) {
			result = RESULT_SKIP_HANDS;
			_skipped_hands++;
			printf("cd_conformance: SKIP %lu %s (hands)\n", (unsigned long)(index + 1), c->name);
		} else {
			dbgio_printf("\x1b[H\x1b[2J" VERSION "\n\ncase %lu of %u\n%s\n", (unsigned long)(index + 1),
			    (unsigned int)CASE_COUNT, c->name);
			_screen_show();
			result = _case_run(index);

			const bool ok = (result == RESULT_PASS);

			printf("cd_conformance: %s %lu %s %s\n", ok ? "PASS" : "FAIL", (unsigned long)(index + 1),
			    c->name, _why);
			if (c->control != 0) {
				_controls_ok = _controls_ok && (ok == (c->control == 1));
			} else if (ok) {
				_passed++;
			} else {
				_failing[_failing_count++] = index + 1;
			}
		}
		_results[index] = (uint8_t)result;
	}

	printf("cd_conformance: end pass %lu fail %lu disc %lu hands %lu controls %s\n", (unsigned long)_passed,
	    (unsigned long)_failing_count, (unsigned long)_skipped_disc, (unsigned long)_skipped_hands,
	    _controls_ok ? "OK" : "BAD");

	uint32_t page = 0;
	uint32_t held = 0;

	while (true) {
		const uint32_t pages = _pages_fail() + ((_time_count + TIME_ROWS - 1) / TIME_ROWS);

		_page_show(page);
		_pad_read();

		const uint32_t now = (_digital.held.button.l ? 1 : 0) | (_digital.held.button.r ? 2 : 0);
		const uint32_t pressed = now & ~held;

		held = now;
		if ((pressed & 1) != 0) {
			page = (page + pages - 1) % pages;
		}
		if ((pressed & 2) != 0) {
			page = (page + 1) % pages;
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
