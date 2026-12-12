/**
 *    Name:         main.c
 *    Description:  A data read with no Auth Device, asked of the console's own CD block (#651). With SAROO in the
 *                  slot it hands the A-bus back to the console's block as SAROO's firmware does; on every path it
 *                  turns the block off and on (CDOFF, CDON), so the block comes up from reset with the disc its drive
 *                  holds and nothing sent to it, as when a boot ROM starts. Then the read the boot ROM 1.003 makes,
 *                  command for command, and Get Auth Status; then the control: Auth Device and the same read, which
 *                  must leave the disc's first 16 sectors in partition 0. It writes what it read to VDP2 VRAM, which
 *                  sdk/tests/cd_auth.py reads.
 *    Version:      0.1.1
 *    Created:      10-12-2026
 *    Modified:     10-12-2026 (0.1.1: DRDY cleared before a transfer, HIRQ kept, a second read with no Auth Device)
 *    Author:       Sebastian Toyos
 *
 *    The registers, the commands, the waits, the passes and the record are in cd_auth_test.h. The disc judges only its
 *    controls (the line "ctl" and the control pass): what the console's block answers with no Auth Device is what
 *    #651 asks.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cd_auth_test.h"

#define VERSION			"cd_auth 0.1.1 (#651)"

#define REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define SAROO_ID		(*(volatile uint16_t *)CA_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CA_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CA_RECORD_OFFSET))

// SF's busy bit (ST-169-R1 section 2.2), and OREG31, the command a command ran (Table 2.2).
#define SMPC_SF_BUSY		0x01
#define OREG_ECHO		31
#define OREG_STATUS_1		10
#define OREG_STATUS_2		11

#define WORD_BITS		16
#define WORD_MASK		0xFFFFUL
#define BYTE_MASK		0xFFUL
#define FAD_MASK		0xFFFFFFUL

_Static_assert(CA_RECORD_WORDS <= CA_RECORD_WORDS_MAX, "the record is longer than its room");

static uint32_t _record[CA_RECORD_WORDS];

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

// Fields until HIRQ has one of bits, or CA_TIMEOUT after limit fields.
static uint32_t
_hirq_wait(uint16_t bits, uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((REG16(CA_HIRQ) & bits) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CA_TIMEOUT;
		}
	}
	return clock.fields;
}

// HIRQ's bits written 0 are cleared, the rest kept.
static void
_hirq_clear(uint16_t bits)
{
	REG16(CA_HIRQ) = (uint16_t)~bits;
}

static void
_cr_read(uint32_t *cr)
{
	cr[0] = REG16(CA_CR1);
	cr[1] = REG16(CA_CR2);
	cr[2] = REG16(CA_CR3);
	cr[3] = REG16(CA_CR4);
}

// A command: CMOK looked for first (the block takes one at a time), cleared, CR1-CR4 written, CMOK looked for again
// and CR1-CR4 read (CR4 last: the block's reports go on once it is read).
static void
_command(uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4, uint32_t limit)
{
	(void)_hirq_wait(CA_HIRQ_CMOK, limit);
	_hirq_clear(CA_HIRQ_CMOK);
	REG16(CA_CR1) = cr1;
	REG16(CA_CR2) = cr2;
	REG16(CA_CR3) = cr3;
	REG16(CA_CR4) = cr4;
	slot[CA_C_FIELDS] = _hirq_wait(CA_HIRQ_CMOK, limit);
	_cr_read(&slot[CA_C_CR]);
}

static void
_plain(uint32_t *slot, uint16_t cr1)
{
	_command(slot, cr1, 0, 0, 0, CA_CMD_WAIT_FIELDS);
}

static void
_slot_skipped(uint32_t *slot)
{
	slot[CA_C_FIELDS] = CA_NOT_WAITED;
	for (uint32_t n = 0; n < 4; n++) {
		slot[CA_C_CR + n] = 0;
	}
}

static uint32_t
_status(const uint32_t *slot)
{
	return (slot[CA_C_CR] >> CA_STATUS_SHIFT) & BYTE_MASK;
}

static bool
_signature(void)
{
	return (REG16(CA_CR1) == CA_SIG_CR1) && (REG16(CA_CR2) == CA_SIG_CR2) && (REG16(CA_CR3) == CA_SIG_CR3) &&
	    (REG16(CA_CR4) == CA_SIG_CR4);
}

// Fields until CR1-CR4 hold the signature, or CA_TIMEOUT after limit fields.
static uint32_t
_signature_wait(uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while (!_signature()) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CA_TIMEOUT;
		}
	}
	return clock.fields;
}

// Get CD Status every CA_POLL_FIELDS until the drive is neither busy, seeking nor retrying (nor the command refused,
// as a block still coming up may), or CA_TIMEOUT after CA_DRIVE_WAIT_FIELDS. The last answer stays in slot.
static uint32_t
_drive_wait(uint32_t *slot)
{
	uint32_t fields = 0;

	for (;;) {
		_plain(slot, CA_CMD_GET_STATUS);

		const uint32_t status = _status(slot);
		const uint32_t drive = status & CA_STATUS_MASK;
		const bool waiting = (slot[CA_C_FIELDS] == CA_TIMEOUT) || (status == CA_STATUS_REJECT) ||
		    (drive == CA_STATUS_BUSY) || (drive == CA_STATUS_SEEK) || (drive == CA_STATUS_RETRY);

		if (!waiting) {
			return fields;
		}
		if (fields >= CA_DRIVE_WAIT_FIELDS) {
			return CA_TIMEOUT;
		}
		_fields_wait(CA_POLL_FIELDS);
		fields += CA_POLL_FIELDS;
	}
}

// Get TOC, its words through DTR once DRDY comes, End Data Transfer. Only track 1's entry and the lead-out's are kept.
static void
_toc(void)
{
	uint32_t * const slot = &_record[CA_W_TOC];

	_hirq_clear(CA_HIRQ_DRDY);
	_plain(slot, CA_CMD_GET_TOC);

	const uint32_t size = slot[CA_C_CR + 1];

	_record[CA_W_TOC_FIELDS] = (slot[CA_C_FIELDS] == CA_TIMEOUT) ? CA_TIMEOUT
	    : _hirq_wait(CA_HIRQ_DRDY, CA_CMD_WAIT_FIELDS);
	_record[CA_W_TOC_TRACK1] = 0;
	_record[CA_W_TOC_LEADOUT] = 0;
	if (_record[CA_W_TOC_FIELDS] != CA_TIMEOUT) {
		const uint32_t words = (size > CA_TOC_WORDS_MAX) ? CA_TOC_WORDS_MAX : size;
		uint32_t high = 0;

		for (uint32_t w = 0; w < words; w++) {
			const uint32_t word = REG16(CA_DTR);

			if ((w & 1) == 0) {
				high = word;
				continue;
			}

			const uint32_t entry = (high << WORD_BITS) | word;

			if (w / 2 == CA_TOC_TRACK1) {
				_record[CA_W_TOC_TRACK1] = entry;
			} else if (w / 2 == CA_TOC_LEADOUT) {
				_record[CA_W_TOC_LEADOUT] = entry;
			}
		}
	}
	_plain(&_record[CA_W_END_2], CA_CMD_END_TRANSFER);
	_record[CA_W_TOC_END_HIRQ] = REG16(CA_HIRQ);
}

// The read 1.003 makes (cd_auth_test.h), at the pass's words p: Reset Selector, Initialize CD System, Set CD Device
// Connection, Get Session Info 0 and 1, Play Disc from FAD 150 for 16 sectors, PEND (the CSCTs on the way counted),
// Get CD Status, Get Sector Number; then, when partition 0 holds a sector, its first bytes.
static void
_pass(uint32_t p)
{
	uint32_t * const pass = &_record[p];

	_plain(&pass[CA_P_SELECTOR], CA_CMD_RESET_SELECTOR | CA_RESET_ALL);
	_command(&pass[CA_P_INIT], CA_CMD_INIT, 0, 0, CA_INIT_CR4, CA_CMD_WAIT_FIELDS);
	_command(&pass[CA_P_CONNECTION], CA_CMD_SET_CONNECTION, 0, CA_FILTER << CA_OPERAND_SHIFT, 0,
	    CA_CMD_WAIT_FIELDS);
	_plain(&pass[CA_P_SESSION_0], CA_CMD_GET_SESSION | CA_SESSION_FIRST);
	_plain(&pass[CA_P_SESSION_1], CA_CMD_GET_SESSION | CA_SESSION_SECOND);

	_hirq_clear(CA_HIRQ_PEND | CA_HIRQ_CSCT);
	_command(&pass[CA_P_PLAY], (uint16_t)(CA_CMD_PLAY | CA_POSITION_FAD | (CA_PLAY_FAD >> WORD_BITS)),
	    (uint16_t)(CA_PLAY_FAD & WORD_MASK),
	    (uint16_t)((CA_PLAY_MODE << CA_OPERAND_SHIFT) | CA_POSITION_FAD | (CA_PLAY_SECTORS >> WORD_BITS)),
	    (uint16_t)(CA_PLAY_SECTORS & WORD_MASK), CA_CMD_WAIT_FIELDS);

	// A sector read sets CSCT; it is counted and cleared, so two sectors between two looks count once.
	field_clock_t clock;
	uint32_t csct = 0;

	_field_clock_start(&clock);
	pass[CA_P_PEND_FIELDS] = CA_TIMEOUT;
	while (clock.fields < CA_PLAY_WAIT_FIELDS) {
		const uint16_t hirq = REG16(CA_HIRQ);

		if ((hirq & CA_HIRQ_CSCT) != 0) {
			csct++;
			_hirq_clear(CA_HIRQ_CSCT);
		}
		if ((hirq & CA_HIRQ_PEND) != 0) {
			pass[CA_P_PEND_FIELDS] = clock.fields;
			break;
		}
		_field_clock_poll(&clock);
	}
	pass[CA_P_CSCT] = csct;

	_plain(&pass[CA_P_STATUS], CA_CMD_GET_STATUS);
	_command(&pass[CA_P_SECTORS], CA_CMD_GET_SECTOR_NUMBER, 0, CA_PARTITION << CA_OPERAND_SHIFT, 0,
	    CA_CMD_WAIT_FIELDS);

	pass[CA_P_HIRQ_DATA] = REG16(CA_HIRQ);

	const bool any = (pass[CA_P_SECTORS + CA_C_FIELDS] != CA_TIMEOUT) &&
	    (_status(&pass[CA_P_SECTORS]) != CA_STATUS_REJECT) && (pass[CA_P_SECTORS + CA_C_CR + 3] != 0);

	for (uint32_t w = 0; w < CA_DATA_WORDS / 2; w++) {
		pass[CA_P_DATA + w] = 0;
	}
	if (!any) {
		_slot_skipped(&pass[CA_P_LENGTH]);
		_slot_skipped(&pass[CA_P_DATA_CMD]);
		_slot_skipped(&pass[CA_P_DATA_END]);
		pass[CA_P_DATA_FIELDS] = CA_NOT_WAITED;
		return;
	}

	_hirq_clear(CA_HIRQ_DRDY);
	_command(&pass[CA_P_LENGTH], CA_CMD_SET_SECTOR_LENGTH | CA_SECTOR_LENGTH_2048,
	    CA_SECTOR_LENGTH_2048 << CA_OPERAND_SHIFT, 0, 0, CA_CMD_WAIT_FIELDS);
	_command(&pass[CA_P_DATA_CMD], CA_CMD_GET_SECTOR_DATA, 0, CA_PARTITION << CA_OPERAND_SHIFT, CA_DATA_SECTORS,
	    CA_CMD_WAIT_FIELDS);
	pass[CA_P_DATA_FIELDS] = (pass[CA_P_DATA_CMD + CA_C_FIELDS] == CA_TIMEOUT) ? CA_TIMEOUT
	    : _hirq_wait(CA_HIRQ_DRDY, CA_CMD_WAIT_FIELDS);
	if (pass[CA_P_DATA_FIELDS] != CA_TIMEOUT) {
		for (uint32_t w = 0; w < CA_DATA_WORDS / 2; w++) {
			const uint32_t high = REG16(CA_DTR);
			const uint32_t low = REG16(CA_DTR);

			pass[CA_P_DATA + w] = (high << WORD_BITS) | low;
		}
	}
	_plain(&pass[CA_P_DATA_END], CA_CMD_END_TRANSFER);
}

// ------------------------------------------------------------------ the SMPC

// A command goes out after VBLANK-OUT (ST-169-R1 p.17): the SMPC's own tasks run for 300 us from VBLANK-IN.
static void
_command_window_wait(void)
{
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

// Fields until SF is 0, or CA_TIMEOUT.
static uint32_t
_sf_wait(void)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((MEMORY_READ(8, SMPC(SF)) & SMPC_SF_BUSY) != 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= CA_SMPC_WAIT_FIELDS) {
			return CA_TIMEOUT;
		}
	}
	return clock.fields;
}

// SF to 1, the parameters, the command, then SF falling (section 2.2). Fields SF took, or CA_TIMEOUT.
static uint32_t
_smpc_issue(uint8_t command, bool intback)
{
	_command_window_wait();
	if (_sf_wait() == CA_TIMEOUT) {
		return CA_TIMEOUT;
	}
	MEMORY_WRITE(8, SMPC(SF), SMPC_SF_BUSY);
	if (intback) {
		MEMORY_WRITE(8, IREG(0), CA_INTBACK_IREG0);
		MEMORY_WRITE(8, IREG(1), CA_INTBACK_IREG1);
		MEMORY_WRITE(8, IREG(2), CA_INTBACK_IREG2);
	}
	MEMORY_WRITE(8, SMPC(COMREG), command);
	return _sf_wait();
}

// An SMPC slot: the command (none when command_run is false), OREG31, then INTBACK's status bytes.
static void
_smpc(uint32_t *slot, uint8_t command, bool command_run)
{
	if (command_run) {
		slot[CA_S_SF] = _smpc_issue(command, false);
		slot[CA_S_OREG31] = MEMORY_READ(8, OREG(OREG_ECHO));
	} else {
		slot[CA_S_SF] = CA_NOT_WAITED;
		slot[CA_S_OREG31] = CA_NOT_WAITED;
	}
	slot[CA_S_INTBACK_SF] = _smpc_issue(CA_SMPC_INTBACK, true);
	slot[CA_S_OREG10] = MEMORY_READ(8, OREG(OREG_STATUS_1));
	slot[CA_S_OREG11] = MEMORY_READ(8, OREG(OREG_STATUS_2));
}

// ------------------------------------------------------------------ the steps

// SAROO's switch to the console's block (cd_auth_test.h), then CDOFF and CDON on every path. Janus marks
// smpc_smc_cdon_call "do not use": a program shouldn't turn the block on itself, and this disc must.
static void
_step_start(void)
{
	_step("S: INTBACK");
	_smpc(&_record[CA_W_SMPC_START], 0, false);

	const uint16_t id = SAROO_ID;

	_record[CA_W_SAROO_ID] = id;
	if (id == CA_SAROO_ID) {
		_record[CA_W_PATH] = CA_PATH_SAROO;
		_step("S: SAROO off");

		const uint16_t ctrl = SAROO_CTRL;

		_record[CA_W_CTRL_BEFORE] = ctrl;
		SAROO_CTRL = ctrl & (uint16_t)~CA_SAROO_EN;
		_record[CA_W_CTRL_AFTER] = SAROO_CTRL;
	} else {
		_record[CA_W_PATH] = CA_PATH_NATIVE;
		_record[CA_W_CTRL_BEFORE] = CA_NOT_WAITED;
		_record[CA_W_CTRL_AFTER] = CA_NOT_WAITED;
	}

	_step("S: CDOFF");
	_smpc(&_record[CA_W_SMPC_OFF], CA_SMPC_CDOFF, true);
	_fields_wait(CA_HELD_FIELDS);
	_step("S: CDON, the signature");
	_smpc(&_record[CA_W_SMPC_ON], CA_SMPC_CDON, true);
	_record[CA_W_SIG_FIELDS] = _signature_wait(CA_SIG_WAIT_FIELDS);
	_step("S: the drive");
	_record[CA_W_DRIVE_FIELDS] = _drive_wait(&_record[CA_W_DRIVE]);
}

// The commands 1.003 sends once, before its reads.
static void
_step_once(void)
{
	_step("O: Abort File .. Get Copy Error");
	_plain(&_record[CA_W_ABORT], CA_CMD_ABORT_FILE);
	_plain(&_record[CA_W_END_1], CA_CMD_END_TRANSFER);
	_plain(&_record[CA_W_HW], CA_CMD_GET_HW_INFO);
	_plain(&_record[CA_W_COPY_ERROR], CA_CMD_GET_COPY_ERROR);
	_step("O: Reset Selector, Get TOC");
	_plain(&_record[CA_W_SELECTOR], CA_CMD_RESET_SELECTOR | CA_RESET_ALL);
	_toc();
	_step("O: Get Session Info");
	_plain(&_record[CA_W_SESSION_0], CA_CMD_GET_SESSION | CA_SESSION_FIRST);
	_plain(&_record[CA_W_SESSION_1], CA_CMD_GET_SESSION | CA_SESSION_SECOND);
}

static void
_step_no_auth(void)
{
	_step("N: 1.003's read");
	_pass(CA_W_PASS_N);
	_step("N: Get Auth Status");
	_plain(&_record[CA_W_AUTH_N], CA_CMD_GET_AUTH_STATUS);
	_step("N2: the same read again");
	_pass(CA_W_PASS_N2);
	_plain(&_record[CA_W_AUTH_N2], CA_CMD_GET_AUTH_STATUS);
}

static void
_step_auth(void)
{
	_step("A: Reset Selector, Auth Device");
	_plain(&_record[CA_W_SELECTOR_A], CA_CMD_RESET_SELECTOR | CA_RESET_ALL);
	_hirq_clear(CA_HIRQ_EFLS);
	_plain(&_record[CA_W_AUTH_DEVICE], CA_CMD_AUTH_DEVICE);
	_record[CA_W_EFLS_FIELDS] = (_record[CA_W_AUTH_DEVICE + CA_C_FIELDS] == CA_TIMEOUT) ? CA_TIMEOUT
	    : _hirq_wait(CA_HIRQ_EFLS, CA_AUTH_WAIT_FIELDS);
	_step("A: Get Auth Status");
	_plain(&_record[CA_W_AUTH_A], CA_CMD_GET_AUTH_STATUS);
	_step("A: the same read");
	_pass(CA_W_PASS_A);
}

// ------------------------------------------------------------------ the page

#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 8, 8, 8)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define FIELDS_DIGITS		3
#define FIELDS_SHOWN_MAX	999
#define DECIMAL_BASE		10
#define CHAR_FIRST		0x20
#define CHAR_LAST		0x7E
#define DATA_BYTES		(CA_DATA_WORDS * 2)
#define SIGN_BYTES		16	// "SEGA SEGASATURN ", the IP.BIN's first bytes

_Static_assert(CA_DRIVE_WAIT_FIELDS <= FIELDS_SHOWN_MAX, "the drive wait doesn't fit in the screen's digits");
_Static_assert(CA_AUTH_WAIT_FIELDS <= FIELDS_SHOWN_MAX, "the Auth Device wait doesn't fit in the screen's digits");
_Static_assert(DATA_BYTES == SIGN_BYTES, "the bytes read are the signature's");

static const char _sign[SIGN_BYTES + 1] = "SEGA SEGASATURN ";

// Fields as three digits, "---" for a timeout, "   " for a wait not run.
static const char *
_ft(uint32_t fields, char text[FIELDS_DIGITS + 1])
{
	if (fields == CA_TIMEOUT) {
		return "---";
	}
	if (fields == CA_NOT_WAITED) {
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
	return ((slot[CA_C_CR + 2] & BYTE_MASK) << WORD_BITS) | slot[CA_C_CR + 3];
}

static uint32_t
_sectors(uint32_t p)
{
	return _record[p + CA_P_SECTORS + CA_C_CR + 3];
}

static uint8_t
_byte(uint32_t p, uint32_t i)
{
	const uint32_t word = _record[p + CA_P_DATA + i / 4];

	return (uint8_t)(word >> (8 * (3 - (i % 4))));
}

// The first sector's first bytes as text, '.' for what isn't printable; "-" when none was read.
static const char *
_data_text(uint32_t p, char text[DATA_BYTES + 1])
{
	const uint32_t fields = _record[p + CA_P_DATA_FIELDS];

	if ((fields == CA_NOT_WAITED) || (fields == CA_TIMEOUT)) {
		text[0] = '-';
		text[1] = '\0';
		return text;
	}
	for (uint32_t i = 0; i < DATA_BYTES; i++) {
		const uint8_t b = _byte(p, i);

		text[i] = ((b >= CHAR_FIRST) && (b <= CHAR_LAST)) ? (char)b : '.';
	}
	text[DATA_BYTES] = '\0';
	return text;
}

static bool
_data_is_sign(uint32_t p)
{
	const uint32_t fields = _record[p + CA_P_DATA_FIELDS];

	if ((fields == CA_NOT_WAITED) || (fields == CA_TIMEOUT)) {
		return false;
	}
	for (uint32_t i = 0; i < SIGN_BYTES; i++) {
		if (_byte(p, i) != (uint8_t)_sign[i]) {
			return false;
		}
	}
	return true;
}

static bool
_echo_ok(const uint32_t *slot, uint32_t command)
{
	return (slot[CA_S_SF] == CA_NOT_WAITED) || (slot[CA_S_OREG31] == command);
}

static bool
_status_ok(const uint32_t *slot)
{
	return ((slot[CA_S_OREG10] & CA_OREG10_FIXED_MASK) == CA_OREG10_FIXED) &&
	    ((slot[CA_S_OREG10] & CA_OREG10_DOTSEL) == 0) && (slot[CA_S_INTBACK_SF] != CA_TIMEOUT);
}

// The SMPC controls (cd_auth_test.h): every command's OREG31 and every INTBACK's fixed bits and DOTSEL.
static bool
_smpc_ok(void)
{
	return _status_ok(&_record[CA_W_SMPC_START]) && _status_ok(&_record[CA_W_SMPC_OFF]) &&
	    _echo_ok(&_record[CA_W_SMPC_OFF], CA_SMPC_CDOFF) && _status_ok(&_record[CA_W_SMPC_ON]) &&
	    _echo_ok(&_record[CA_W_SMPC_ON], CA_SMPC_CDON);
}

// The control pass: after Auth Device, the disc's first 16 sectors, the first one its IP.BIN.
static bool
_control_ok(void)
{
	return (_sectors(CA_W_PASS_A) == CA_PLAY_SECTORS) && _data_is_sign(CA_W_PASS_A);
}

static uint32_t
_cdres(uint32_t slot)
{
	return ((_record[slot + CA_S_OREG11] & CA_OREG11_CDRES) != 0) ? 1 : 0;
}

static void
_pass_lines(uint32_t p, uint32_t row_play, uint32_t row_sectors, uint32_t row_data)
{
	char t1[FIELDS_DIGITS + 1];
	char t2[FIELDS_DIGITS + 1];
	char d[DATA_BYTES + 1];
	const uint32_t *s = &_record[p + CA_P_STATUS];

	dbgio_printf("\x1b[%lu;1H play %s PEND %s CSCT %lu st %02lX %06lX", row_play,
	    _ft(_record[p + CA_P_PLAY + CA_C_FIELDS], t1), _ft(_record[p + CA_P_PEND_FIELDS], t2),
	    _record[p + CA_P_CSCT], _status(s), _fad(s));
	dbgio_printf("\x1b[%lu;1H sectors in partition 0: %lu", row_sectors, _sectors(p));
	dbgio_printf("\x1b[%lu;1H data %s", row_data, _data_text(p, d));
}

static void
_page(void)
{
	char t1[FIELDS_DIGITS + 1];
	char t2[FIELDS_DIGITS + 1];
	const uint32_t *s;

	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	if (_record[CA_W_PATH] == CA_PATH_SAROO) {
		dbgio_printf(AT(2, 1) "SAROO %04lX CTRL %04lX>%04lX CDRES %lu", _record[CA_W_SAROO_ID],
		    _record[CA_W_CTRL_BEFORE], _record[CA_W_CTRL_AFTER], _cdres(CA_W_SMPC_START));
	} else {
		dbgio_printf(AT(2, 1) "no SAROO (ID %04lX) CDRES %lu", _record[CA_W_SAROO_ID], _cdres(CA_W_SMPC_START));
	}
	dbgio_printf(AT(3, 1) "ctl OREG31, OREG10 %02lX: %s", _record[CA_W_SMPC_START + CA_S_OREG10] & BYTE_MASK,
	    _smpc_ok() ? "ok" : "BAD");

	s = &_record[CA_W_DRIVE];
	dbgio_printf(AT(4, 1) "CDOFF/ON sig %s drive %s st %02lX %06lX", _ft(_record[CA_W_SIG_FIELDS], t1),
	    _ft(_record[CA_W_DRIVE_FIELDS], t2), _status(s), _fad(s));
	s = &_record[CA_W_HW];
	dbgio_printf(AT(5, 1) "HW %04lX %04lX %04lX %04lX", s[1], s[2], s[3], s[4]);
	dbgio_printf(AT(6, 1) "TOC %s t1 %08lX out %08lX", _ft(_record[CA_W_TOC_FIELDS], t1),
	    _record[CA_W_TOC_TRACK1], _record[CA_W_TOC_LEADOUT]);

	dbgio_printf(AT(8, 1) "N: 1.003's read, no Auth Device");
	_pass_lines(CA_W_PASS_N, 9, 10, 11);
	s = &_record[CA_W_AUTH_N];
	dbgio_printf(AT(12, 1) " then Get Auth Status: type %04lX", s[2]);
	s = &_record[CA_W_PASS_N2];
	dbgio_printf(AT(13, 1) "N2 again: CSCT %lu sectors %lu type %04lX", s[CA_P_CSCT], _sectors(CA_W_PASS_N2),
	    _record[CA_W_AUTH_N2 + CA_C_CR + 1]);

	dbgio_printf(AT(14, 1) "A: Auth Device first (control)");
	s = &_record[CA_W_AUTH_A];
	dbgio_printf(AT(15, 1) " E0H %s EFLS %s type %04lX", _ft(_record[CA_W_AUTH_DEVICE + CA_C_FIELDS], t1),
	    _ft(_record[CA_W_EFLS_FIELDS], t2), s[2]);
	_pass_lines(CA_W_PASS_A, 16, 17, 18);
	dbgio_printf(AT(19, 1) " control: %s", _control_ok() ? "ok" : "BAD");
	dbgio_printf(AT(20, 1) "HIRQ TOC end %04lX data N %04lX A %04lX", _record[CA_W_TOC_END_HIRQ],
	    _record[CA_W_PASS_N + CA_P_HIRQ_DATA], _record[CA_W_PASS_A + CA_P_HIRQ_DATA]);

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
	_step_once();
	_step_no_auth();
	_step_auth();
	_record[CA_W_DONE] = CA_DONE;

	for (uint32_t w = 0; w < CA_RECORD_WORDS; w++) {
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
