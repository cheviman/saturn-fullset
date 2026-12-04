/**
 *    Name:         cdres_test.h
 *    Description:  Where the CDRES disc (#420) leaves what it read: the one source for main.c and
 *                  sdk/tests/cdres.py, which reads it from here.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CDRES_TEST_H
#define CDRES_TEST_H

// SAROO's ID register (the word reads "RS" with the cartridge in the slot), as sdk/tests/cr_latches reads it: the
// screen says whether a SAROO was there, since SAROO's firmware runs on the console before the disc and may have
// sent the SMPC commands that move CDRES itself.
#define CDRES_SAROO_ID_ADDR		0x25807000UL
#define CDRES_SAROO_ID			0x5253UL

// The INTBACK status bytes the disc keeps (ST-169-R1 p.39-41): OREG0 (STE, RESD), OREG8 (cartridge code), OREG9
// (area code), OREG10 and OREG11 (the system status: the SMPC's control lines), and OREG31 (the command's echo).
#define CDRES_OREG11_CDRES		0x40UL	/* OREG11 b6, "CDRES" (p.40) */
#define CDRES_INTBACK_ECHO		0x10UL	/* OREG31 after INTBACK: its command code (Table 2.2) */

// The three reads, in order: the first INTBACK the program issues, then one after CDOFF and one after CDON, which
// are the control: the manual has CDOFF turn the block off and CDON on (p.27-28), so CDRES must move with them.
#define CDRES_READ_FIRST		0
#define CDRES_READ_CDOFF		1
#define CDRES_READ_CDON			2
#define CDRES_READS			3

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: bank B0's last 512 bytes as
// sdk/tests/cr_latches's record (cr_latches_test.h says why nothing else writes there; the screen's text is in B1).
// 32-bit words, big-endian as the SH-2 writes them:
//	0			what CDRES_SAROO_ID_ADDR read
//	1 + 2 * read		OREG8 << 24 | OREG9 << 16 | OREG10 << 8 | OREG11
//	2 + 2 * read		OREG0 << 8 | OREG31
//	7			OREG31 after CDOFF << 8 | OREG31 after CDON (each command's echo)
//	8			CDRES_DONE, written last: a record without it is a program that never got there
#define CDRES_RECORD_OFFSET		0x5FE00
#define CDRES_W_SAROO_ID		0
#define CDRES_W_READ			1
#define CDRES_READ_WORDS		2
#define CDRES_W_ECHOES			7
#define CDRES_W_DONE			8
#define CDRES_RECORD_WORDS		9
#define CDRES_DONE			0x43445253UL	/* "CDRS" */

#endif /* CDRES_TEST_H */
