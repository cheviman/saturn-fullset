/**
 *    Name:         cd_play_test.h
 *    Description:  How long a Play takes before its first sector, by where the pickup is (#833): the registers, the
 *                  commands, the cases, the waits and where the disc leaves what it measured. The one source for
 *                  main.c and sdk/tests/cd_play.py, which reads it.
 *    Version:      0.1.2
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_PLAY_TEST_H
#define CD_PLAY_TEST_H

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h), as cd_auth_test.h has them.
#define CP_DTR				0x0000UL
#define CP_HIRQ				0x0008UL
#define CP_CR1				0x0018UL
#define CP_CR2				0x001CUL
#define CP_CR3				0x0020UL
#define CP_CR4				0x0024UL

// HIRQ's bits (cd_auth_test.h): CMOK, the block takes a command; DRDY, data ready; CSCT, a sector was read; PEND, the
// play ended; EFLS, Auth Device's file system operation ended. A write to HIRQ clears the bits written 0.
#define CP_HIRQ_CMOK			0x0001UL
#define CP_HIRQ_DRDY			0x0002UL
#define CP_HIRQ_CSCT			0x0004UL
#define CP_HIRQ_PEND			0x0010UL
#define CP_HIRQ_EFLS			0x0200UL

// The commands and their operands as cd_auth_test.h has them (Janus's cd-block_cmds.c, the base's).
#define CP_CMD_GET_STATUS		0x0000UL
#define CP_CMD_GET_TOC			0x0200UL
#define CP_CMD_INIT			0x0400UL
#define CP_CMD_END_TRANSFER		0x0600UL
#define CP_CMD_PLAY			0x1000UL
#define CP_CMD_SET_CONNECTION		0x3000UL
#define CP_CMD_RESET_SELECTOR		0x4800UL
#define CP_CMD_AUTH_DEVICE		0xE000UL

#define CP_OPERAND_SHIFT		8
#define CP_RESET_ALL			0xFCUL
#define CP_INIT_CR4			0x050FUL
#define CP_FILTER			0
#define CP_POSITION_FAD			0x80UL	// CR1's and CR3's low byte: the value is a FAD or a count
// Play's mode, CR3's upper byte: 0, the pickup moves to the start and the range plays once (cd_auth's Play).
#define CP_PLAY_MODE			0x00UL
#define CP_TOC_WORDS_MAX		204	// 102 entries of 32 bits: tracks 1-99, first, last, lead-out
#define CP_TOC_LEADOUT			101	// the lead-out's entry, in 32-bit words
#define CP_FAD_MASK			0xFFFFFFUL
// A TOC entry's control/ADR byte is its top byte; control's bit 2 (0x40 in the byte) marks a data track. A game's
// disc has its data in track 1 and its music after: the cases stay in the data, before the first audio track.
#define CP_TOC_TRACKS			99
#define CP_TOC_CTRL_SHIFT		24
#define CP_TOC_CTRL_DATA		0x40UL
#define CP_TOC_NO_TRACK			0xFFFFFFFFUL
#define CP_STATUS_SHIFT			8
#define CP_STATUS_MASK			0x0FUL	// CR1's upper byte, low nibble: the drive's status
#define CP_STATUS_BUSY			0x00UL
#define CP_STATUS_SEEK			0x04UL
#define CP_STATUS_RETRY			0x08UL
#define CP_STATUS_REJECT		0xFFUL

// The block's power-on signature, "\0CDBLOCK" in CR1-CR4 (cd_onoff_test.h).
#define CP_SIG_CR1			0x0043UL
#define CP_SIG_CR2			0x4442UL
#define CP_SIG_CR3			0x4C4FUL
#define CP_SIG_CR4			0x434BUL

// The SMPC's CDON and CDOFF (ST-169-R1, Table 2.2, as cd_auth_test.h).
#define CP_SMPC_CDON			0x08UL
#define CP_SMPC_CDOFF			0x09UL

// SAROO's switch to the console's own block, as cd_auth does it: the ID "SR" at 0x25807000, SS_CTRL at 0x25897004
// with SAROO_EN (bit 15) cleared. Then CDOFF and CDON, so the first Play is the one after a spin-up cd_auth measured.
#define CP_SAROO_ID_ADDR		0x25807000UL
#define CP_SAROO_ID			0x5253UL
#define CP_SAROO_CTRL_ADDR		0x25897004UL
#define CP_SAROO_EN			0x8000UL

// The disc: its first sector at FAD 150 (LBA 0), then the program, then FAR.BIN, CP_FAR_SECTORS sectors of 2048
// bytes that cd_play.py writes, so the data track reaches about 50 minutes (FAD ~225300) and a seek can cross most of
// a disc's radius. The end is the lead-out's FAD from Get TOC.
#define CP_DISC_FIRST_FAD		150UL
#define CP_FAR_SECTORS			225000UL
#define CP_SECTOR_BYTES			2048UL

// A case: a Play of CP_PREP_SECTORS ending at the pause FAD F (a read, so the pickup is where a read leaves it), the
// drive left paused CP_SETTLE_FIELDS, then the timed Play of CP_PLAY_SECTORS from T. Or, for a case while playing, a
// Play of CP_LONG_SECTORS from F and, once CP_PLAYING_SECTORS sectors were read, the timed Play from T.
// The bases: FIRST, the disc's first sector after a read of CP_PREP_SECTORS; INNER, CP_INNER_OFFSET sectors in (one
// minute); MID, halfway to the end; OUTER, CP_OUTER_MARGIN sectors before the end; LAST, CP_END_MARGIN before the end,
// which leaves room for CP_PLAY_SECTORS. //? Whether the console's wait depends on how long the drive was paused is
// not measured: every case waits CP_SETTLE_FIELDS.
#define CP_PREP_SECTORS			8UL
#define CP_PLAY_SECTORS			16UL
#define CP_LONG_SECTORS			1000UL
#define CP_PLAYING_SECTORS		8UL
#define CP_INNER_OFFSET			4500UL
#define CP_OUTER_MARGIN			4500UL
#define CP_END_MARGIN			64UL
#define CP_SETTLE_FIELDS		30

#define CP_KIND_PAUSE			0
#define CP_KIND_PLAYING			1
#define CP_BASE_FIRST			0
#define CP_BASE_INNER			1
#define CP_BASE_MID			2
#define CP_BASE_OUTER			3
#define CP_BASE_LAST			4
// Virtua Cop's read that the native's seek of cd_play 0.1.0's figures hung (#833's trace on the native, 16-12-2026):
// a pause at FAD 0C88 after a Play that ended there, then Play from 0B7F (43 sectors there; the case times 16). With
// Virtua Cop's disc in the drive this is the game's own seek.
#define CP_BASE_FIXED			5
#define CP_FIXED_FAD			0x0C88
#define CP_FIXED_OFFSET			(0x0B7F - 0x0C88)

// The cases run CP_REPS times, every case once before any runs again (each case takes each position in the run).
#define CP_CASES			24
#define CP_REPS				3

// Waits, in fields (60 Hz NTSC), as cd_auth's.
#define CP_HELD_FIELDS			60
#define CP_SIG_WAIT_FIELDS		600
#define CP_DRIVE_WAIT_FIELDS		900
#define CP_POLL_FIELDS			2
#define CP_CMD_WAIT_FIELDS		120
#define CP_PLAY_WAIT_FIELDS		600
#define CP_AUTH_WAIT_FIELDS		900
#define CP_SMPC_WAIT_FIELDS		30
#define CP_TIMEOUT			0xFFFFFFFFUL
#define CP_NOT_WAITED			0xFFFFFFFEUL

// The FRT, at phi/128 (CPU_FRT_CLOCK_DIV_128): its 16 bits wrap every 313 ms at NTSC 320's clock, and the timed loop
// adds its steps up, so a wait doesn't wrap. Times go into the record in microseconds (cpu_perf_ticks_us).

// The record, in VDP2 VRAM bank B0's last 8 KB, which the emulator's --dump writes as vdp2-vram.bin (as cd_auth's).
// 32-bit words, big-endian. A timed Play's slot (CP_T_WORDS):
//	CP_T_FROM_REQ	the pause FAD the case asked for (F)
//	CP_T_TO		the Play's start (T)
//	CP_T_FROM	Get CD Status just before the Play: the status byte << 24 | the pickup's FAD
//	CP_T_PLAY_CR1	the Play's answer, CR1
//	CP_T_FIRST_US	microseconds from the Play's write to the first CSCT, or CP_TIMEOUT
//	CP_T_PEND_US	and to PEND, or CP_TIMEOUT
//	CP_T_PEND_FIELDS the fields to PEND (cd_auth's measure), or CP_TIMEOUT
//	CP_T_CSCT	the CSCTs seen until PEND (two between two looks count once)
//	CP_T_AFTER	Get CD Status after PEND: status << 24 | FAD
//	CP_T_SEQ	the statuses Get CD Status gave while the Play ran, each one that differs from the one before it,
//			up to CP_SEQ_MAX: the first in the top byte, CP_SEQ_NONE where there are fewer
//	CP_T_SEQ_US	CP_SEQ_MAX words: microseconds from the Play's write to the Get CD Status answer that first
//			gave each of them
// Get CD Status goes out again and again while the Play runs (0.1.2), as a game polls while it waits.
// While playing, the first CSCT may be a sector of the Play before: its PEND is what counts.
#define CP_RECORD_OFFSET		0x5E000
#define CP_PATH_NATIVE			0
#define CP_PATH_SAROO			1

#define CP_T_FROM_REQ			0
#define CP_T_TO				1
#define CP_T_FROM			2
#define CP_T_PLAY_CR1			3
#define CP_T_FIRST_US			4
#define CP_T_PEND_US			5
#define CP_T_PEND_FIELDS		6
#define CP_T_CSCT			7
#define CP_T_AFTER			8
#define CP_T_SEQ			9
#define CP_T_SEQ_US			10
#define CP_SEQ_MAX			4
#define CP_SEQ_NONE			0xFFUL
#define CP_T_WORDS			(CP_T_SEQ_US + CP_SEQ_MAX)

// The slots: the control after the spin-up (Play of 16 from FAD 150 from the pause the drive came to after CDON: 14
// and 16 fields to PEND on the console, cd_auth 0.1.0 and 0.1.1), the control after Auth Device (the same Play: 66
// and 65 fields), then the cases, rep by rep.
#define CP_SLOT_SPINUP			0
#define CP_SLOT_AUTH			1
#define CP_SLOT_CASES			2
#define CP_SLOTS			(CP_SLOT_CASES + CP_CASES * CP_REPS)

#define CP_W_PATH			0
#define CP_W_SAROO_ID			1
#define CP_W_CTRL_BEFORE		2
#define CP_W_CTRL_AFTER			3
#define CP_W_SIG_FIELDS			4
#define CP_W_DRIVE_FIELDS		5
#define CP_W_DRIVE			6	// Get CD Status once the drive came up: status << 24 | FAD
#define CP_W_TOC_FIELDS			7
#define CP_W_LEADOUT			8	// the lead-out's FAD
#define CP_W_EFLS_FIELDS		9
#define CP_W_DATA_END			10	// where the cases' disc ends: the first audio track's FAD, or the lead-out's
#define CP_W_KIND			11	// the cases' kind, base from, base to and offset: CP_CASES words each
#define CP_W_FROM_BASE			(CP_W_KIND + CP_CASES)
#define CP_W_TO_BASE			(CP_W_FROM_BASE + CP_CASES)
#define CP_W_OFFSET			(CP_W_TO_BASE + CP_CASES)
#define CP_W_SLOTS			(CP_W_OFFSET + CP_CASES)
#define CP_W_DONE			(CP_W_SLOTS + CP_SLOTS * CP_T_WORDS)
#define CP_RECORD_WORDS			(CP_W_DONE + 1)
#define CP_RECORD_WORDS_MAX		2048	// 8 KB, to bank B0's end (0x60000)
#define CP_DONE				0x504C4159UL	/* "PLAY" */

#endif /* !CD_PLAY_TEST_H */
