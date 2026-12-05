/**
 *    Name:         cd_onoff_test.h
 *    Description:  The SMPC's CDOFF and CDON asked of the console's own CD block (#280): the registers, the commands,
 *                  the controls, the steps and where the disc leaves what it read. The one source for main.c and
 *                  sdk/tests/cd_onoff.py, which reads it.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CD_ONOFF_TEST_H
#define CD_ONOFF_TEST_H

// The CD block's registers, offsets from 0x25890000 (CD_BLOCK() in scu/map.h): DTR at 0x00, HIRQ at 0x08, CR1-CR4
// 16 bits wide and 4 bytes apart from 0x18 (Janus's cd-block-internal.h, the base's).
#define CO_DTR				0x0000UL
#define CO_HIRQ				0x0008UL
#define CO_CR1				0x0018UL
#define CO_CR2				0x001CUL
#define CO_CR3				0x0020UL
#define CO_CR4				0x0024UL

// HIRQ's bits the disc waits for (emu/src/system_bus/system_bus.h, CD_HIRQ_*, as Janus's cd-block uses them): CMOK,
// the block takes a command; DRDY, data ready to transfer. A write to HIRQ clears the bits written 0 (cr_latches).
#define CO_HIRQ_CMOK			0x0001UL
#define CO_HIRQ_DRDY			0x0002UL

// The commands, CR1's upper byte and their operands (Janus's cd-block_cmds.c, the base's):
//	Get CD Status		0x00
//	Get Hardware Info	0x01
//	End Data Transfer	0x06
//	Set Filter Range	0x40, FAD in CR1's low byte and CR2, the filter in CR3's upper byte, the range in CR3's
//				low byte and CR4
//	Get Filter Range	0x41, the filter in CR3's upper byte; the answer as Set Filter Range's operands
//	Get Buffer Size		0x50; CR2 of the answer is the free blocks
//	Get Sector Number	0x51, the partition in CR3's upper byte; CR4 of the answer is its sectors
//	Set Sector Length	0x60, the get length's index in CR1's low byte, the put length's in CR2's upper byte
//				(index 0: 2048 bytes)
//	Put Sector Data		0x64, the filter in CR3's upper byte, the sectors in CR4
#define CO_CMD_GET_STATUS		0x0000UL
#define CO_CMD_GET_HW_INFO		0x0100UL
#define CO_CMD_END_TRANSFER		0x0600UL
#define CO_CMD_SET_FILTER_RANGE		0x4000UL
#define CO_CMD_GET_FILTER_RANGE		0x4100UL
#define CO_CMD_GET_BUFFER_SIZE		0x5000UL
#define CO_CMD_GET_SECTOR_NUMBER	0x5100UL
#define CO_CMD_SET_SECTOR_LENGTH	0x6000UL
#define CO_CMD_PUT_SECTOR_DATA		0x6400UL
#define CO_OPERAND_SHIFT		8
#define CO_SECTOR_LENGTH_2048		0
#define CO_SECTOR_WORDS			1024	// 2048 bytes, 16 bits through DTR at a time (Janus's cd-block_init.c)

// What the disc leaves in the block before CDOFF, to find after CDON: filter 0's range set to marks no reset leaves,
// and one sector the host puts into partition 0 (filter 0's own) through DTR, each 16-bit word CO_SECTOR_MARK.
// Filter 0's range is set again before the second CDON (step D) to CO_FILTER_FAD_2, to tell the two CDONs apart.
#define CO_FILTER			0
#define CO_PARTITION			0
#define CO_FILTER_FAD			0x012345UL
#define CO_FILTER_RANGE			0x000678UL
#define CO_FILTER_FAD_2			0x054321UL
#define CO_PUT_SECTORS			1
#define CO_SECTOR_MARK			0x5A80UL

// The block's power-on signature, "\0CDBLOCK" in CR1-CR4 (emu/src/system_bus/system_bus.cpp, _cdPresentSignature;
// the console held it after SAROO's CDON in #234, photographed 29-11-2026).
#define CO_SIG_CR1			0x0043UL
#define CO_SIG_CR2			0x4442UL
#define CO_SIG_CR3			0x4C4FUL
#define CO_SIG_CR4			0x434BUL

// The SMPC (ST-169-R1): COMREG at 0x2010001F, SF at 0x20100063 (Janus's SMPC(), smpc/map.h); a command is issued
// with SF set, after VBLANK-OUT (p.17, "Command Issue Timing"), and is done when SF is 0 again (section 2.2).
// OREG31 holds the command code a command ran (Table 2.2): the disc's control, CDON 0x08 and CDOFF 0x09.
// INTBACK with IREG0 0x01, IREG1 0x00 and IREG2 0xF0 returns the SMPC's status alone (p.42); its system status bytes
// are OREG10 and OREG11 (p.40), "0: OFF, 1: ON":
//	OREG10	b7 0, b6 DOTSEL (0: 320 dots, 1: 352), b5 1, b4 1, b3 MSHNMI, b2 1, b1 SYSRES, b0 SNDRES
//	OREG11	b6 CDRES, the rest reserved
// The second control: the disc runs at 320 dots, so DOTSEL reads 0, and b7-b2's fixed bits read 0 1 1 . 1 (p.40).
#define CO_SMPC_CDON			0x08UL
#define CO_SMPC_CDOFF			0x09UL
#define CO_SMPC_INTBACK			0x10UL
#define CO_INTBACK_IREG0		0x01UL
#define CO_INTBACK_IREG1		0x00UL
#define CO_INTBACK_IREG2		0xF0UL
#define CO_OREG10_FIXED_MASK		0xB4UL
#define CO_OREG10_FIXED			0x34UL
#define CO_OREG10_DOTSEL		0x40UL
#define CO_OREG11_CDRES			0x40UL

// SAROO's switch to the console's own block, as cr_latches does it (cr_latches_test.h has the sources): the ID "SR"
// at 0x25807000, SS_CTRL at 0x25897004 with SAROO_EN (bit 15) cleared, CDON, then the wait for CR1's drive status.
#define CO_SAROO_ID_ADDR		0x25807000UL
#define CO_SAROO_ID			0x5253UL
#define CO_SAROO_CTRL_ADDR		0x25897004UL
#define CO_SAROO_EN			0x8000UL
#define CO_STATUS_SHIFT			8
#define CO_STATUS_DRIVE_MASK		0x0FUL

// Waits, in fields (60 Hz NTSC). //? How long the console's block takes to show its signature after CDON is what step
// C measures; ten seconds is the disc's limit. A held block's answer to a command is looked for CO_HELD_WAIT_FIELDS.
// CO_HELD_FIELDS is how long the block stays held before the second look at its registers.
#define CO_ON_WAIT_FIELDS		600
#define CO_CMD_WAIT_FIELDS		120
#define CO_HELD_WAIT_FIELDS		60
#define CO_HELD_FIELDS			60
#define CO_SMPC_WAIT_FIELDS		30
// A wait that ran out, in a record word that otherwise holds the fields it took; a wait not run.
#define CO_TIMEOUT			0xFFFFFFFFUL
#define CO_NOT_WAITED			0xFFFFFFFEUL

// The steps (#280's Done when):
//	S	start: INTBACK's status as the disc found the SMPC, then SAROO's switch (CDON)
//	A	the block on: Get Hardware Info (its answer is #234's console's: the block path's control), filter 0's
//		range set and read back, one sector put into partition 0, Get Buffer Size and Get Sector Number
//	B	CDOFF: OREG31, INTBACK (CDRES); CR1-CR4 and HIRQ at once and CO_HELD_FIELDS later; the host writes
//		0x1234 to CR1 and reads it back; Get CD Status written, its CMOK looked for
//	C	CDON: OREG31, INTBACK; CR1-CR4 and HIRQ at once; fields until the signature; then Get Hardware Info, Get
//		Filter Range, Get Buffer Size, Get Sector Number: what the block kept
//	D	CDON with the block on: filter 0 set to CO_FILTER_FAD_2, CDON, fields until a signature, Get Filter Range
#define CO_HOST_PATTERN			0x1234UL

// The record, in VDP2 VRAM bank B0's last 512 bytes, which the emulator's --dump writes as vdp2-vram.bin (as
// cr_latches'). 32-bit words, big-endian:
//	a command slot (CO_CMD_WORDS): the fields until CMOK (DRDY for Put Sector Data) or CO_TIMEOUT, CR1-CR4 after
//	an SMPC slot (CO_SMPC_WORDS): the fields until SF fell or CO_TIMEOUT, OREG31, then INTBACK's SF fields, OREG10,
//		OREG11
//	a snapshot (CO_SNAP_WORDS): CR1-CR4, HIRQ
#define CO_RECORD_OFFSET		0x5FE00
#define CO_PATH_NATIVE			0
#define CO_PATH_SAROO			1

#define CO_CMD_WORDS			5
#define CO_SMPC_WORDS			5
#define CO_SNAP_WORDS			5
#define CO_C_FIELDS			0
#define CO_C_CR				1
#define CO_S_SF				0
#define CO_S_OREG31			1
#define CO_S_INTBACK_SF			2
#define CO_S_OREG10			3
#define CO_S_OREG11			4
#define CO_N_CR				0
#define CO_N_HIRQ			4

#define CO_W_PATH			0
#define CO_W_SAROO_ID			1
#define CO_W_CTRL_BEFORE		2
#define CO_W_CTRL_AFTER			3
#define CO_W_ON_FIELDS			4
#define CO_W_ON_CR1			5
#define CO_W_SMPC_START			6
#define CO_W_SMPC_SWITCH		(CO_W_SMPC_START + CO_SMPC_WORDS)
#define CO_W_A_HW			(CO_W_SMPC_SWITCH + CO_SMPC_WORDS)
#define CO_W_A_FSET			(CO_W_A_HW + CO_CMD_WORDS)
#define CO_W_A_FGET			(CO_W_A_FSET + CO_CMD_WORDS)
#define CO_W_A_LEN			(CO_W_A_FGET + CO_CMD_WORDS)
#define CO_W_A_PUT			(CO_W_A_LEN + CO_CMD_WORDS)
#define CO_W_A_END			(CO_W_A_PUT + CO_CMD_WORDS)
#define CO_W_A_BUF			(CO_W_A_END + CO_CMD_WORDS)
#define CO_W_A_SECN			(CO_W_A_BUF + CO_CMD_WORDS)
#define CO_W_SMPC_OFF			(CO_W_A_SECN + CO_CMD_WORDS)
#define CO_W_B_NOW			(CO_W_SMPC_OFF + CO_SMPC_WORDS)
#define CO_W_B_LATER			(CO_W_B_NOW + CO_SNAP_WORDS)
#define CO_W_B_WROTE			(CO_W_B_LATER + CO_SNAP_WORDS)
#define CO_W_B_STATUS			(CO_W_B_WROTE + 1)
#define CO_W_SMPC_ON			(CO_W_B_STATUS + CO_CMD_WORDS)
#define CO_W_C_NOW			(CO_W_SMPC_ON + CO_SMPC_WORDS)
#define CO_W_C_SIG_FIELDS		(CO_W_C_NOW + CO_SNAP_WORDS)
#define CO_W_C_SIG			(CO_W_C_SIG_FIELDS + 1)
#define CO_W_C_HW			(CO_W_C_SIG + CO_SNAP_WORDS)
#define CO_W_C_FGET			(CO_W_C_HW + CO_CMD_WORDS)
#define CO_W_C_BUF			(CO_W_C_FGET + CO_CMD_WORDS)
#define CO_W_C_SECN			(CO_W_C_BUF + CO_CMD_WORDS)
#define CO_W_D_FSET			(CO_W_C_SECN + CO_CMD_WORDS)
#define CO_W_SMPC_ON2			(CO_W_D_FSET + CO_CMD_WORDS)
#define CO_W_D_SIG_FIELDS		(CO_W_SMPC_ON2 + CO_SMPC_WORDS)
#define CO_W_D_FGET			(CO_W_D_SIG_FIELDS + 1)
#define CO_W_DONE			(CO_W_D_FGET + CO_CMD_WORDS)
#define CO_RECORD_WORDS			(CO_W_DONE + 1)
#define CO_DONE				0x43444F4EUL	/* "CDON" */

#endif /* !CD_ONOFF_TEST_H */
