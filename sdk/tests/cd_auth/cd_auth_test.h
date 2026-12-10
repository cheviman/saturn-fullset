/**
 *    Name:         cd_auth_test.h
 *    Description:  A data read with no Auth Device, asked of the console's own CD block (#651): the registers, the
 *                  commands as the boot ROM 1.003 sends them, the waits, the passes and where the disc leaves what it
 *                  read. The one source for main.c and sdk/tests/cd_auth.py, which reads it.
 *    Version:      0.1.1
 *    Created:      10-12-2026
 *    Modified:     10-12-2026 (0.1.1: DRDY cleared before a transfer, HIRQ kept, a second read with no Auth Device)
 *    Author:       Sebastian Toyos
 */

#ifndef CD_AUTH_TEST_H
#define CD_AUTH_TEST_H

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h): DTR at 0x00, HIRQ at 0x08, CR1-CR4
// 16 bits wide and 4 bytes apart from 0x18 (Janus's cd-block-internal.h, the base's; cd_onoff_test.h).
#define CA_DTR				0x0000UL
#define CA_HIRQ				0x0008UL
#define CA_CR1				0x0018UL
#define CA_CR2				0x001CUL
#define CA_CR3				0x0020UL
#define CA_CR4				0x0024UL

// HIRQ's bits the disc looks at (emu/src/system_bus/system_bus.h, CD_HIRQ_*, as Janus's cd-block uses them): CMOK,
// the block takes a command; DRDY, data ready to transfer; CSCT, a sector was read; PEND, the play ended; EFLS, a
// file system operation (Auth Device's) ended. A write to HIRQ clears the bits written 0 (cr_latches).
// The host clears DRDY before Get TOC and Get Sector Data: Janus's cd_block_cmd_data_transfer_end clears it itself
// after End Data Transfer, and 0.1.0, which didn't, read its control's bytes on the console before they were there
// ("........v...." for "SEGA SEGASATURN ", 16 sectors counted). HIRQ is kept as the block left it after the TOC's
// End Data Transfer and before each pass's data command, to see whether DRDY was still set.
#define CA_HIRQ_CMOK			0x0001UL
#define CA_HIRQ_DRDY			0x0002UL
#define CA_HIRQ_CSCT			0x0004UL
#define CA_HIRQ_PEND			0x0010UL
#define CA_HIRQ_EFLS			0x0200UL

// The commands, CR1-CR4 as the boot ROM 1.003 sends them to the native's block (chevoz_headless --events=0-699,
// hello on "Sega Saturn BIOS (1.003) (J).bin", 10-12-2026); the codes and their operands are Janus's cd-block_cmds.c
// (the base's). //? No manual in our set describes the CD block's commands. Once, in this order:
//	Abort File		7500 0000 0000 0000
//	End Data Transfer	0600 0000 0000 0000
//	Get Hardware Info	0100 0000 0000 0000
//	Get Copy Error		6700 0000 0000 0000
//	Reset Selector		48FC 0000 0000 0000	the flags in CR1's low byte, FC: every partition and filter
//	Get TOC			0200 0000 0000 0000	DRDY, then CR2 words through DTR; End Data Transfer
//	Get Session Info	0300 and 0301		the session in CR1's low byte
// then the read, which 1.003 repeats 15 times from FAD 150+n for 16-n sectors (n = 0 to 14); the disc sends n = 0:
//	Initialize CD System	0400 0000 0000 050F
//	Set CD Device Connection 3000 0000 0000 0000	the filter in CR3's upper byte, 0
//	Get Session Info	0300 and 0301
//	Play Disc		1080 0096 0080 0010	CR1's low byte 80 + CR2: the start, a FAD (150); CR3's upper byte
//							the mode (0), its low byte 80 + CR4: the end, a count (16 sectors)
//	Get Sector Number	5100 0000 0000 0000	the partition in CR3's upper byte, 0; CR4 of the answer, its sectors
// 1.003 sends Get Sector Number once its HIRQ shows PEND and CSCT (it reads 0FD4) and the periodic report the
// pickup past the range; the disc waits for PEND.
// The ROM 1.00 (J) sends the same with Auth Device (E000 0000 0000 0000) and Get Auth Status (E100 0000 0000 0000) after
// the first Get Session Info's: that is the control pass. Get Auth Status's CR2 is the disc's type (Janus's
// cd_block_cmd_auth_check): 0 none or not authenticated, 1 audio CD, 2 data CD, 3 a copy, 4 a Saturn disc.
#define CA_CMD_GET_STATUS		0x0000UL
#define CA_CMD_GET_HW_INFO		0x0100UL
#define CA_CMD_GET_TOC			0x0200UL
#define CA_CMD_GET_SESSION		0x0300UL
#define CA_CMD_INIT			0x0400UL
#define CA_CMD_END_TRANSFER		0x0600UL
#define CA_CMD_PLAY			0x1000UL
#define CA_CMD_SET_CONNECTION		0x3000UL
#define CA_CMD_RESET_SELECTOR		0x4800UL
#define CA_CMD_GET_SECTOR_NUMBER	0x5100UL
#define CA_CMD_SET_SECTOR_LENGTH	0x6000UL
#define CA_CMD_GET_SECTOR_DATA		0x6100UL
#define CA_CMD_GET_COPY_ERROR		0x6700UL
#define CA_CMD_ABORT_FILE		0x7500UL
#define CA_CMD_AUTH_DEVICE		0xE000UL
#define CA_CMD_GET_AUTH_STATUS		0xE100UL

