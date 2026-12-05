/**
 *    Name:         main.c
 *    Description:  The SMPC's CDOFF and CDON asked of the console's own CD block (#280): with SAROO in the slot it
 *                  hands the A-bus back to the console's block as SAROO's firmware does, leaves a filter range and a
 *                  sector in the block, turns it off, looks at it held, turns it on, and shows what it kept. It writes
 *                  what it read to VDP2 VRAM, which sdk/tests/cd_onoff.py reads. With no SAROO (the native) it runs
 *                  the same steps on the block as it is.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The registers, the commands, the controls, the steps and the record are in cd_onoff_test.h. The disc judges only
 *    its controls (the line "ctl"): what the console's block answers is what #280 asks.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cd_onoff_test.h"

#define VERSION			"cd_onoff 0.1.0 (#280)"

#define REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define SAROO_ID		(*(volatile uint16_t *)CO_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CO_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CO_RECORD_OFFSET))

// SF's busy bit (ST-169-R1 section 2.2), and OREG31, the command a command ran (Table 2.2).
#define SMPC_SF_BUSY		0x01
#define OREG_ECHO		31
#define OREG_STATUS_1		10
#define OREG_STATUS_2		11

static uint32_t _record[CO_RECORD_WORDS];

// Fields counted by the VDP2's vertical blank's start, polled: no interrupt, the same on the console and the emulators.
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

static void
_fields_wait(uint32_t fields)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while (clock.fields < fields) {
		_field_clock_poll(&clock);
	}
}

// ------------------------------------------------------------------ the screen while the steps run

// The console's cursor escape, ESC [ row ; col H. AT() takes literal numbers only.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define STEP_ROW		21

// The step about to run, on the screen before it runs: a wait has a timeout, but an access the bus never ends can't,
// and a disc that hangs shows the step it hung in.
static void
_step(const char *what)
{
	dbgio_printf(AT(21, 1) "step %-34s", what);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// ------------------------------------------------------------------ the CD block

// Fields until HIRQ has one of bits, or CO_TIMEOUT after limit fields.
static uint32_t
_hirq_wait(uint16_t bits, uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((REG16(CO_HIRQ) & bits) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CO_TIMEOUT;
		}
	}
	return clock.fields;
}

// HIRQ's bits written 0 are cleared, the rest kept.
static void
_hirq_clear(uint16_t bits)
{
	REG16(CO_HIRQ) = (uint16_t)~bits;
}

static void
_cr_read(uint32_t *cr)
{
	cr[0] = REG16(CO_CR1);
	cr[1] = REG16(CO_CR2);
	cr[2] = REG16(CO_CR3);
	cr[3] = REG16(CO_CR4);
}

static void
_snapshot(uint32_t *snap)
{
	_cr_read(&snap[CO_N_CR]);
	snap[CO_N_HIRQ] = REG16(CO_HIRQ);
}

// A command: CMOK looked for first (the block takes one at a time), cleared, CR1-CR4 written, CMOK looked for again
// and CR1-CR4 read (CR4 last: the block's reports go on once it is read).
static void
_command(uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4, uint32_t limit)
{
	(void)_hirq_wait(CO_HIRQ_CMOK, limit);
	_hirq_clear(CO_HIRQ_CMOK);
	REG16(CO_CR1) = cr1;
	REG16(CO_CR2) = cr2;
	REG16(CO_CR3) = cr3;
	REG16(CO_CR4) = cr4;
	slot[CO_C_FIELDS] = _hirq_wait(CO_HIRQ_CMOK, limit);
	_cr_read(&slot[CO_C_CR]);
}

static void
_filter_set(uint32_t *slot, uint32_t fad)
{
	_command(slot, (uint16_t)(CO_CMD_SET_FILTER_RANGE | (fad >> 16)), (uint16_t)fad,
	    (uint16_t)((CO_FILTER << CO_OPERAND_SHIFT) | (CO_FILTER_RANGE >> 16)), (uint16_t)CO_FILTER_RANGE,
	    CO_CMD_WAIT_FIELDS);
}

static void
_filter_get(uint32_t *slot)
{
	_command(slot, CO_CMD_GET_FILTER_RANGE, 0, CO_FILTER << CO_OPERAND_SHIFT, 0, CO_CMD_WAIT_FIELDS);
}

static void
_buffer_size(uint32_t *slot)
{
	_command(slot, CO_CMD_GET_BUFFER_SIZE, 0, 0, 0, CO_CMD_WAIT_FIELDS);
}

static void
_sector_number(uint32_t *slot)
{
	_command(slot, CO_CMD_GET_SECTOR_NUMBER, 0, CO_PARTITION << CO_OPERAND_SHIFT, 0, CO_CMD_WAIT_FIELDS);
}

// One sector into filter 0 through DTR: Set Sector Length, Put Sector Data, DRDY, the words, End Data Transfer. The
// words are written only once DRDY came: a DTR the block isn't waiting on is not written to.
static void
_sector_put(void)
{
	_command(&_record[CO_W_A_LEN], CO_CMD_SET_SECTOR_LENGTH | CO_SECTOR_LENGTH_2048,
	    CO_SECTOR_LENGTH_2048 << CO_OPERAND_SHIFT, 0, 0, CO_CMD_WAIT_FIELDS);

	uint32_t * const put = &_record[CO_W_A_PUT];

	_command(put, CO_CMD_PUT_SECTOR_DATA, 0, CO_FILTER << CO_OPERAND_SHIFT, CO_PUT_SECTORS, CO_CMD_WAIT_FIELDS);
	put[CO_C_FIELDS] = (put[CO_C_FIELDS] == CO_TIMEOUT) ? CO_TIMEOUT
	    : _hirq_wait(CO_HIRQ_DRDY, CO_CMD_WAIT_FIELDS);
	if (put[CO_C_FIELDS] != CO_TIMEOUT) {
		for (uint32_t w = 0; w < CO_SECTOR_WORDS * CO_PUT_SECTORS; w++) {
			REG16(CO_DTR) = CO_SECTOR_MARK;
		}
	}
	_command(&_record[CO_W_A_END], CO_CMD_END_TRANSFER, 0, 0, 0, CO_CMD_WAIT_FIELDS);
}

static bool
_signature(void)
{
	return (REG16(CO_CR1) == CO_SIG_CR1) && (REG16(CO_CR2) == CO_SIG_CR2) && (REG16(CO_CR3) == CO_SIG_CR3) &&
	    (REG16(CO_CR4) == CO_SIG_CR4);
}

// Fields until CR1-CR4 hold the signature, or CO_TIMEOUT after limit fields.
static uint32_t
_signature_wait(uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while (!_signature()) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CO_TIMEOUT;
		}
	}
	return clock.fields;
}

// ------------------------------------------------------------------ the SMPC

// A command goes out after VBLANK-OUT (ST-169-R1 p.17): the SMPC's own tasks run for 300 us from VBLANK-IN.
static void
_command_window_wait(void)
{
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

// Fields until SF is 0, or CO_TIMEOUT.
static uint32_t
_sf_wait(void)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((MEMORY_READ(8, SMPC(SF)) & SMPC_SF_BUSY) != 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= CO_SMPC_WAIT_FIELDS) {
			return CO_TIMEOUT;
		}
	}
	return clock.fields;
}

// SF to 1, the parameters, the command, then SF falling (section 2.2). Fields SF took, or CO_TIMEOUT.
static uint32_t
_smpc_issue(uint8_t command, bool intback)
{
	_command_window_wait();
	if (_sf_wait() == CO_TIMEOUT) {
		return CO_TIMEOUT;
	}
	MEMORY_WRITE(8, SMPC(SF), SMPC_SF_BUSY);
	if (intback) {
		MEMORY_WRITE(8, IREG(0), CO_INTBACK_IREG0);
		MEMORY_WRITE(8, IREG(1), CO_INTBACK_IREG1);
		MEMORY_WRITE(8, IREG(2), CO_INTBACK_IREG2);
	}
	MEMORY_WRITE(8, SMPC(COMREG), command);
	return _sf_wait();
}

// An SMPC slot: the command (none when command_run is false), OREG31, then INTBACK's status bytes.
static void
_smpc(uint32_t *slot, uint8_t command, bool command_run)
{
	if (command_run) {
		slot[CO_S_SF] = _smpc_issue(command, false);
		slot[CO_S_OREG31] = MEMORY_READ(8, OREG(OREG_ECHO));
	} else {
		slot[CO_S_SF] = CO_NOT_WAITED;
		slot[CO_S_OREG31] = CO_NOT_WAITED;
	}
	slot[CO_S_INTBACK_SF] = _smpc_issue(CO_SMPC_INTBACK, true);
	slot[CO_S_OREG10] = MEMORY_READ(8, OREG(OREG_STATUS_1));
	slot[CO_S_OREG11] = MEMORY_READ(8, OREG(OREG_STATUS_2));
}

// ------------------------------------------------------------------ the steps

// SAROO's switch to the console's block (cd_onoff_test.h). Janus marks smpc_smc_cdon_call "do not use": a program
// shouldn't turn the block on itself, and this disc must.
static void
_step_start(void)
{
	_step("S: INTBACK");
	_smpc(&_record[CO_W_SMPC_START], 0, false);

	const uint16_t id = SAROO_ID;

	_record[CO_W_SAROO_ID] = id;
	if (id != CO_SAROO_ID) {
		_record[CO_W_PATH] = CO_PATH_NATIVE;
		_record[CO_W_ON_FIELDS] = CO_NOT_WAITED;
		_record[CO_W_SMPC_SWITCH + CO_S_SF] = CO_NOT_WAITED;
		return;
	}

	_record[CO_W_PATH] = CO_PATH_SAROO;
	_step("S: SAROO off, CDON");

	const uint16_t ctrl = SAROO_CTRL;

	_record[CO_W_CTRL_BEFORE] = ctrl;
	SAROO_CTRL = ctrl & (uint16_t)~CO_SAROO_EN;
	_record[CO_W_CTRL_AFTER] = SAROO_CTRL;
	_smpc(&_record[CO_W_SMPC_SWITCH], CO_SMPC_CDON, true);

	field_clock_t clock;
	uint16_t cr1;

	_field_clock_start(&clock);
	while ((((cr1 = REG16(CO_CR1)) >> CO_STATUS_SHIFT) & CO_STATUS_DRIVE_MASK) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= CO_ON_WAIT_FIELDS) {
			break;
		}
	}
	_record[CO_W_ON_FIELDS] = (clock.fields >= CO_ON_WAIT_FIELDS) ? CO_TIMEOUT : clock.fields;
	_record[CO_W_ON_CR1] = cr1;
}

static void
_step_on(void)
{
	_step("A: Get Hardware Info");
	_command(&_record[CO_W_A_HW], CO_CMD_GET_HW_INFO, 0, 0, 0, CO_CMD_WAIT_FIELDS);
	_step("A: filter 0 set, get");
	_filter_set(&_record[CO_W_A_FSET], CO_FILTER_FAD);
	_filter_get(&_record[CO_W_A_FGET]);
	_step("A: put a sector");
	_sector_put();
	_step("A: buffer size, sectors");
	_buffer_size(&_record[CO_W_A_BUF]);
	_sector_number(&_record[CO_W_A_SECN]);
}

static void
_step_off(void)
{
	_step("B: CDOFF, CR1-4 at once");
	_smpc(&_record[CO_W_SMPC_OFF], CO_SMPC_CDOFF, true);
	_snapshot(&_record[CO_W_B_NOW]);
	_step("B: CR1-4 held");
	_fields_wait(CO_HELD_FIELDS);
	_snapshot(&_record[CO_W_B_LATER]);
	_step("B: host writes CR1");
	REG16(CO_CR1) = CO_HOST_PATTERN;
	_record[CO_W_B_WROTE] = REG16(CO_CR1);
	_step("B: Get CD Status held");
	_command(&_record[CO_W_B_STATUS], CO_CMD_GET_STATUS, 0, 0, 0, CO_HELD_WAIT_FIELDS);
}

static void
_step_back_on(void)
{
	_step("C: CDON, CR1-4 at once");
	_smpc(&_record[CO_W_SMPC_ON], CO_SMPC_CDON, true);
	_snapshot(&_record[CO_W_C_NOW]);
	_step("C: the signature");
	_record[CO_W_C_SIG_FIELDS] = _signature_wait(CO_ON_WAIT_FIELDS);
	_snapshot(&_record[CO_W_C_SIG]);
	_step("C: Get Hardware Info");
	_command(&_record[CO_W_C_HW], CO_CMD_GET_HW_INFO, 0, 0, 0, CO_CMD_WAIT_FIELDS);
	_step("C: filter 0 get");
	_filter_get(&_record[CO_W_C_FGET]);
	_step("C: buffer size, sectors");
	_buffer_size(&_record[CO_W_C_BUF]);
	_sector_number(&_record[CO_W_C_SECN]);
}

static void
_step_on_again(void)
{
	_step("D: filter 0 set");
	_filter_set(&_record[CO_W_D_FSET], CO_FILTER_FAD_2);
	_step("D: CDON with the block on");
	_smpc(&_record[CO_W_SMPC_ON2], CO_SMPC_CDON, true);
	_record[CO_W_D_SIG_FIELDS] = _signature_wait(CO_CMD_WAIT_FIELDS);
	_step("D: filter 0 get");
	_filter_get(&_record[CO_W_D_FGET]);
}

// ------------------------------------------------------------------ the page

#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 8, 8, 8)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define BYTE_MASK		0xFFUL
#define FIELDS_DIGITS		3
#define FIELDS_SHOWN_MAX	999
#define DECIMAL_BASE		10

_Static_assert(CO_ON_WAIT_FIELDS <= FIELDS_SHOWN_MAX, "the CDON wait doesn't fit in the screen's digits");

// Fields as three digits, "---" for a timeout, "   " for a wait not run.
static const char *
_ft(uint32_t fields, char text[FIELDS_DIGITS + 1])
{
	if (fields == CO_TIMEOUT) {
		return "---";
	}
	if (fields == CO_NOT_WAITED) {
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

static uint32_t
_fad(const uint32_t *slot)
{
	return ((slot[CO_C_CR] & BYTE_MASK) << 16) | slot[CO_C_CR + 1];
}

static uint32_t
_range(const uint32_t *slot)
{
	return ((slot[CO_C_CR + 2] & BYTE_MASK) << 16) | slot[CO_C_CR + 3];
}

static bool
_echo_ok(const uint32_t *slot, uint32_t command)
{
	return (slot[CO_S_SF] == CO_NOT_WAITED) || (slot[CO_S_OREG31] == command);
}

static bool
_status_ok(const uint32_t *slot)
{
	return ((slot[CO_S_OREG10] & CO_OREG10_FIXED_MASK) == CO_OREG10_FIXED) &&
	    ((slot[CO_S_OREG10] & CO_OREG10_DOTSEL) == 0) && (slot[CO_S_INTBACK_SF] != CO_TIMEOUT);
}

// The controls (cd_onoff_test.h): every command's OREG31 and every INTBACK's fixed bits and DOTSEL as ST-169-R1 gives.
static bool
_controls_ok(void)
{
	static const uint32_t slots[] = {
		CO_W_SMPC_START, CO_W_SMPC_SWITCH, CO_W_SMPC_OFF, CO_W_SMPC_ON, CO_W_SMPC_ON2
	};
	static const uint32_t commands[] = { 0, CO_SMPC_CDON, CO_SMPC_CDOFF, CO_SMPC_CDON, CO_SMPC_CDON };
	bool ok = true;

	for (uint32_t i = 0; i < sizeof(slots) / sizeof(slots[0]); i++) {
		const uint32_t * const s = &_record[slots[i]];

		if (i == 1 && _record[CO_W_PATH] != CO_PATH_SAROO) {
			continue;
		}
		ok = ok && _status_ok(s) && ((i == 0) || _echo_ok(s, commands[i]));
	}
	return ok;
}

static uint32_t
_cdres(uint32_t slot)
{
	return ((_record[slot + CO_S_OREG11] & CO_OREG11_CDRES) != 0) ? 1 : 0;
}

static void
_smpc_line(const char *name, uint32_t slot)
{
	char t[FIELDS_DIGITS + 1];

	dbgio_printf("%s SF %s OREG31 %02lX CDRES %lu", name, _ft(_record[slot + CO_S_SF], t),
	    _record[slot + CO_S_OREG31] & BYTE_MASK, _cdres(slot));
}

static void
_snap_line(const char *name, uint32_t w)
{
	dbgio_printf(" %s %04lX %04lX %04lX %04lX H %04lX", name, _record[w], _record[w + 1], _record[w + 2],
	    _record[w + 3], _record[w + CO_N_HIRQ]);
}

static void
_page(void)
{
	char t1[FIELDS_DIGITS + 1];
	char t2[FIELDS_DIGITS + 1];
	const uint32_t *s;

	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	if (_record[CO_W_PATH] == CO_PATH_SAROO) {
		dbgio_printf(AT(2, 1) "SAROO %04lX CTRL %04lX>%04lX CDON %02lX", _record[CO_W_SAROO_ID],
		    _record[CO_W_CTRL_BEFORE], _record[CO_W_CTRL_AFTER],
		    _record[CO_W_SMPC_SWITCH + CO_S_OREG31] & BYTE_MASK);
		dbgio_printf(AT(3, 1) " drive %s CR1 %04lX CDRES %lu>%lu", _ft(_record[CO_W_ON_FIELDS], t1),
		    _record[CO_W_ON_CR1], _cdres(CO_W_SMPC_START), _cdres(CO_W_SMPC_SWITCH));
	} else {
		dbgio_printf(AT(2, 1) "no SAROO (ID %04lX): the block as is", _record[CO_W_SAROO_ID]);
		dbgio_printf(AT(3, 1) " CDRES at start %lu", _cdres(CO_W_SMPC_START));
	}
	dbgio_printf(AT(4, 1) "ctl OREG31, OREG10 %02lX: %s", _record[CO_W_SMPC_START + CO_S_OREG10] & BYTE_MASK,
	    _controls_ok() ? "ok" : "BAD");

	s = &_record[CO_W_A_HW];
	dbgio_printf(AT(5, 1) "A HW %s %04lX %04lX %04lX %04lX", _ft(s[CO_C_FIELDS], t1), s[1], s[2], s[3], s[4]);
	s = &_record[CO_W_A_FGET];
	dbgio_printf(AT(6, 1) " flt set %s get %s %06lX/%06lX", _ft(_record[CO_W_A_FSET + CO_C_FIELDS], t1),
	    _ft(s[CO_C_FIELDS], t2), _fad(s), _range(s));
	dbgio_printf(AT(7, 1) " put %s end %s free %04lX sec %04lX", _ft(_record[CO_W_A_PUT + CO_C_FIELDS], t1),
	    _ft(_record[CO_W_A_END + CO_C_FIELDS], t2), _record[CO_W_A_BUF + CO_C_CR + 1],
	    _record[CO_W_A_SECN + CO_C_CR + 3]);

	dbgio_printf(AT(8, 1));
	_smpc_line("B CDOFF", CO_W_SMPC_OFF);
	dbgio_printf(AT(9, 1));
	_snap_line("now", CO_W_B_NOW);
	dbgio_printf(AT(10, 1));
	_snap_line("1 s", CO_W_B_LATER);
	s = &_record[CO_W_B_STATUS];
	dbgio_printf(AT(11, 1) " wrote %04X CR1 %04lX status %s", CO_HOST_PATTERN, _record[CO_W_B_WROTE],
	    _ft(s[CO_C_FIELDS], t1));
	dbgio_printf(AT(12, 1) "  %04lX %04lX %04lX %04lX", s[1], s[2], s[3], s[4]);

	dbgio_printf(AT(13, 1));
	_smpc_line("C CDON ", CO_W_SMPC_ON);
	dbgio_printf(AT(14, 1));
	_snap_line("now", CO_W_C_NOW);
	dbgio_printf(AT(15, 1) " sig %s", _ft(_record[CO_W_C_SIG_FIELDS], t1));
	dbgio_printf(AT(16, 1));
	_snap_line("   ", CO_W_C_SIG);
	s = &_record[CO_W_C_HW];
	dbgio_printf(AT(17, 1) " HW %s %04lX %04lX %04lX %04lX", _ft(s[CO_C_FIELDS], t1), s[1], s[2], s[3], s[4]);
	s = &_record[CO_W_C_FGET];
	dbgio_printf(AT(18, 1) " flt %s %06lX/%06lX %s", _ft(s[CO_C_FIELDS], t1), _fad(s), _range(s),
	    ((_fad(s) == CO_FILTER_FAD) && (_range(s) == CO_FILTER_RANGE)) ? "kept" : "reset");
	dbgio_printf(AT(19, 1) " free %04lX sec %04lX %s", _record[CO_W_C_BUF + CO_C_CR + 1],
	    _record[CO_W_C_SECN + CO_C_CR + 3],
	    (_record[CO_W_C_SECN + CO_C_CR + 3] == CO_PUT_SECTORS) ? "kept" : "dropped");

	s = &_record[CO_W_D_FGET];
	dbgio_printf(AT(20, 1) "D CDON %02lX sig %s flt %06lX %s", _record[CO_W_SMPC_ON2 + CO_S_OREG31] & BYTE_MASK,
	    _ft(_record[CO_W_D_SIG_FIELDS], t1), _fad(s), (_fad(s) == CO_FILTER_FAD_2) ? "kept" : "reset");

	dbgio_printf(AT(22, 1) "fields: --- timed out");
	dbgio_printf(AT(24, 1) "complete! page 1 of 1");
}

void
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);

	_step_start();
	_step_on();
	_step_off();
	_step_back_on();
	_step_on_again();
	_record[CO_W_DONE] = CO_DONE;

	for (uint32_t w = 0; w < CO_RECORD_WORDS; w++) {
		RECORD[w] = _record[w];
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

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
