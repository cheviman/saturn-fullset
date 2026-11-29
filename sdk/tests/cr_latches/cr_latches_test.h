/**
 *    Name:         cr_latches_test.h
 *    Description:  The CD block's CR1-CR4 latches and address decode, asked of the console's own CD block (#234): the
 *                  registers, SAROO's switch, the rows and where the disc leaves what it read. The one source for
 *                  main.c and sdk/tests/cr_latches.py, which reads it.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CR_LATCHES_TEST_H
#define CR_LATCHES_TEST_H

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h): HIRQ at 0x08, CR1-CR4 16 bits wide and
// 4 bytes apart from 0x18 (Janus's cd-block-internal.h, the base's; the same in SAROO's Firm_Saturn/main.h:83-87).
#define CR_HIRQ				0x0008UL
#define CR_CR1				0x0018UL
#define CR_CR2				0x001CUL
#define CR_CR3				0x0020UL
#define CR_CR4				0x0024UL

// HIRQ's bits the disc uses (cd-block-internal.h; SAROO's main.h:90 and :100): CMOK, the block takes a command; SCDQ,
// the subcode Q was updated, which the block raises with its periodic report. A write to HIRQ clears the bits written
// 0 and leaves the bits written 1 (Janus's cd_block_cmd_execute writes HIRQ & 0xFFFE to clear CMOK).
#define CR_HIRQ_CMOK			0x0001UL
#define CR_HIRQ_SCDQ			0x0400UL

// Get Hardware Info: 0x01 in CR1's upper byte, CR2-CR4 0 (Janus's cd_block_cmd_hw_info_get, cd-block_cmds.c:88);
// Get CD Status: 0x00, the command the write rows leave in CR1-CR3 in case their write reaches CR4.
#define CR_CMD_GET_HW_INFO		0x0100UL
#define CR_CMD_GET_STATUS		0x0000UL
// CR1's upper byte in a response: 0xFF a reject, bit 5 a periodic report, the low nibble the drive's status (Janus's
// cd-block/cmd.h, CD_STATUS_*).
#define CR_STATUS_SHIFT			8
#define CR_STATUS_REJECT		0xFFUL
#define CR_STATUS_PERIODIC		0x20UL
#define CR_STATUS_DRIVE_MASK		0x0FUL

// SAROO (tpunix/SAROO, 594a15e, read 29-11-2026; facts only). Its ID register reads "SR" (Firm_Saturn/main.h:21; the
// technical notes in doc/, #234's tech.txt: base 0x25807000, +00 the card's ID 0x5253). Its control register is
// SS_CTRL at 0x25897004 (main.h:23), where the notes give +04 from 0x25807000: both reach it, since the FPGA selects
// its registers by A14-A12 = 111 and A5-A2 and not by A19 (FPGA/SSMaster.v:500), and the disc takes the firmware's.
// SS_CTRL's bit 15, SAROO_EN (main.h:30): set, the CD block's registers read are SAROO's own; cleared, the console's
// (the notes' control register, bit 15). SS_CTRL reads back (Firm_Saturn/game_patch.c:11-19, ssctrl_set, a
// read-modify-write). The firmware's cdblock_on (Firm_Saturn/cdblock.c:849-866) writes SS_CTRL with SAROO_EN cleared,
// then calls the SMPC's CDON (Firm_Saturn/smpc.h:80, 0x08; SMPC_SMC_CDON in Janus), then waits for CR1's drive status
// to be other than 0. The disc does the same, keeping SS_CTRL's other bits (the CS0 cartridge type, bits 13-12). With
// no SAROO (the native) the ID reads something else and the switch is skipped.
#define CR_SAROO_ID_ADDR		0x25807000UL
#define CR_SAROO_ID			0x5253UL
#define CR_SAROO_CTRL_ADDR		0x25897004UL
#define CR_SAROO_EN			0x8000UL

// The rows (#234's How):
//	1	the host writes CR_HOST_PATTERN to CR1 and reads CR1: two sets of latches (what the host writes, what it
//		reads) give the last response back, one set gives CR_HOST_PATTERN.
//	2	#232's race: CR1-CR3 of Get Hardware Info, wait for SCDQ in HIRQ (a periodic report), CR4, wait for
//		CMOK, CR1-CR4: the Hardware Info's answer, or a reject (0xFF) if the report became the command.
//	3	the decode: the accesses below, each followed by CR1-CR4 and HIRQ. Before the reads, a fresh Get Hardware
//		Info, so CR1-CR4 hold an answer and not a report. A read is compared with the register its A5-A2 name,
//		read before and after it (SAROO's technical notes: the block decodes A14-A12 and A5-A2, and CS2 with A19
//		set is a 16-bit space where an access returns the upper 16 bits and A1 is always 0); the two writes are misaligned (an SH-2 address error, whose access still reaches the bus, #233)
//		and land in CR4 by A5-A2, so the write rows leave Get CD Status in CR1-CR3, clear CMOK, and look for it
//		again: CMOK back means the write reached CR4 and the block took a command.
#define CR_HOST_PATTERN			0x1234UL

#define CR_ACC_W1A			0	// word read at 0x2589001A: CR1 by A5-A2
#define CR_ACC_W1E			1	// word read at 0x2589001E: CR2 by A5-A2
#define CR_ACC_W26			2	// word read at 0x25890026: CR4 by A5-A2
#define CR_ACC_L18			3	// longword read at 0x25890018: CR1, one access or CR1 and 0x1A
#define CR_ACC_L27			4	// longword write at 0x25890027: CR4 by A5-A2
#define CR_ACC_W25			5	// word write at 0x25890025: CR4 by A5-A2
#define CR_ACCESSES			6

#define CR_ACC_W1A_OFF			0x001AUL
#define CR_ACC_W1E_OFF			0x001EUL
#define CR_ACC_W26_OFF			0x0026UL
#define CR_ACC_L18_OFF			0x0018UL
#define CR_ACC_L27_OFF			0x0027UL
#define CR_ACC_W25_OFF			0x0025UL

// What the two writes write: values no register of the block holds after the earlier rows, so they show where they
// went. The longword's upper half is CR_HOST_PATTERN: tech.txt's 16-bit space keeps only a longword's upper 16 bits.
#define CR_ACC_L27_VALUE		0x12345678UL
#define CR_ACC_W25_VALUE		0xABCDUL

// A read row is taken again, up to CR_READ_TRIES times, until the register it is compared with reads the same before
// and after it: a periodic report between the two changes the register and would make the read look like another.
#define CR_READ_TRIES			8

// Waits, in fields (vertical blanks: 60 Hz NTSC). //? How long the console's block takes to come up after CDON is
// not known: SAROO's firmware waits with no limit (cdblock.c:857-864); ten seconds is the disc's. The block's periodic
// report comes every field or so (Mednafen's cdb.c, a flat 60 Hz, as the native), so two seconds is room for SCDQ and
// for a command's CMOK; a write that took no command waits CR_WRITE_WAIT_FIELDS for nothing.
#define CR_ON_WAIT_FIELDS		600
#define CR_HIRQ_WAIT_FIELDS		120
#define CR_WRITE_WAIT_FIELDS		30
// A wait that ran out, in a record word that otherwise holds the fields it took.
#define CR_TIMEOUT			0xFFFFFFFFUL
// The SAROO wait in a record whose path is the native's: not run.
#define CR_NOT_WAITED			0xFFFFFFFEUL

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 512 bytes of bank B0, as
// sh2_cache's (dbgio's font and map are in bank B1). Offset from the start of VDP2 VRAM, as the dump is. Its 32-bit
// words, big-endian as the SH-2 writes them:
//	CR_W_PATH		CR_PATH_SAROO when the disc found SAROO and switched to the console's block, else
//				CR_PATH_NATIVE
//	CR_W_SAROO_ID		what CR_SAROO_ID_ADDR read
//	CR_W_CTRL_BEFORE	SS_CTRL before the switch (0 on the native path)
//	CR_W_CTRL_AFTER		SS_CTRL read back after it (0 on the native path)
//	CR_W_ON_FIELDS		fields until CR1's drive status was other than 0, CR_TIMEOUT, or CR_NOT_WAITED
//	CR_W_ON_CR1		CR1 when that wait ended (0 on the native path)
//	CR_W_R1_BEFORE + n	row 1: CR1-CR4 before the write (n = 0-3)
//	CR_W_R1_AFTER		row 1: CR1 after the host wrote CR_HOST_PATTERN to it
//	CR_W_R2_READY		row 2: fields until CMOK before it began, or CR_TIMEOUT
//	CR_W_R2_SCDQ		row 2: fields until SCDQ after CR3, or CR_TIMEOUT
//	CR_W_R2_CMOK		row 2: fields until CMOK after CR4, or CR_TIMEOUT
//	CR_W_R2_CR + n		row 2: CR1-CR4 after
//	CR_W_R3_FRESH		row 3: fields until the fresh Get Hardware Info's CMOK, or CR_TIMEOUT
//	CR_W_ACC + CR_ACCESS_WORDS * a + CR_A_*	row 3, access a:
//		CR_A_VALUE	what the read read (the value written, for a write)
//		CR_A_REF	a read: the register its A5-A2 name, as it read before and after the access; a write:
//				fields until CMOK came back, or CR_TIMEOUT
//		CR_A_TRIES	a read: the tries it took (CR_READ_TRIES + 1 when the register never read the same)
//		CR_A_CR + n	CR1-CR4 after the access
//		CR_A_HIRQ	HIRQ after the access
//		CR_A_ERRORS	the address errors the access took
//	CR_W_DONE		CR_DONE, written last: a record without it is a program that never got there
#define CR_RECORD_OFFSET		0x5FE00
#define CR_PATH_NATIVE			0
#define CR_PATH_SAROO			1
#define CR_W_PATH			0
#define CR_W_SAROO_ID			1
#define CR_W_CTRL_BEFORE		2
#define CR_W_CTRL_AFTER			3
#define CR_W_ON_FIELDS			4
#define CR_W_ON_CR1			5
#define CR_W_R1_BEFORE			6
#define CR_W_R1_AFTER			(CR_W_R1_BEFORE + 4)
#define CR_W_R2_READY			(CR_W_R1_AFTER + 1)
#define CR_W_R2_SCDQ			(CR_W_R2_READY + 1)
#define CR_W_R2_CMOK			(CR_W_R2_SCDQ + 1)
#define CR_W_R2_CR			(CR_W_R2_CMOK + 1)
#define CR_W_R3_FRESH			(CR_W_R2_CR + 4)
#define CR_W_ACC			(CR_W_R3_FRESH + 1)
#define CR_A_VALUE			0
#define CR_A_REF			1
#define CR_A_TRIES			2
#define CR_A_CR				3
#define CR_A_HIRQ			(CR_A_CR + 4)
#define CR_A_ERRORS			(CR_A_HIRQ + 1)
#define CR_ACCESS_WORDS			(CR_A_ERRORS + 1)
#define CR_W_DONE			(CR_W_ACC + CR_ACCESS_WORDS * CR_ACCESSES)
#define CR_RECORD_WORDS			(CR_W_DONE + 1)
#define CR_DONE				0x43524C54UL	/* "CRLT" */

#endif /* !CR_LATCHES_TEST_H */