#define CA_OPERAND_SHIFT		8
#define CA_SESSION_FIRST		0x00UL
#define CA_SESSION_SECOND		0x01UL
#define CA_RESET_ALL			0xFCUL
#define CA_INIT_CR4			0x050FUL
#define CA_FILTER			0
#define CA_PARTITION			0
#define CA_POSITION_FAD			0x80UL	// CR1's and CR3's low byte: the value is a FAD or a count
#define CA_PLAY_FAD			150UL	// LBA 0, the disc's first sector (its IP.BIN's "SEGA SEGASATURN ")
#define CA_PLAY_SECTORS			16UL
#define CA_PLAY_MODE			0x00UL
#define CA_SECTOR_LENGTH_2048		0
#define CA_DATA_SECTORS			1
#define CA_DATA_WORDS			8	// the first sector's first 16 bytes, 16 bits through DTR at a time
#define CA_TOC_WORDS_MAX		204	// 102 entries of 32 bits: tracks 1-99, first, last, lead-out
#define CA_TOC_TRACK1			0	// the entry, in 32-bit words, of track 1
#define CA_TOC_LEADOUT			101	// and of the lead-out
#define CA_STATUS_SHIFT			8
#define CA_STATUS_MASK			0x0FUL	// CR1's upper byte, low nibble: the drive's status
#define CA_STATUS_BUSY			0x00UL
#define CA_STATUS_PAUSE			0x01UL
#define CA_STATUS_STANDBY		0x02UL
#define CA_STATUS_PLAY			0x03UL
#define CA_STATUS_SEEK			0x04UL
#define CA_STATUS_RETRY			0x08UL
#define CA_STATUS_REJECT		0xFFUL	// CR1's upper byte when the block refused the command

// The block's power-on signature, "\0CDBLOCK" in CR1-CR4 (cd_onoff_test.h: the console showed it ~27 fields after
// CDON, #280).
#define CA_SIG_CR1			0x0043UL
#define CA_SIG_CR2			0x4442UL
#define CA_SIG_CR3			0x4C4FUL
#define CA_SIG_CR4			0x434BUL

// The SMPC (ST-169-R1, as cd_onoff_test.h has it): CDON 0x08, CDOFF 0x09, INTBACK 0x10 with IREG0-2 01 00 F0 for the
// status alone (p.42); OREG31 holds the command a command ran (Table 2.2); OREG10's fixed bits and DOTSEL (p.40) and
// OREG11's CDRES (b6). The controls: OREG31 for each command, OREG10's fixed bits and DOTSEL 0 at 320 dots.
#define CA_SMPC_CDON			0x08UL
#define CA_SMPC_CDOFF			0x09UL
#define CA_SMPC_INTBACK			0x10UL
#define CA_INTBACK_IREG0		0x01UL
#define CA_INTBACK_IREG1		0x00UL
#define CA_INTBACK_IREG2		0xF0UL
#define CA_OREG10_FIXED_MASK		0xB4UL
#define CA_OREG10_FIXED			0x34UL
#define CA_OREG10_DOTSEL		0x40UL
#define CA_OREG11_CDRES			0x40UL

