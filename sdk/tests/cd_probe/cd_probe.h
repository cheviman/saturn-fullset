/**
 *    Name:         cd_probe.h
 *    Description:  What the CD block probes share (#652, #834): the pattern file, the CD block's registers and the
 *                  commands the discs send themselves, the field and FRT clocks, a command with its answer, a sector
 *                  told by its own words, the record and the screen. cd_replay and cd_wait build cd_probe.c with their
 *                  own main.c; sdk/tests/cd_probe.py reads the CP_ defines.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Taken from sdk/tests/cd_reads (cd_reads_test.h and main.c, 0.1.0), which ran on the console's own block on
 *    15-12-2026: the same pattern, registers, commands and waits, so what those passes measured holds here.
 */

#ifndef CD_PROBE_H
#define CD_PROBE_H

#include <stdbool.h>
#include <stdint.h>

// The pattern file, PAT.BIN in the disc's root, written by cd_probe.py: sectors of 2048 bytes, each 512 32-bit
// big-endian words, word i of sector k = CP_TAG | (k << CP_TAG_SECTOR_SHIFT) | i. A sector that came whole is told by
// its own words: which of the file's sectors it is, and that none of its bytes is another's.
#define CP_SECTOR_BYTES			2048
#define CP_SECTOR_WORDS			(CP_SECTOR_BYTES / 4)
#define CP_TAG				0x5A000000UL
#define CP_TAG_MASK			0xFF000000UL
#define CP_TAG_SECTOR_SHIFT		12
#define CP_TAG_SECTOR_MASK		0xFFFUL
#define CP_INDEX_BAD			0xFFFFUL	// a sector whose words aren't one of the file's whole
#define PATTERN_FILE_NAME		"PAT.BIN"	// not CP_: cd_probe.py reads only the numbers

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h), as cd_reads_test.h has them.
#define CP_DTR				0x0000UL
#define CP_HIRQ				0x0008UL
#define CP_CR1				0x0018UL
#define CP_CR2				0x001CUL
#define CP_CR3				0x0020UL
#define CP_CR4				0x0024UL

// HIRQ's bits (cd_reads_test.h): CMOK, the block takes a command; DRDY, data ready to transfer; CSCT, a sector was
// read; PEND, the play ended. A write to HIRQ clears the bits written 0 (cr_latches): a bit is cleared with a plain
// write, never a read-modify-write.
#define CP_HIRQ_CMOK			0x0001UL
#define CP_HIRQ_DRDY			0x0002UL
#define CP_HIRQ_CSCT			0x0004UL
#define CP_HIRQ_PEND			0x0010UL

// The commands, CR1's upper byte (Janus's cd-block_cmds.c, the base's; cd_reads_test.h).
// //? No manual in our set describes the CD block's commands.
//	Get CD Status			0000 0000 0000 0000
//	End Data Transfer		0600 0000 0000 0000
//	Play Disc			10 80+FAD / 80+count	mode 0
//	Set CD Device Connection	3000 0000 ff00 0000	the filter in CR3's upper byte
//	Reset Selector			48ff 0000 pp00 0000	FC: every partition and filter, 00: the partition in CR3
//	Get Sector Number		5100 0000 pp00 0000	CR4 of the answer, the partition's sectors
//	Get Sector Data			6100 oooo pp00 nnnn	offset, partition, count; the sectors stay
//	Delete Sector Data		6200 oooo pp00 nnnn	the same, deleted without a transfer
//	Get Then Delete Sector Data	6300 oooo pp00 nnnn	what Janus's transfer sends
#define CP_CMD_GET_STATUS		0x0000UL
#define CP_CMD_END_TRANSFER		0x0600UL
#define CP_CMD_PLAY			0x1000UL
#define CP_CMD_SET_CONNECTION		0x3000UL
#define CP_CMD_RESET_SELECTOR		0x4800UL
#define CP_CMD_GET_SECTOR_NUMBER	0x5100UL
#define CP_CMD_GET_DATA			0x6100UL
#define CP_CMD_DELETE_DATA		0x6200UL
#define CP_CMD_GET_DELETE_DATA		0x6300UL
#define CP_OPERAND_SHIFT		8
#define CP_RESET_ALL			0xFCUL
#define CP_RESET_PARTITION		0x00UL
#define CP_FILTER			0
#define CP_PARTITION			0
#define CP_POSITION_FAD			0x80UL	// CR1's and CR3's low byte: the value is a FAD or a count
#define CP_PLAY_MODE			0x00UL
#define CP_STATUS_SHIFT			8
#define CP_STATUS_MASK			0x0FUL	// CR1's upper byte, low nibble: the drive's status
#define CP_STATUS_BUSY			0x00UL
#define CP_STATUS_PLAY			0x03UL
#define CP_STATUS_SEEK			0x04UL
#define CP_STATUS_RETRY			0x08UL
// CR1's upper byte's top bit: the command wasn't carried out, ask again (#834: 0x83, WAIT over PLAY, on the
// console's own block); Janus's cd_block_cmd_execute() tests the same bit (CD_STATUS_WAIT).
#define CP_STATUS_WAIT			0x80UL
#define CP_STATUS_REJECT		0xFFUL

