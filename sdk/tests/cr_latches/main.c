/**
 *    Name:         main.c
 *    Description:  The CD block's CR1-CR4 latches and address decode, asked of the console's own CD block (#234): with
 *                  SAROO in the slot it hands the A-bus back to the console's block as SAROO's firmware does, then
 *                  runs #234's three rows (a host write to CR1, #232's race, the decode) and shows each value on the
 *                  screen. It writes what it read to VDP2 VRAM, which sdk/tests/cr_latches.py reads. With no SAROO
 *                  (the native) it leaves the block as it is and says so.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The registers, SAROO's switch, the rows and the record are in cr_latches_test.h. The disc judges nothing: what
 *    the console answers is what #234 asks, and its answers go to docs/decisions.md and emu/tests/cd/cr_latches.cpp.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cr_latches_test.h"

#define VERSION			"cr_latches 0.1.0 (#234)"

#define REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define REG32(off)		(*(volatile uint32_t *)CD_BLOCK(off))
#define SAROO_ID		(*(volatile uint16_t *)CR_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CR_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CR_RECORD_OFFSET))

// The record, kept in work RAM while the rows run and copied to VDP2 VRAM at the end, as sh2_cache's.
static uint32_t _record[CR_RECORD_WORDS];

// The address errors the misaligned writes take (vector 9). The handler only counts: the SH-2 stacks the PC of the
// first instruction the error kept from running (#161's disc, docs/decisions.md), so RTE goes on from there.
static volatile uint32_t _address_errors;

static void __interrupt_handler
_address_error(void)
{
	_address_errors++;
}

// Fields counted by the VDP2's vertical blank's start: a wait that needs no interrupt and runs the same on the console
// and on the emulators.
typedef struct {
	uint32_t fields;
	bool in_vblank;
} field_clock_t;

static void
_field_clock_start(field_clock_t *clock)
{
	clock->fields = 0;
	clock->in_vblank = vdp2_tvmd_vblank_in();
}

static void
_field_clock_poll(field_clock_t *clock)
{
	const bool in_vblank = vdp2_tvmd_vblank_in();

	if (in_vblank && !clock->in_vblank) {
		clock->fields++;
	}
	clock->in_vblank = in_vblank;
}

// Fields until HIRQ has one of bits, or CR_TIMEOUT after limit fields.
static uint32_t
_hirq_wait(uint16_t bits, uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((REG16(CR_HIRQ) & bits) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CR_TIMEOUT;
		}
	}
	return clock.fields;
}

// HIRQ's bits written 0 are cleared, the rest kept (cr_latches_test.h).
static void
_hirq_clear(uint16_t bits)
{
	REG16(CR_HIRQ) = (uint16_t)~bits;
}

static void
_cr_read(volatile uint32_t *cr)
{
	cr[0] = REG16(CR_CR1);
	cr[1] = REG16(CR_CR2);
	cr[2] = REG16(CR_CR3);
	cr[3] = REG16(CR_CR4);
}

// SAROO's switch to the console's block (cr_latches_test.h): SS_CTRL with SAROO_EN cleared, CDON, then the wait for
// CR1's drive status. Janus marks smpc_smc_cdon_call "do not use": a program shouldn't turn the block on itself, and
// this disc must, as SAROO's firmware does.
static void
_saroo_switch(void)
{
	const uint16_t id = SAROO_ID;

	_record[CR_W_SAROO_ID] = id;
	if (id != CR_SAROO_ID) {
		_record[CR_W_PATH] = CR_PATH_NATIVE;
		_record[CR_W_ON_FIELDS] = CR_NOT_WAITED;
		return;
	}

	_record[CR_W_PATH] = CR_PATH_SAROO;

	const uint16_t ctrl = SAROO_CTRL;

	_record[CR_W_CTRL_BEFORE] = ctrl;
	SAROO_CTRL = ctrl & (uint16_t)~CR_SAROO_EN;
	_record[CR_W_CTRL_AFTER] = SAROO_CTRL;
	smpc_smc_cdon_call();

	field_clock_t clock;
	uint16_t cr1;

	_field_clock_start(&clock);
	while ((((cr1 = REG16(CR_CR1)) >> CR_STATUS_SHIFT) & CR_STATUS_DRIVE_MASK) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= CR_ON_WAIT_FIELDS) {
			break;
		}
	}
	_record[CR_W_ON_FIELDS] = (clock.fields >= CR_ON_WAIT_FIELDS) ? CR_TIMEOUT : clock.fields;
	_record[CR_W_ON_CR1] = cr1;
}

// Row 1: the host's write to CR1 read back.
static void
_row_host_write(void)
{
	_cr_read(&_record[CR_W_R1_BEFORE]);
	REG16(CR_CR1) = CR_HOST_PATTERN;
	_record[CR_W_R1_AFTER] = REG16(CR_CR1);
}

// Row 2: #232's race. Row 1 read CR4, so the block's periodic reports go on (Mednafen's cdb.c writes one only after
// the host read the last response's CR4) and the one SCDQ marks lands between CR3 and CR4.
static void
_row_race(void)
{
	_record[CR_W_R2_READY] = _hirq_wait(CR_HIRQ_CMOK, CR_HIRQ_WAIT_FIELDS);
	_hirq_clear(CR_HIRQ_CMOK | CR_HIRQ_SCDQ);
	REG16(CR_CR1) = CR_CMD_GET_HW_INFO;
	REG16(CR_CR2) = 0;
	REG16(CR_CR3) = 0;
	_record[CR_W_R2_SCDQ] = _hirq_wait(CR_HIRQ_SCDQ, CR_HIRQ_WAIT_FIELDS);
	REG16(CR_CR4) = 0;
	_record[CR_W_R2_CMOK] = _hirq_wait(CR_HIRQ_CMOK, CR_HIRQ_WAIT_FIELDS);
	_cr_read(&_record[CR_W_R2_CR]);
}

// A fresh Get Hardware Info before the decode's reads, so CR1-CR4 hold its answer. CR4 is not read here: the block
// sends no report until it is.
static void
_fresh_answer(void)
{
	(void)_hirq_wait(CR_HIRQ_CMOK, CR_HIRQ_WAIT_FIELDS);
	_hirq_clear(CR_HIRQ_CMOK);
	REG16(CR_CR1) = CR_CMD_GET_HW_INFO;
	REG16(CR_CR2) = 0;
	REG16(CR_CR3) = 0;
	REG16(CR_CR4) = 0;
	_record[CR_W_R3_FRESH] = _hirq_wait(CR_HIRQ_CMOK, CR_HIRQ_WAIT_FIELDS);
}

// The two misaligned writes, in assembly so that the compiler neither splits nor moves them; the NOPs are the
// instructions the late address error lets run (#161) before RTE comes back.
static inline void __always_inline
_write_long(uint32_t address, uint32_t value)
{
	__asm__ volatile (
		"mov.l	%[v], @%[a]\n\t"
		"nop\n\t"
		"nop"
		:
		: [v] "r" (value), [a] "r" (address)
		: "memory");
}

static inline void __always_inline
_write_word(uint32_t address, uint16_t value)
{
	__asm__ volatile (
		"mov.w	%[v], @%[a]\n\t"
		"nop\n\t"
		"nop"
		:
		: [v] "r" (value), [a] "r" (address)
		: "memory");
}

// A read row: the access, and the register its A5-A2 name read before and after it, until the two agree.
static void
_access_read(uint32_t a, uint32_t off, uint32_t ref_off, bool longword)
{
	volatile uint32_t * const rec = &_record[CR_W_ACC + CR_ACCESS_WORDS * a];
	const uint32_t errors = _address_errors;
	uint32_t tries = 0;
	uint32_t value;
	uint16_t before;
	uint16_t after;

	do {
		tries++;
		before = REG16(ref_off);
		value = longword ? REG32(off) : REG16(off);
		after = REG16(ref_off);
	} while ((before != after) && (tries <= CR_READ_TRIES));

	rec[CR_A_VALUE] = value;
	rec[CR_A_REF] = before;
	rec[CR_A_TRIES] = tries;
	_cr_read(&rec[CR_A_CR]);
	rec[CR_A_HIRQ] = REG16(CR_HIRQ);
	rec[CR_A_ERRORS] = _address_errors - errors;
}

// A write row: Get CD Status in CR1-CR3, CMOK cleared, the write, and CMOK looked for again.
static void
_access_write(uint32_t a, uint32_t off, uint32_t value, bool longword)
{
	volatile uint32_t * const rec = &_record[CR_W_ACC + CR_ACCESS_WORDS * a];

	(void)_hirq_wait(CR_HIRQ_CMOK, CR_WRITE_WAIT_FIELDS);
	REG16(CR_CR1) = CR_CMD_GET_STATUS;
	REG16(CR_CR2) = 0;
	REG16(CR_CR3) = 0;
	_hirq_clear(CR_HIRQ_CMOK);

	const uint32_t errors = _address_errors;

	if (longword) {
		_write_long(CD_BLOCK(off), value);
	} else {
		_write_word(CD_BLOCK(off), (uint16_t)value);
	}
	rec[CR_A_ERRORS] = _address_errors - errors;
	rec[CR_A_VALUE] = value;
	rec[CR_A_REF] = _hirq_wait(CR_HIRQ_CMOK, CR_WRITE_WAIT_FIELDS);
	rec[CR_A_TRIES] = 1;
	_cr_read(&rec[CR_A_CR]);
	rec[CR_A_HIRQ] = REG16(CR_HIRQ);
}

// Row 3: the decode, in #234's order.
static void
_row_decode(void)
{
	_fresh_answer();
	_access_read(CR_ACC_W1A, CR_ACC_W1A_OFF, CR_CR1, false);
	_access_read(CR_ACC_W1E, CR_ACC_W1E_OFF, CR_CR2, false);
	_access_read(CR_ACC_W26, CR_ACC_W26_OFF, CR_CR4, false);
	_access_read(CR_ACC_L18, CR_ACC_L18_OFF, CR_CR1, true);
	_access_write(CR_ACC_L27, CR_ACC_L27_OFF, CR_ACC_L27_VALUE, true);
	_access_write(CR_ACC_W25, CR_ACC_W25_OFF, CR_ACC_W25_VALUE, false);
}

// The screen, for a console: the console's cursor escape, ESC [ row ; col H, as in the hello sample. AT() takes
// literal numbers only: a computed row goes through %u.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define FIRST_ACCESS_ROW	12
#define ACCESS_LINES		2

// The back screen: blue while the rows run, grey when they are done. Not green or red: the disc judges nothing.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 8, 8, 8)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

#define WORD_MASK		0xFFFFUL
#define HALF_SHIFT		16

static const char * const _access_names[CR_ACCESSES] = {
	[CR_ACC_W1A] = "w rd 2589001A",
	[CR_ACC_W1E] = "w rd 2589001E",
	[CR_ACC_W26] = "w rd 25890026",
	[CR_ACC_L18] = "l rd 25890018",
	[CR_ACC_L27] = "l wr 25890027",
	[CR_ACC_W25] = "w wr 25890025"
};

static const char * const _access_refs[CR_ACCESSES] = {
	[CR_ACC_W1A] = "CR1",
	[CR_ACC_W1E] = "CR2",
	[CR_ACC_W26] = "CR4",
	[CR_ACC_L18] = "CR1",
	[CR_ACC_L27] = "CR4",
	[CR_ACC_W25] = "CR4"
};

// A 16-bit value against the register A5-A2 name: '=' the same, '0' zero, '?' neither.
static char
_mark(uint32_t value, uint32_t ref)
{
	if (value == ref) {
		return '=';
	}
	return (value == 0) ? '0' : '?';
}

// Fields as FIELDS_DIGITS digits, "---" for a timeout and "   " for a wait not run. The longest wait,
// CR_ON_WAIT_FIELDS, fits in them.
#define FIELDS_DIGITS		3
#define FIELDS_SHOWN_MAX	999
#define DECIMAL_BASE		10

_Static_assert(CR_ON_WAIT_FIELDS <= FIELDS_SHOWN_MAX, "the SAROO wait doesn't fit in the screen's digits");

static const char *
_fields_text(uint32_t fields, char text[FIELDS_DIGITS + 1])
{
	if (fields == CR_TIMEOUT) {
		return "---";
	}
	if (fields == CR_NOT_WAITED) {
		return "   ";
	}

	uint32_t f = (fields > FIELDS_SHOWN_MAX) ? FIELDS_SHOWN_MAX : fields;

	for (uint32_t i = FIELDS_DIGITS; i-- > 0; ) {
		text[i] = (char)('0' + f % DECIMAL_BASE);
		f /= DECIMAL_BASE;
	}
	text[FIELDS_DIGITS] = '\0';
	return text;
}

static const char *
_row1_verdict(void)
{
	const uint32_t after = _record[CR_W_R1_AFTER];

	if (after == CR_HOST_PATTERN) {
		return "1 set";
	}
	return (after == _record[CR_W_R1_BEFORE]) ? "2 sets" : "?";
}

static const char *
_row2_verdict(void)
{
	const uint32_t status = (_record[CR_W_R2_CR] >> CR_STATUS_SHIFT) & CR_STATUS_REJECT;

	if (status == CR_STATUS_REJECT) {
		return "reject";
	}
	return ((status & CR_STATUS_PERIODIC) != 0) ? "report" : "answer";
}

static void
_page(void)
{
	char t1[FIELDS_DIGITS + 1];
	char t2[FIELDS_DIGITS + 1];
	char t3[FIELDS_DIGITS + 1];
	const char *f1;
	const char *f2;
	const char *f3;

	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	if (_record[CR_W_PATH] == CR_PATH_SAROO) {
		f1 = _fields_text(_record[CR_W_ON_FIELDS], t1);
		dbgio_printf(AT(2, 1) "SAROO %04lX: CTRL %04lX>%04lX CDON",
		    _record[CR_W_SAROO_ID], _record[CR_W_CTRL_BEFORE], _record[CR_W_CTRL_AFTER]);
		dbgio_printf(AT(3, 1) " status in %s fields, CR1 %04lX", f1, _record[CR_W_ON_CR1]);
	} else {
		dbgio_printf(AT(2, 1) "no SAROO (ID %04lX): the CD block", _record[CR_W_SAROO_ID]);
		dbgio_printf(AT(3, 1) " as it was, no switch");
	}

	dbgio_printf(AT(4, 1) "1 CR1-4 %04lX %04lX %04lX %04lX", _record[CR_W_R1_BEFORE], _record[CR_W_R1_BEFORE + 1],
	    _record[CR_W_R1_BEFORE + 2], _record[CR_W_R1_BEFORE + 3]);
	dbgio_printf(AT(5, 1) "  wrote %04X, CR1 %04lX: %s", CR_HOST_PATTERN, _record[CR_W_R1_AFTER], _row1_verdict());

	f1 = _fields_text(_record[CR_W_R2_READY], t1);
	f2 = _fields_text(_record[CR_W_R2_SCDQ], t2);
	f3 = _fields_text(_record[CR_W_R2_CMOK], t3);
	dbgio_printf(AT(6, 1) "2 ready %s SCDQ %s CMOK %s", f1, f2, f3);
	dbgio_printf(AT(7, 1) "  CR1-4 %04lX %04lX %04lX %04lX %s", _record[CR_W_R2_CR], _record[CR_W_R2_CR + 1],
	    _record[CR_W_R2_CR + 2], _record[CR_W_R2_CR + 3], _row2_verdict());

	f1 = _fields_text(_record[CR_W_R3_FRESH], t1);
	dbgio_printf(AT(9, 1) "3 fresh HW info: CMOK %s fields", f1);
	dbgio_printf(AT(10, 1) "  access        value    by A5-A2");
	dbgio_printf(AT(11, 1) "  CR1  CR2  CR3  CR4  HIRQ  AE try");

	for (uint32_t a = 0; a < CR_ACCESSES; a++) {
		const uint32_t * const rec = &_record[CR_W_ACC + CR_ACCESS_WORDS * a];
		const uint32_t line = FIRST_ACCESS_ROW + ACCESS_LINES * a;
		const bool write = (a == CR_ACC_L27) || (a == CR_ACC_W25);

		if (write) {
			f1 = _fields_text(rec[CR_A_REF], t1);
			dbgio_printf("\x1b[%lu;1H%s %08lX CMOK %s %s", line, _access_names[a], rec[CR_A_VALUE], f1,
			    ((rec[CR_A_HIRQ] & CR_HIRQ_CMOK) != 0) ? "cmd" : "none");
		} else if (a == CR_ACC_L18) {
			dbgio_printf("\x1b[%lu;1H%s %08lX %s %04lX %c%c", line, _access_names[a], rec[CR_A_VALUE],
			    _access_refs[a], rec[CR_A_REF], _mark(rec[CR_A_VALUE] >> HALF_SHIFT, rec[CR_A_REF]),
			    _mark(rec[CR_A_VALUE] & WORD_MASK, rec[CR_A_REF]));
		} else {
			dbgio_printf("\x1b[%lu;1H%s     %04lX %s %04lX %c", line, _access_names[a], rec[CR_A_VALUE],
			    _access_refs[a], rec[CR_A_REF], _mark(rec[CR_A_VALUE], rec[CR_A_REF]));
		}
		dbgio_printf("\x1b[%lu;1H  %04lX %04lX %04lX %04lX %04lX %3lu %lu", line + 1, rec[CR_A_CR], rec[CR_A_CR + 1],
		    rec[CR_A_CR + 2], rec[CR_A_CR + 3], rec[CR_A_HIRQ], rec[CR_A_ERRORS], rec[CR_A_TRIES]);
	}

	dbgio_printf(AT(25, 1) "= same as the register, 0 zero, ? other");
	dbgio_printf(AT(27, 1) "complete! page 1 of 1");
}

void
main(void)
{
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR, _address_error);

	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set and reads 1 with it
	// cleared (ST-058-R2, TVSTAT), so the field clock counts nothing until user_init's display reaches the VDP2.
	vdp2_sync();
	vdp2_sync_wait();

	_saroo_switch();
	_row_host_write();
	_row_race();
	_row_decode();
	_record[CR_W_DONE] = CR_DONE;

	for (uint32_t w = 0; w < CR_RECORD_WORDS; w++) {
		RECORD[w] = _record[w];
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

	// The screen comes after the rows and the record, as sh2_cache's: its text is in bank B1, away from the record in
	// B0.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