// SAROO's switch to the console's own block, as cr_latches and cd_onoff do it (cr_latches_test.h has the sources):
// the ID "SR" at 0x25807000, SS_CTRL at 0x25897004 with SAROO_EN (bit 15) cleared. Then, on both paths, CDOFF and
// CDON: the block the disc reads is the console's own (or the emulator's) as it comes up from reset, with whatever
// disc its drive holds and nothing sent to it since, as a console's block is when a boot ROM starts. With SAROO that
// disc is the one in the console's own drive, not the one SAROO booted.
#define CA_SAROO_ID_ADDR		0x25807000UL
#define CA_SAROO_ID			0x5253UL
#define CA_SAROO_CTRL_ADDR		0x25897004UL
#define CA_SAROO_EN			0x8000UL

// Waits, in fields (60 Hz NTSC). //? How long the console's drive takes to spin a disc up after CDON is not measured
// (#280's drive was empty): the drive wait polls Get CD Status every CA_POLL_FIELDS until the drive pauses or stands
// by, for at most CA_DRIVE_WAIT_FIELDS. Auth Device reads the disc: its EFLS is looked for CA_AUTH_WAIT_FIELDS.
#define CA_HELD_FIELDS			60
#define CA_SIG_WAIT_FIELDS		600
#define CA_DRIVE_WAIT_FIELDS		900
#define CA_POLL_FIELDS			2
#define CA_CMD_WAIT_FIELDS		120
#define CA_PLAY_WAIT_FIELDS		600
#define CA_AUTH_WAIT_FIELDS		900
#define CA_SMPC_WAIT_FIELDS		30
// A wait that ran out, in a record word that otherwise holds the fields it took; a wait not run.
#define CA_TIMEOUT			0xFFFFFFFFUL
#define CA_NOT_WAITED			0xFFFFFFFEUL

// The record, in VDP2 VRAM bank B0's last 8 KB, which the emulator's --dump writes as vdp2-vram.bin (as cd_load's:
// cd_onoff's 512 bytes hold too few words for two passes). 32-bit words, big-endian:
//	a command slot (CA_CMD_WORDS): the fields until CMOK or CA_TIMEOUT, CR1-CR4 after
//	an SMPC slot (CA_SMPC_WORDS): the fields until SF fell or CA_TIMEOUT, OREG31, then INTBACK's SF fields, OREG10,
//		OREG11
//	a pass (CA_PASS_WORDS): the read 1.003 makes, from Reset Selector to the first sector's first bytes
#define CA_RECORD_OFFSET		0x5E000
#define CA_PATH_NATIVE			0
#define CA_PATH_SAROO			1

#define CA_CMD_WORDS			5
#define CA_SMPC_WORDS			5
#define CA_C_FIELDS			0
#define CA_C_CR				1
#define CA_S_SF				0
#define CA_S_OREG31			1
#define CA_S_INTBACK_SF			2
#define CA_S_OREG10			3
#define CA_S_OREG11			4

// A pass: Reset Selector (FC), Initialize CD System, Set CD Device Connection, Get Session Info 0 and 1, Play Disc;
// the fields to PEND and the CSCTs seen on the way; Get CD Status (where the pickup is); Get Sector Number; HIRQ; and
// when partition 0 holds a sector, Set Sector Length, Get Sector Data, the fields to DRDY, the first CA_DATA_WORDS words
// as two words a record word, End Data Transfer.
#define CA_P_SELECTOR			0
#define CA_P_INIT			(CA_P_SELECTOR + CA_CMD_WORDS)
#define CA_P_CONNECTION			(CA_P_INIT + CA_CMD_WORDS)
#define CA_P_SESSION_0			(CA_P_CONNECTION + CA_CMD_WORDS)
#define CA_P_SESSION_1			(CA_P_SESSION_0 + CA_CMD_WORDS)
#define CA_P_PLAY			(CA_P_SESSION_1 + CA_CMD_WORDS)
#define CA_P_PEND_FIELDS		(CA_P_PLAY + CA_CMD_WORDS)
#define CA_P_CSCT			(CA_P_PEND_FIELDS + 1)
#define CA_P_STATUS			(CA_P_CSCT + 1)
#define CA_P_SECTORS			(CA_P_STATUS + CA_CMD_WORDS)
#define CA_P_HIRQ_DATA			(CA_P_SECTORS + CA_CMD_WORDS)
#define CA_P_LENGTH			(CA_P_HIRQ_DATA + 1)
#define CA_P_DATA_CMD			(CA_P_LENGTH + CA_CMD_WORDS)
#define CA_P_DATA_FIELDS		(CA_P_DATA_CMD + CA_CMD_WORDS)
#define CA_P_DATA			(CA_P_DATA_FIELDS + 1)
#define CA_P_DATA_END			(CA_P_DATA + CA_DATA_WORDS / 2)
#define CA_PASS_WORDS			(CA_P_DATA_END + CA_CMD_WORDS)