// The waits, in fields of the VDP2's vertical blank (polled), each with a limit (cd_reads_test.h's).
#define CP_CMD_WAIT_FIELDS		120
#define CP_SECTOR_WAIT_FIELDS		120
#define CP_DRDY_WAIT_FIELDS		60
#define CP_DRIVE_WAIT_FIELDS		600
#define CP_POLL_FIELDS			2
// A wait that ran out, in a record word that otherwise holds the fields or ticks it took; a wait not run.
#define CP_TIMEOUT			0xFFFFFFFFUL
#define CP_NOT_WAITED			0xFFFFFFFEUL
// The FRT at CPU_FRT_CLOCK_DIV_32: a wait in ticks, at most CP_TICKS_MAX.
#define CP_TICKS_MAX			0xFFFFFFUL

// The record, in VDP2 VRAM bank B0's last 8 KB, which the emulator's --dump writes as vdp2-vram.bin (cd_reads'). 32-bit
// words, big-endian. A command slot (CP_CMD_WORDS): the fields until CMOK or CP_TIMEOUT, CR1-CR4 after.
#define CP_RECORD_OFFSET		0x5E000
#define CP_RECORD_WORDS_MAX		2048	// 8 KB, to bank B0's end (0x60000)
#define CP_CMD_WORDS			5
#define CP_C_FIELDS			0
#define CP_C_CR				1
#define CP_W_SAROO_ID			0
#define CP_W_SAROO_CTRL			1
#define CP_W_INIT			2	// cd_block_init()'s return
#define CP_W_FAD			3	// PAT.BIN's first sector, 0 when the root doesn't hold it
#define CP_W_SIZE			4
#define CP_W_PROBE			5	// the probe's own words from here
#define CP_DONE				0x50524F42UL	/* "PROB" */

// SAROO's registers (cd_reads_test.h): its ID, and its control register (SS_CTRL), 3000 once SAROO has handed the bus
// to the console's own block (cd_auth, cd_reads on a CD-R). The disc only reads them.
#define CP_SAROO_ID_ADDR		0x25807000UL
#define CP_SAROO_CTRL_ADDR		0x25897004UL

// ------------------------------------------------------------------ the C side


#define CD_PROBE_REG16(off)			(*(volatile uint16_t *)CD_BLOCK(off))

#define CD_PROBE_STEP_ROW			28
#define CD_PROBE_NUMBER_TEXT			12

typedef struct {
	uint32_t fields;
	bool in_vblank;
} cp_field_clock_t;

// FRT ticks summed from its 16-bit steps, so a long wait doesn't wrap; saturates at CP_TICKS_MAX.
typedef struct {
	uint32_t ticks;
	uint16_t last;
} cp_ticks_t;

void cp_field_clock_start(cp_field_clock_t *clock);
void cp_field_clock_poll(cp_field_clock_t *clock);
void cp_fields_wait(uint32_t fields);

void cp_ticks_start(cp_ticks_t *t);
uint32_t cp_ticks_poll(cp_ticks_t *t);

void cp_step(const char *what, uint32_t n);

uint32_t cp_hirq_wait(uint16_t bits, uint32_t limit);
void cp_hirq_clear(uint16_t bits);
void cp_command(uint32_t *slot, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4);
uint32_t cp_status(const uint32_t *slot);
bool cp_answered(const uint32_t *slot);
void cp_play(uint32_t *slot, uint32_t fad, uint32_t count);
uint32_t cp_sectors_held(void);
bool cp_drive_wait(void);
void cp_between(void);
void cp_connect(void);

void cp_sector_read(uint8_t *sector);
uint32_t cp_index_of(const uint8_t *bytes, uint32_t sectors);

void cp_start(uint32_t *record, const char *version);
void cp_finish(const uint32_t *record, uint32_t words, void (*page)(void));
const char *cp_nt(uint32_t value, char *text);
const char *cp_ht(uint32_t value, char *text);


#endif /* !CD_PROBE_H */
