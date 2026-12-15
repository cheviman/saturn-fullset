/**
 *    Name:         main.c
 *    Description:  Reads of a pattern file through the CD block (#821): Janus's own read, the same play with the
 *                  transfer done by the disc, #652's play again from the same start, and codec/stream.c's read again.
 *                  Each sector is told by its own words, so the record says which of the file's sectors came, in
 *                  what order, and which came with bytes not its own. Every wait has a limit. It writes what it read
 *                  to VDP2 VRAM, which sdk/tests/cd_reads.py reads.
 *    Version:      0.1.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The pattern, the commands, the passes and the record are in cd_reads_test.h. The disc judges nothing: what the
 *    console's own block delivers is what #821 asks.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cd_reads_test.h"

#define VERSION			"cd_reads 0.1.0 (#821)"

#define REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define SAROO_ID		(*(volatile uint16_t *)CR_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CR_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CR_RECORD_OFFSET))

#define WORD_BITS		16
#define WORD_MASK		0xFFFFUL
#define BYTE_MASK		0xFFUL
#define BYTE_BITS		8
#define INDEX_PER_WORD		4
#define ENTRIES_MAX		16

// The screen: dbgio's VDP2 font, 40 columns. The back screen's colour shows the disc's state from across the room.
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define COLOR_RUNNING		RGB1555(1, 0, 0, 12)
#define COLOR_DONE		RGB1555(1, 0, 8, 0)
#define INDEX_PER_ROW		16
#define INDEX_ROWS		(CR_INDEX_SLOTS / INDEX_PER_ROW)
#define PASS_FIRST_ROW		5
#define PASS_ROWS		(2 + INDEX_ROWS)
#define STEP_ROW		26
#define PAGE_FIELDS		30
// CR_INDEX_NONE in each of a word's four bytes.
#define INDEX_NONE_WORD		(CR_INDEX_NONE * 0x01010101UL)

_Static_assert(CR_RECORD_WORDS <= CR_RECORD_WORDS_MAX, "the record is longer than its room");
_Static_assert(CR_INDEX_SLOTS % INDEX_PER_WORD == 0, "the index slots fill whole words");

static uint32_t _record[CR_RECORD_WORDS];

static cdfs_filelist_entry_t _root_entries[ENTRIES_MAX];

// Aligned: Janus's transfer writes it 16 bits at a time (#195).
static _Alignas(4) uint8_t _sector[CR_SECTOR_BYTES];

// Fields counted by the VDP2's vertical blank's start, polled: no interrupt, the same on the console and the emulators
// (cd_auth's).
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

// ------------------------------------------------------------------ the screen while the passes run

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// The step about to run, on the screen before it runs: a disc stopped by an access the bus never ends shows where.
static void
_step(const char *what, uint32_t n)
{
	dbgio_printf("\x1b[%lu;1Hstep %-24s %3lu", (unsigned long)STEP_ROW, what, (unsigned long)n);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// ------------------------------------------------------------------ the CD block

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

// HIRQ's bits written 0 are cleared, the rest kept: a plain write.
static void
_hirq_clear(uint16_t bits)
{
	REG16(CR_HIRQ) = (uint16_t)~bits;
}

// A command (cd_auth's): CMOK looked for first, cleared, CR1-CR4 written, CMOK looked for again and CR1-CR4 read.
static void
_command(uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	(void)_hirq_wait(CR_HIRQ_CMOK, CR_CMD_WAIT_FIELDS);
	_hirq_clear(CR_HIRQ_CMOK);
	REG16(CR_CR1) = cr1;
	REG16(CR_CR2) = cr2;
	REG16(CR_CR3) = cr3;
	REG16(CR_CR4) = cr4;
	slot[CR_C_FIELDS] = _hirq_wait(CR_HIRQ_CMOK, CR_CMD_WAIT_FIELDS);
	slot[CR_C_CR] = REG16(CR_CR1);
	slot[CR_C_CR + 1] = REG16(CR_CR2);
	slot[CR_C_CR + 2] = REG16(CR_CR3);
	slot[CR_C_CR + 3] = REG16(CR_CR4);
}

static uint32_t
_status(const uint32_t *slot)
{
	return (slot[CR_C_CR] >> CR_STATUS_SHIFT) & BYTE_MASK;
}

// Whether a command came back, and wasn't refused; one that didn't is kept in the pass's slot.
static bool
_command_ok(uint32_t *pass, const uint32_t *slot)
{
	if ((slot[CR_C_FIELDS] != CR_TIMEOUT) && (_status(slot) != CR_STATUS_REJECT)) {
		return true;
	}
	if (slot[CR_C_FIELDS] == CR_TIMEOUT) {
		pass[CR_P_TIMEOUTS]++;
	}
	for (uint32_t n = 0; n < CR_CMD_WORDS; n++) {
		pass[CR_P_FAILED + n] = slot[n];
	}
	return false;
}

static void
_play(uint32_t *pass, uint32_t fad, uint32_t count)
{
	uint32_t slot[CR_CMD_WORDS];

	_hirq_clear(CR_HIRQ_PEND | CR_HIRQ_CSCT);
	_command(slot, (uint16_t)(CR_CMD_PLAY | CR_POSITION_FAD | (fad >> WORD_BITS)), (uint16_t)(fad & WORD_MASK),
	    (uint16_t)((CR_PLAY_MODE << CR_OPERAND_SHIFT) | CR_POSITION_FAD | (count >> WORD_BITS)),
	    (uint16_t)(count & WORD_MASK));
	(void)_command_ok(pass, slot);
}

// The partition's sectors, or CR_TIMEOUT when Get Sector Number didn't come back.
static uint32_t
_sectors_held(uint32_t *pass)
{
	uint32_t slot[CR_CMD_WORDS];

	_command(slot, CR_CMD_GET_SECTOR_NUMBER, 0, CR_PARTITION << CR_OPERAND_SHIFT, 0);
	if (!_command_ok(pass, slot)) {
		return CR_TIMEOUT;
	}
	return slot[CR_C_CR + 3];
}

// Get Sector Number until the partition holds at least want, at most limit fields: what it held last.
static uint32_t
_sectors_wait(uint32_t *pass, uint32_t want, uint32_t limit)
{
	field_clock_t clock;
	uint32_t held = 0;

	_field_clock_start(&clock);
	for (;;) {
		held = _sectors_held(pass);
		if ((held != CR_TIMEOUT) && (held >= want)) {
			return held;
		}
		if (clock.fields >= limit) {
			pass[CR_P_TIMEOUTS]++;
			return (held == CR_TIMEOUT) ? 0 : held;
		}
		_field_clock_poll(&clock);
	}
}

// Get CD Status every CR_POLL_FIELDS until the drive is neither busy, playing, seeking nor retrying, at most
// CR_DRIVE_WAIT_FIELDS.
static void
_drive_wait(uint32_t *pass)
{
	uint32_t slot[CR_CMD_WORDS];

	for (uint32_t fields = 0; fields < CR_DRIVE_WAIT_FIELDS; fields += CR_POLL_FIELDS) {
		_command(slot, CR_CMD_GET_STATUS, 0, 0, 0);

		const uint32_t status = _status(slot);
		const uint32_t drive = status & CR_STATUS_MASK;

		if ((slot[CR_C_FIELDS] != CR_TIMEOUT) && (status != CR_STATUS_REJECT) && (drive != CR_STATUS_BUSY) &&
		    (drive != CR_STATUS_PLAY) && (drive != CR_STATUS_SEEK) && (drive != CR_STATUS_RETRY)) {
			return;
		}
		_fields_wait(CR_POLL_FIELDS);
	}
	pass[CR_P_TIMEOUTS]++;
}

// ------------------------------------------------------------------ the sectors

// Which of the file's sectors the buffer holds whole, or CR_INDEX_BAD.
static uint32_t
_index_of(const uint8_t *bytes)
{
	const uint32_t first = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
	    bytes[3];

	if ((first & CR_TAG_MASK) != CR_TAG) {
		return CR_INDEX_BAD;
	}

	const uint32_t k = (first >> CR_TAG_SECTOR_SHIFT) & CR_TAG_SECTOR_MASK;

	if (k >= CR_SECTORS) {
		return CR_INDEX_BAD;
	}
	for (uint32_t i = 0; i < CR_SECTOR_WORDS; i++) {
		const uint8_t * const b = &bytes[i * 4];
		const uint32_t word = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];

		if (word != (CR_TAG | (k << CR_TAG_SECTOR_SHIFT) | i)) {
			return CR_INDEX_BAD;
		}
	}
	return k;
}

// The taken sector's index, in the order taken.
static void
_index_put(uint32_t *pass, uint32_t index)
{
	const uint32_t n = pass[CR_P_GOT];

	if (index == CR_INDEX_BAD) {
		pass[CR_P_BAD]++;
	}
	if (n < CR_INDEX_SLOTS) {
		const uint32_t shift = (INDEX_PER_WORD - 1 - (n % INDEX_PER_WORD)) * BYTE_BITS;
		uint32_t * const word = &pass[CR_P_INDEX + n / INDEX_PER_WORD];

		*word = (*word & ~(BYTE_MASK << shift)) | (index << shift);
	}
	pass[CR_P_GOT] = n + 1;
}

// One sector by the disc: DRDY cleared by a plain write, Get Then Delete Sector Data of one sector, DRDY alone waited
// for and timed on the FRT, the sector's words, End Data Transfer, DRDY cleared. False when a wait ran out.
static bool
_take_one(uint32_t *pass)
{
	uint32_t slot[CR_CMD_WORDS];

	if (pass[CR_P_GOT] == 0) {
		pass[CR_P_HIRQ_FIRST] = REG16(CR_HIRQ);
	}
	_hirq_clear(CR_HIRQ_DRDY);
	_command(slot, CR_CMD_GET_DELETE_DATA, 0, CR_PARTITION << CR_OPERAND_SHIFT, 1);
	if (!_command_ok(pass, slot)) {
		return false;
	}

	// The FRT counts 16 bits; the wait is summed from its steps so a long one doesn't wrap.
	uint32_t ticks = 0;
	uint16_t last = cpu_frt_count_get();
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((REG16(CR_HIRQ) & CR_HIRQ_DRDY) == 0) {
		const uint16_t now = cpu_frt_count_get();

		ticks += (uint16_t)(now - last);
		last = now;
		_field_clock_poll(&clock);
		if (clock.fields >= CR_DRDY_WAIT_FIELDS) {
			pass[CR_P_TIMEOUTS]++;
			return false;
		}
	}
	ticks += (uint16_t)(cpu_frt_count_get() - last);
	if (ticks > CR_TICKS_MAX) {
		ticks = CR_TICKS_MAX;
	}
	if ((pass[CR_P_DRDY_MAX] == CR_NOT_WAITED) || (ticks > pass[CR_P_DRDY_MAX])) {
		pass[CR_P_DRDY_MAX] = ticks;
	}

	uint16_t * const words = (uint16_t *)(void *)_sector;

	for (uint32_t i = 0; i < CR_SECTOR_BYTES / 2; i++) {
		words[i] = REG16(CR_DTR);
	}
	_command(slot, CR_CMD_END_TRANSFER, 0, 0, 0);
	_hirq_clear(CR_HIRQ_DRDY);
	(void)_command_ok(pass, slot);
	_index_put(pass, _index_of(_sector));
	return true;
}

// Up to count sectors, each once the partition holds one.
static void
_take(uint32_t *pass, uint32_t count)
{
	for (uint32_t n = 0; n < count; n++) {
		_step("take", n);
		if (_sectors_wait(pass, 1, CR_SECTOR_WAIT_FIELDS) == 0) {
			return;
		}
		if (!_take_one(pass)) {
			return;
		}
	}
}

static void
_pass_init(uint32_t *pass)
{
	for (uint32_t w = 0; w < CR_PASS_WORDS; w++) {
		pass[w] = 0;
	}
	for (uint32_t w = 0; w < CR_INDEX_WORDS; w++) {
		pass[CR_P_INDEX + w] = INDEX_NONE_WORD;
	}
	pass[CR_P_DRDY_MAX] = CR_NOT_WAITED;
	pass[CR_P_HIRQ_FIRST] = CR_NOT_WAITED;
	pass[CR_P_HELD] = CR_NOT_WAITED;
	pass[CR_P_FAILED + CR_C_FIELDS] = CR_NOT_WAITED;
}

// Between passes: the drive paused, its status waited for, every partition and filter reset.
static void
_between(uint32_t *pass)
{
	uint32_t slot[CR_CMD_WORDS];

	_step("between", 0);
	(void)cd_block_cdda_pause();
	_drive_wait(pass);
	_command(slot, (uint16_t)(CR_CMD_RESET_SELECTOR | CR_RESET_ALL), 0, 0, 0);
	(void)_command_ok(pass, slot);
}

static void
_connect(uint32_t *pass)
{
	uint32_t slot[CR_CMD_WORDS];

	_command(slot, CR_CMD_SET_CONNECTION, 0, CR_FILTER << CR_OPERAND_SHIFT, 0);
	(void)_command_ok(pass, slot);
}

// ------------------------------------------------------------------ the passes

// J: Janus's own calls, cd_block_sectors_read()'s sequence, its wait for a sector bounded.
static void
_pass_janus(uint32_t *pass, uint32_t fad)
{
	int ret;

	_step("J play", 0);
	if (((ret = cd_block_cmd_selector_reset(0, 0)) != 0) || ((ret = cd_block_cmd_cd_dev_connection_set(0)) != 0) ||
	    ((ret = cd_block_cmd_disk_play(0, fad, CR_PLAY_SECTORS)) != 0)) {
		pass[CR_P_ERRORS]++;
		pass[CR_P_ERROR_LAST] = (uint32_t)ret;
		return;
	}
	for (uint32_t n = 0; n < CR_PLAY_SECTORS; n++) {
		field_clock_t clock;
		bool waited_out = false;

		_step("J take", n);
		_field_clock_start(&clock);
		while (cd_block_cmd_sector_number_get(0) == 0) {
			_field_clock_poll(&clock);
			if (clock.fields >= CR_SECTOR_WAIT_FIELDS) {
				waited_out = true;
				break;
			}
		}
		if (waited_out) {
			pass[CR_P_TIMEOUTS]++;
			return;
		}
		if (pass[CR_P_GOT] == 0) {
			pass[CR_P_HIRQ_FIRST] = REG16(CR_HIRQ);
		}
		(void)memset(_sector, 0, sizeof(_sector));
		if ((ret = cd_block_transfer_data(0, 0, _sector, CR_SECTOR_BYTES)) != 0) {
			pass[CR_P_ERRORS]++;
			pass[CR_P_ERROR_LAST] = (uint32_t)ret;
			return;
		}
		_index_put(pass, _index_of(_sector));
	}
}

// C: the same play, the transfer by the disc.
static void
_pass_clean(uint32_t *pass, uint32_t fad)
{
	uint32_t slot[CR_CMD_WORDS];

	_step("C play", 0);
	_command(slot, (uint16_t)(CR_CMD_RESET_SELECTOR | CR_RESET_PARTITION), 0, CR_PARTITION << CR_OPERAND_SHIFT, 0);
	(void)_command_ok(pass, slot);
	_connect(pass);
	_play(pass, fad, CR_PLAY_SECTORS);
	_take(pass, CR_PLAY_SECTORS);
}

// R: #652's play again from the same start while the first still reads.
static void
_pass_replay(uint32_t *pass, uint32_t fad)
{
	_step("R play", 0);
	_connect(pass);
	_play(pass, fad, CR_PLAY_SECTORS);

	const uint32_t held = _sectors_wait(pass, CR_R_FIRST, CR_SECTOR_WAIT_FIELDS);

	pass[CR_P_HELD] = held;
	_step("R play again", held);
	_play(pass, fad, (held < CR_PLAY_SECTORS) ? CR_PLAY_SECTORS - held : 1);

	// The count, until it stops moving for CR_SETTLE_FIELDS, at most CR_SETTLE_WAIT_FIELDS.
	uint32_t last = CR_TIMEOUT;
	uint32_t still = 0;

	for (uint32_t waited = 0; (still < CR_SETTLE_FIELDS) && (waited < CR_SETTLE_WAIT_FIELDS);
	    waited += CR_POLL_FIELDS) {
		const uint32_t now = _sectors_held(pass);

		_fields_wait(CR_POLL_FIELDS);
		still = (now == last) ? still + CR_POLL_FIELDS : 0;
		last = now;
	}

	const uint32_t count = _sectors_held(pass);

	_take(pass, (count == CR_TIMEOUT) ? 0 : ((count > CR_INDEX_SLOTS) ? CR_INDEX_SLOTS : count));
}

// S: codec/stream.c's read again after CR_S_FIRST sectors.
static void
_pass_stream(uint32_t *pass, uint32_t fad)
{
	uint32_t slot[CR_CMD_WORDS];

	_step("S play", 0);
	_connect(pass);
	_play(pass, fad, CR_PLAY_SECTORS);
	_take(pass, CR_S_FIRST);

	_step("S halt", pass[CR_P_GOT]);
	(void)cd_block_cdda_pause();
	_drive_wait(pass);
	_command(slot, (uint16_t)(CR_CMD_RESET_SELECTOR | CR_RESET_PARTITION), 0, CR_PARTITION << CR_OPERAND_SHIFT, 0);
	(void)_command_ok(pass, slot);
	_connect(pass);
	_play(pass, fad + CR_S_FIRST, CR_PLAY_SECTORS - CR_S_FIRST);
	_take(pass, CR_PLAY_SECTORS - CR_S_FIRST);
}

// ------------------------------------------------------------------ the page

static const char * const _pass_names[CR_PASSES] = {
	"J janus", "C clean", "R #652", "S stream"
};

static uint32_t
_index_at(const uint32_t *pass, uint32_t n)
{
	const uint32_t shift = (INDEX_PER_WORD - 1 - (n % INDEX_PER_WORD)) * BYTE_BITS;

	return (pass[CR_P_INDEX + n / INDEX_PER_WORD] >> shift) & BYTE_MASK;
}

#define NUMBER_TEXT		12

// A count or a time as the screen shows it: '-' not measured, 'T' a wait that ran out.
static const char *
_nt(uint32_t value, char *text)
{
	if (value == CR_NOT_WAITED) {
		return "-";
	}
	if (value == CR_TIMEOUT) {
		return "T";
	}
	(void)snprintf(text, NUMBER_TEXT, "%lu", (unsigned long)value);
	return text;
}

// A 16-bit register as the screen shows it: '-' not read.
static const char *
_ht(uint32_t value, char *text)
{
	if (value == CR_NOT_WAITED) {
		return "-";
	}
	(void)snprintf(text, NUMBER_TEXT, "%04lX", (unsigned long)(value & WORD_MASK));
	return text;
}

// Each pass: its counts; the DRDY wait, HIRQ and what R held; the indices taken, in the order taken, two hex digits
// each (FF a sector not whole); and in place of the third row of indices, the command that timed out or was refused.
static void
_page(void)
{
	char t1[NUMBER_TEXT];
	char t2[NUMBER_TEXT];
	char t3[NUMBER_TEXT];

	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "SAROO %04lX CTRL %04lX init %ld", _record[CR_W_SAROO_ID], _record[CR_W_SAROO_CTRL],
	    (long)(int32_t)_record[CR_W_INIT]);
	dbgio_printf(AT(3, 1) "PAT.BIN FAD %06lX size %lu", _record[CR_W_FAD], _record[CR_W_SIZE]);

	for (uint32_t p = 0; p < CR_PASSES; p++) {
		const uint32_t * const pass = &_record[CR_W_PASS + p * CR_PASS_WORDS];
		const uint32_t row = PASS_FIRST_ROW + p * PASS_ROWS;
		const uint32_t shown = (pass[CR_P_GOT] < CR_INDEX_SLOTS) ? pass[CR_P_GOT] : CR_INDEX_SLOTS;
		const bool failed = (pass[CR_P_FAILED + CR_C_FIELDS] != CR_NOT_WAITED);

		dbgio_printf("\x1b[%lu;1H%-8s got %lu bad %lu to %lu err %lu/%ld", (unsigned long)row, _pass_names[p],
		    pass[CR_P_GOT], pass[CR_P_BAD], pass[CR_P_TIMEOUTS], pass[CR_P_ERRORS],
		    (long)(int32_t)pass[CR_P_ERROR_LAST]);
		dbgio_printf("\x1b[%lu;1H drdy %s hirq %s held %s", (unsigned long)(row + 1), _nt(pass[CR_P_DRDY_MAX], t1),
		    _ht(pass[CR_P_HIRQ_FIRST], t2), _nt(pass[CR_P_HELD], t3));
		for (uint32_t line = 0; line < INDEX_ROWS; line++) {
			dbgio_printf("\x1b[%lu;1H ", (unsigned long)(row + 2 + line));
			if (failed && (line == INDEX_ROWS - 1)) {
				dbgio_printf("cmd %s %04lX %04lX %04lX %04lX", _nt(pass[CR_P_FAILED + CR_C_FIELDS], t1),
				    pass[CR_P_FAILED + CR_C_CR], pass[CR_P_FAILED + CR_C_CR + 1],
				    pass[CR_P_FAILED + CR_C_CR + 2], pass[CR_P_FAILED + CR_C_CR + 3]);
				break;
			}
			for (uint32_t i = line * INDEX_PER_ROW; (i < shown) && (i < (line + 1) * INDEX_PER_ROW); i++) {
				dbgio_printf("%02lX", _index_at(pass, i));
			}
		}
	}
}

void
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	_record[CR_W_SAROO_ID] = SAROO_ID;
	_record[CR_W_SAROO_CTRL] = SAROO_CTRL;

	_step("cd_block_init", 0);
	_record[CR_W_INIT] = (uint32_t)cd_block_init();

	_step("root", 0);
	cdfs_init();

	cdfs_filelist_t root;

	cdfs_filelist_init(&root, _root_entries, ENTRIES_MAX);
	cdfs_filelist_root_read(&root);
	for (uint32_t i = 0; i < root.entries_count; i++) {
		if (strcmp(root.entries[i].name, PATTERN_FILE_NAME) == 0) {
			_record[CR_W_FAD] = root.entries[i].starting_fad;
			_record[CR_W_SIZE] = root.entries[i].size;
		}
	}

	if (_record[CR_W_FAD] != 0) {
		const uint32_t fad = _record[CR_W_FAD];

		for (uint32_t p = 0; p < CR_PASSES; p++) {
			uint32_t * const pass = &_record[CR_W_PASS + p * CR_PASS_WORDS];

			_pass_init(pass);
			_between(pass);
			switch (p) {
			case CR_PASS_J:
				_pass_janus(pass, fad);
				break;
			case CR_PASS_C:
				_pass_clean(pass, fad);
				break;
			case CR_PASS_R:
				_pass_replay(pass, fad);
				break;
			default:
				_pass_stream(pass, fad);
				break;
			}
		}
	}
	_record[CR_W_DONE] = CR_DONE;

	for (uint32_t w = 0; w < CR_RECORD_WORDS; w++) {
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