#define CA_W_PATH			0
#define CA_W_SAROO_ID			1
#define CA_W_CTRL_BEFORE		2
#define CA_W_CTRL_AFTER			3
#define CA_W_SMPC_START			4
#define CA_W_SMPC_OFF			(CA_W_SMPC_START + CA_SMPC_WORDS)
#define CA_W_SMPC_ON			(CA_W_SMPC_OFF + CA_SMPC_WORDS)
#define CA_W_SIG_FIELDS			(CA_W_SMPC_ON + CA_SMPC_WORDS)
#define CA_W_DRIVE_FIELDS		(CA_W_SIG_FIELDS + 1)
#define CA_W_DRIVE			(CA_W_DRIVE_FIELDS + 1)
#define CA_W_ABORT			(CA_W_DRIVE + CA_CMD_WORDS)
#define CA_W_END_1			(CA_W_ABORT + CA_CMD_WORDS)
#define CA_W_HW				(CA_W_END_1 + CA_CMD_WORDS)
#define CA_W_COPY_ERROR			(CA_W_HW + CA_CMD_WORDS)
#define CA_W_SELECTOR			(CA_W_COPY_ERROR + CA_CMD_WORDS)
#define CA_W_TOC			(CA_W_SELECTOR + CA_CMD_WORDS)
#define CA_W_TOC_FIELDS			(CA_W_TOC + CA_CMD_WORDS)
#define CA_W_TOC_TRACK1			(CA_W_TOC_FIELDS + 1)
#define CA_W_TOC_LEADOUT		(CA_W_TOC_TRACK1 + 1)
#define CA_W_END_2			(CA_W_TOC_LEADOUT + 1)
#define CA_W_TOC_END_HIRQ		(CA_W_END_2 + CA_CMD_WORDS)
#define CA_W_SESSION_0			(CA_W_TOC_END_HIRQ + 1)
#define CA_W_SESSION_1			(CA_W_SESSION_0 + CA_CMD_WORDS)
// Pass N: 1.003's read, no Auth Device; then Get Auth Status, what the block holds after it. Pass N2 is the same
// again (as 1.003 reads again): a block that gave nothing to its first read after CDON alone would give N2's.
#define CA_W_PASS_N			(CA_W_SESSION_1 + CA_CMD_WORDS)
#define CA_W_AUTH_N			(CA_W_PASS_N + CA_PASS_WORDS)
#define CA_W_PASS_N2			(CA_W_AUTH_N + CA_CMD_WORDS)
#define CA_W_AUTH_N2			(CA_W_PASS_N2 + CA_PASS_WORDS)
// Pass A, the control: Reset Selector (FC: pass N's sectors go, as 1.00 (J) resets before its Auth Device), Auth
// Device, the fields to EFLS, Get Auth Status, then the same read.
#define CA_W_SELECTOR_A			(CA_W_AUTH_N2 + CA_CMD_WORDS)
#define CA_W_AUTH_DEVICE		(CA_W_SELECTOR_A + CA_CMD_WORDS)
#define CA_W_EFLS_FIELDS		(CA_W_AUTH_DEVICE + CA_CMD_WORDS)
#define CA_W_AUTH_A			(CA_W_EFLS_FIELDS + 1)
#define CA_W_PASS_A			(CA_W_AUTH_A + CA_CMD_WORDS)
#define CA_W_DONE			(CA_W_PASS_A + CA_PASS_WORDS)
#define CA_RECORD_WORDS			(CA_W_DONE + 1)
#define CA_RECORD_WORDS_MAX		2048	// 8 KB, to bank B0's end (0x60000)
#define CA_DONE				0x41555448UL	/* "AUTH" */

#endif /* !CD_AUTH_TEST_H */
