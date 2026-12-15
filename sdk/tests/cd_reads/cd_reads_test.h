/**
 *    Name:         cd_reads_test.h
 *    Description:  Reads of a pattern file through the CD block (#821): the pattern, the registers, the commands, the
 *                  waits, the passes and where the disc leaves what it read. The one source for main.c and
 *                  sdk/tests/cd_reads.py, which reads it.
 *    Version:      0.1.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_READS_TEST_H
#define CD_READS_TEST_H

// The pattern file, PAT.BIN in the disc's root, written by cd_reads.py (CD_READS_DATA): CR_SECTORS sectors of 2048
// bytes, each 512 32-bit big-endian words, word i of sector k = CR_TAG | (k << CR_TAG_SECTOR_SHIFT) | i. A sector
// that came whole is told by its own words: which of the file's sectors it is, and that none of its bytes is another's.
#define CR_SECTORS			48
#define CR_SECTOR_BYTES			2048
#define CR_SECTOR_WORDS			(CR_SECTOR_BYTES / 4)
#define CR_TAG				0x5A000000UL
#define CR_TAG_MASK			0xFF000000UL
#define CR_TAG_SECTOR_SHIFT		12
#define CR_TAG_SECTOR_MASK		0xFFFUL
#define CR_TAG_WORD_MASK		0xFFFUL
#define PATTERN_FILE_NAME		"PAT.BIN"	// not CR_: cd_reads.py reads only the numbers

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h), as cd_auth_test.h has them.
#define CR_DTR				0x0000UL
#define CR_HIRQ				0x0008UL
#define CR_CR1				0x0018UL
#define CR_CR2				0x001CUL
#define CR_CR3				0x0020UL
#define CR_CR4				0x0024UL

// HIRQ's bits (cd_auth_test.h): CMOK, the block takes a command; DRDY, data ready to transfer; CSCT, a sector was
// read; PEND, the play ended. A write to HIRQ clears the bits written 0 (cr_latches): the disc clears a bit with a
// plain write, never with a read-modify-write.
#define CR_HIRQ_CMOK			0x0001UL
#define CR_HIRQ_DRDY			0x0002UL
#define CR_HIRQ_CSCT			0x0004UL
#define CR_HIRQ_PEND			0x0010UL

// The commands the disc sends itself, CR1's upper byte (Janus's cd-block_cmds.c, the base's; cd_auth_test.h).
// //? No manual in our set describes the CD block's commands.
//	Get CD Status			0000 0000 0000 0000
//	End Data Transfer		0600 0000 0000 0000
//	Play Disc			10 80+FAD / 80+count	as cd_auth's, mode 0
//	Set CD Device Connection	3000 0000 ff00 0000	the filter in CR3's upper byte
//	Reset Selector			48ff 0000 pp00 0000	the flags in CR1's low byte (FC: every partition and
//							filter, 00: the partition in CR3's upper byte)
//	Get Sector Number		5100 0000 pp00 0000	CR4 of the answer, the partition's sectors
//	Get Then Delete Sector Data	6300 oooo pp00 nnnn	offset, partition, count: what Janus's transfer sends
#define CR_CMD_GET_STATUS		0x0000UL
#define CR_CMD_END_TRANSFER		0x0600UL
#define CR_CMD_PLAY			0x1000UL
#define CR_CMD_SET_CONNECTION		0x3000UL
#define CR_CMD_RESET_SELECTOR		0x4800UL
#define CR_CMD_GET_SECTOR_NUMBER	0x5100UL
#define CR_CMD_GET_DELETE_DATA		0x6300UL
#define CR_OPERAND_SHIFT		8
#define CR_RESET_ALL			0xFCUL
#define CR_RESET_PARTITION		0x00UL
#define CR_FILTER			0
#define CR_PARTITION			0
#define CR_POSITION_FAD			0x80UL	// CR1's and CR3's low byte: the value is a FAD or a count
#define CR_PLAY_MODE			0x00UL
#define CR_STATUS_SHIFT			8
#define CR_STATUS_MASK			0x0FUL	// CR1's upper byte, low nibble: the drive's status
#define CR_STATUS_BUSY			0x00UL
#define CR_STATUS_PAUSE			0x01UL
#define CR_STATUS_PLAY			0x03UL
#define CR_STATUS_SEEK			0x04UL
#define CR_STATUS_RETRY			0x08UL
#define CR_STATUS_REJECT		0xFFUL

// What each pass plays, from the file's first sector:
//	J: Janus's own calls, cd_block_sectors_read()'s sequence with its one unbounded wait bounded here: Reset
//	   Selector (0, 0), Set CD Device Connection (0), Play CR_PLAY_SECTORS, then for each sector Get Sector Number
//	   until it isn't 0 and cd_block_transfer_data() of one sector.
//	C: the same play, with the transfer by the disc: DRDY cleared by a plain write, Get Then Delete Sector Data of
//	   one sector, DRDY waited for alone and timed, the sector's words, End Data Transfer, DRDY cleared.
//	R: #652's case (Daytona's loader): Play CR_PLAY_SECTORS, Get Sector Number until it holds CR_R_FIRST, then Play
//	   from the same start for CR_PLAY_SECTORS less what it held, no sector deleted; then the partition's sectors,
//	   taken as C takes them once the count stops moving.
//	S: codec/stream.c's read again: Play CR_PLAY_SECTORS, CR_S_FIRST taken, then the stream's halt (Janus's
//	   cd_block_cdda_pause(), Get CD Status until the drive isn't playing), Reset Selector of the partition, Set CD
//	   Device Connection and Play from the next sector for the rest; the rest taken as C takes them.
// Between passes: cd_block_cdda_pause(), the drive waited for, Reset Selector (FC).
#define CR_PLAY_SECTORS			32
#define CR_R_FIRST			8
#define CR_S_FIRST			4
#define CR_PASS_J			0
#define CR_PASS_C			1
#define CR_PASS_R			2
#define CR_PASS_S			3
#define CR_PASSES			4

// The waits, in fields of the VDP2's vertical blank (polled), each with a limit: a disc that waits on the block
// shows where it stopped instead of hanging. A sector at 2x comes every 1/150 s; the console took ~130-160 ms to its
// first after a play from a pause (#634).
#define CR_CMD_WAIT_FIELDS		120
#define CR_SECTOR_WAIT_FIELDS		120
#define CR_DRDY_WAIT_FIELDS		60
#define CR_DRIVE_WAIT_FIELDS		600
#define CR_POLL_FIELDS			2
#define CR_SETTLE_FIELDS		30	// R: the count stopped moving for this long
#define CR_SETTLE_WAIT_FIELDS		600
// A wait that ran out, in a record word that otherwise holds the fields it took; a wait not run.
#define CR_TIMEOUT			0xFFFFFFFFUL
#define CR_NOT_WAITED			0xFFFFFFFEUL
// The FRT at CPU_FRT_CLOCK_DIV_32: a DRDY wait in ticks, at most CR_TICKS_MAX.
#define CR_TICKS_MAX			0xFFFFFFUL

// The index the record keeps for a sector: which of the file's sectors it is, or CR_INDEX_BAD when its words aren't
// one of the file's sectors whole, CR_INDEX_NONE where no sector was taken.
#define CR_INDEX_BAD			0xFFUL
#define CR_INDEX_NONE			0xFEUL
#define CR_INDEX_SLOTS			48
#define CR_INDEX_WORDS			(CR_INDEX_SLOTS / 4)

// The record, in VDP2 VRAM bank B0's last 8 KB, which the emulator's --dump writes as vdp2-vram.bin (cd_auth's).
// 32-bit words, big-endian. A command slot (CR_CMD_WORDS): the fields until CMOK or CR_TIMEOUT, CR1-CR4 after.
#define CR_RECORD_OFFSET		0x5E000
#define CR_CMD_WORDS			5
#define CR_C_FIELDS			0
#define CR_C_CR				1

// A pass (CR_PASS_WORDS): the sectors taken, those not whole, the waits that ran out, Janus's calls that returned an
// error and the last one's value, the most FRT ticks from Get Then Delete Sector Data to DRDY (C, R, S), HIRQ before
// the first transfer, what R's first Get Sector Number held, the last command that timed out or was refused, and
// each sector's index in the order taken, four to a word, the first in the upper byte.
#define CR_P_GOT			0
#define CR_P_BAD			1
#define CR_P_TIMEOUTS			2
#define CR_P_ERRORS			3
#define CR_P_ERROR_LAST			4
#define CR_P_DRDY_MAX			5
#define CR_P_HIRQ_FIRST			6
#define CR_P_HELD			7
#define CR_P_FAILED			8
#define CR_P_INDEX			(CR_P_FAILED + CR_CMD_WORDS)
#define CR_PASS_WORDS			(CR_P_INDEX + CR_INDEX_WORDS)

#define CR_W_SAROO_ID			0
#define CR_W_SAROO_CTRL			1
#define CR_W_INIT			2	// cd_block_init()'s return
#define CR_W_FAD			3	// PAT.BIN's first sector, 0 when the root doesn't hold it
#define CR_W_SIZE			4
#define CR_W_PASS			5
#define CR_W_DONE			(CR_W_PASS + CR_PASSES * CR_PASS_WORDS)
#define CR_RECORD_WORDS			(CR_W_DONE + 1)
#define CR_RECORD_WORDS_MAX		2048	// 8 KB, to bank B0's end (0x60000)
#define CR_DONE				0x52454144UL	/* "READ" */

// SAROO's registers (cd_auth_test.h): its ID, and its control register, whose bit 15 is set while SAROO answers in
// the CD block's place. The disc only reads them: booted from the console's drive SAROO has already handed the
// bus to the console's own block; booted from SAROO's SD the passes are SAROO's.
#define CR_SAROO_ID_ADDR		0x25807000UL
#define CR_SAROO_CTRL_ADDR		0x25897004UL

#endif /* !CD_READS_TEST_H */
