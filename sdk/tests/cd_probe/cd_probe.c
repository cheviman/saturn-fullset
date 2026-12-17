/**
 *    Name:         cd_probe.c
 *    Description:  What the CD block probes share (#652, #834): the field and FRT clocks, a command with its answer,
 *                  the drive waited for, a sector read from the DTR and told by its words, the start (SAROO's
 *                  registers, cd_block_init(), the pattern file's FAD) and the end (the record to VDP2 VRAM, the page
 *                  shown until the console is turned off).
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Taken from sdk/tests/cd_reads/main.c 0.1.0, whose sequence ran on the console's own block on 15-12-2026.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cd_probe.h"

#define REG16(off)		CD_PROBE_REG16(off)
#define SAROO_ID		(*(volatile uint16_t *)CP_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CP_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CP_RECORD_OFFSET))

#define WORD_MASK		0xFFFFUL
#define BYTE_MASK		0xFFUL
#define ENTRIES_MAX		16

// The back screen's colour shows the disc's state from across the room (cd_reads').
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define COLOR_RUNNING		RGB1555(1, 0, 0, 12)
#define COLOR_DONE		RGB1555(1, 0, 8, 0)
#define PAGE_FIELDS		30

static cdfs_filelist_entry_t _root_entries[ENTRIES_MAX];

// ------------------------------------------------------------------ the clocks

// Fields counted by the VDP2's vertical blank's start, polled: no interrupt, the same on the console and the emulators.
void
cp_field_clock_start(cp_field_clock_t *clock)
{
	clock->fields = 0;
	clock->in_vblank = vdp2_tvmd_vblank_in();
}

void
cp_field_clock_poll(cp_field_clock_t *clock)
{
	const bool in_vblank = vdp2_tvmd_vblank_in();

	if (in_vblank && !clock->in_vblank) {
		clock->fields++;
	}
	clock->in_vblank = in_vblank;
}

void
cp_fields_wait(uint32_t fields)
{
	cp_field_clock_t clock;

	cp_field_clock_start(&clock);
	while (clock.fields < fields) {
		cp_field_clock_poll(&clock);
	}
}

void
cp_ticks_start(cp_ticks_t *t)
{
	t->ticks = 0;
	t->last = cpu_frt_count_get();
}

uint32_t
cp_ticks_poll(cp_ticks_t *t)
{
	const uint16_t now = cpu_frt_count_get();

	t->ticks += (uint16_t)(now - t->last);
	t->last = now;
	if (t->ticks > CP_TICKS_MAX) {
		t->ticks = CP_TICKS_MAX;
	}
	return t->ticks;
}

// ------------------------------------------------------------------ the screen while the probe runs

// The step about to run, on the screen before it runs: a disc stopped by an access the bus never ends shows where.
void
cp_step(const char *what, uint32_t n)
{
	dbgio_printf("\x1b[%lu;1Hstep %-24s %3lu", (unsigned long)CD_PROBE_STEP_ROW, what, (unsigned long)n);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// A count or a time as the screen shows it: '-' not measured, 'T' a wait that ran out.
const char *
cp_nt(uint32_t value, char *text)
{
	if (value == CP_NOT_WAITED) {
		return "-";
	}
	if (value == CP_TIMEOUT) {
		return "T";
	}
	(void)snprintf(text, CD_PROBE_NUMBER_TEXT, "%lu", (unsigned long)value);
	return text;
}

// A 16-bit register as the screen shows it: '-' not read.
const char *
cp_ht(uint32_t value, char *text)
{
	if (value == CP_NOT_WAITED) {
		return "-";
	}
	(void)snprintf(text, CD_PROBE_NUMBER_TEXT, "%04lX", (unsigned long)(value & WORD_MASK));
	return text;
}

// ------------------------------------------------------------------ the CD block

// Fields until HIRQ has one of bits, or CP_TIMEOUT after limit fields.
uint32_t
cp_hirq_wait(uint16_t bits, uint32_t limit)
{
	cp_field_clock_t clock;

	cp_field_clock_start(&clock);
	while ((REG16(CP_HIRQ) & bits) == 0) {
		cp_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CP_TIMEOUT;
		}
	}
	return clock.fields;
}

// HIRQ's bits written 0 are cleared, the rest kept: a plain write.
void
cp_hirq_clear(uint16_t bits)
{
	REG16(CP_HIRQ) = (uint16_t)~bits;
}

// A command (cd_reads'): CMOK looked for first, cleared, CR1-CR4 written, CMOK looked for again and CR1-CR4 read.
void
cp_command(uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	(void)cp_hirq_wait(CP_HIRQ_CMOK, CP_CMD_WAIT_FIELDS);
	cp_hirq_clear(CP_HIRQ_CMOK);
	REG16(CP_CR1) = cr1;
	REG16(CP_CR2) = cr2;
	REG16(CP_CR3) = cr3;
	REG16(CP_CR4) = cr4;
	slot[CP_C_FIELDS] = cp_hirq_wait(CP_HIRQ_CMOK, CP_CMD_WAIT_FIELDS);
	slot[CP_C_CR] = REG16(CP_CR1);
	slot[CP_C_CR + 1] = REG16(CP_CR2);
	slot[CP_C_CR + 2] = REG16(CP_CR3);
	slot[CP_C_CR + 3] = REG16(CP_CR4);
}

uint32_t
cp_status(const uint32_t *slot)
{
	return (slot[CP_C_CR] >> CP_STATUS_SHIFT) & BYTE_MASK;
}

// Whether a command came back and wasn't refused (a WAIT is an answer: the callers that care look at its bit).
bool
cp_answered(const uint32_t *slot)
{
	return (slot[CP_C_FIELDS] != CP_TIMEOUT) && (cp_status(slot) != CP_STATUS_REJECT);
}

// Play from fad for count sectors, PEND and CSCT cleared first (cd_reads').
void
cp_play(uint32_t *slot, uint32_t fad, uint32_t count)
{
	cp_hirq_clear(CP_HIRQ_PEND | CP_HIRQ_CSCT);
	cp_command(slot, (uint16_t)(CP_CMD_PLAY | CP_POSITION_FAD | (fad >> 16)), (uint16_t)(fad & WORD_MASK),
	    (uint16_t)((CP_PLAY_MODE << CP_OPERAND_SHIFT) | CP_POSITION_FAD | (count >> 16)),
	    (uint16_t)(count & WORD_MASK));
}

// The partition's sectors, or CP_TIMEOUT when Get Sector Number didn't come back or was refused.
uint32_t
cp_sectors_held(void)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_command(slot, CP_CMD_GET_SECTOR_NUMBER, 0, CP_PARTITION << CP_OPERAND_SHIFT, 0);
	if (!cp_answered(slot)) {
		return CP_TIMEOUT;
	}
	return slot[CP_C_CR + 3];
}

// Get CD Status every CP_POLL_FIELDS until the drive is neither busy, playing, seeking nor retrying, at most
// CP_DRIVE_WAIT_FIELDS; false when it ran out.
bool
cp_drive_wait(void)
{
	uint32_t slot[CP_CMD_WORDS];

	for (uint32_t fields = 0; fields < CP_DRIVE_WAIT_FIELDS; fields += CP_POLL_FIELDS) {
		cp_command(slot, CP_CMD_GET_STATUS, 0, 0, 0);

		const uint32_t drive = cp_status(slot) & CP_STATUS_MASK;

		if (cp_answered(slot) && (drive != CP_STATUS_BUSY) && (drive != CP_STATUS_PLAY) &&
		    (drive != CP_STATUS_SEEK) && (drive != CP_STATUS_RETRY)) {
			return true;
		}
		cp_fields_wait(CP_POLL_FIELDS);
	}
	return false;
}

// Between cases (cd_reads'): the drive paused, its status waited for, every partition and filter reset.
void
cp_between(void)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_step("between", 0);
	(void)cd_block_cdda_pause();
	(void)cp_drive_wait();
	cp_command(slot, (uint16_t)(CP_CMD_RESET_SELECTOR | CP_RESET_ALL), 0, 0, 0);
}

// Set CD Device Connection to the filter the partition is fed from.
void
cp_connect(void)
{
	uint32_t slot[CP_CMD_WORDS];

	cp_command(slot, CP_CMD_SET_CONNECTION, 0, CP_FILTER << CP_OPERAND_SHIFT, 0);
}

// ------------------------------------------------------------------ the sectors

// One sector's words from the DTR, 16 bits at a time, once DRDY is up.
void
cp_sector_read(uint8_t *sector)
{
	uint16_t * const words = (uint16_t *)(void *)sector;

	for (uint32_t i = 0; i < CP_SECTOR_BYTES / 2; i++) {
		words[i] = REG16(CP_DTR);
	}
}

// Which of the file's sectors the buffer holds whole, or CP_INDEX_BAD.
uint32_t
cp_index_of(const uint8_t *bytes, uint32_t sectors)
{
	const uint32_t first = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
	    bytes[3];

	if ((first & CP_TAG_MASK) != CP_TAG) {
		return CP_INDEX_BAD;
	}

	const uint32_t k = (first >> CP_TAG_SECTOR_SHIFT) & CP_TAG_SECTOR_MASK;

	if (k >= sectors) {
		return CP_INDEX_BAD;
	}
	for (uint32_t i = 0; i < CP_SECTOR_WORDS; i++) {
		const uint8_t * const b = &bytes[i * 4];
		const uint32_t word = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];

		if (word != (CP_TAG | (k << CP_TAG_SECTOR_SHIFT) | i)) {
			return CP_INDEX_BAD;
		}
	}
	return k;
}

// ------------------------------------------------------------------ the start and the end

// The screen, the FRT, SAROO's registers, cd_block_init() and PAT.BIN's place in the root (cd_reads').
void
cp_start(uint32_t *record, const char *version)
{
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H%s", version);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	record[CP_W_SAROO_ID] = SAROO_ID;
	record[CP_W_SAROO_CTRL] = SAROO_CTRL;

	cp_step("cd_block_init", 0);
	record[CP_W_INIT] = (uint32_t)cd_block_init();

	cp_step("root", 0);
	cdfs_init();

	cdfs_filelist_t root;

	cdfs_filelist_init(&root, _root_entries, ENTRIES_MAX);
	cdfs_filelist_root_read(&root);
	for (uint32_t i = 0; i < root.entries_count; i++) {
		if (strcmp(root.entries[i].name, PATTERN_FILE_NAME) == 0) {
			record[CP_W_FAD] = root.entries[i].starting_fad;
			record[CP_W_SIZE] = root.entries[i].size;
		}
	}
}

// The record to VDP2 VRAM for the emulator's dump, the back screen green, and the page every PAGE_FIELDS for good.
void
cp_finish(const uint32_t *record, uint32_t words, void (*page)(void))
{
	for (uint32_t w = 0; w < words; w++) {
		RECORD[w] = record[w];
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

	while (true) {
		page();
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
