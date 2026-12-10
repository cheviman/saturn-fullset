/**
 *    Name:         first_state_test.h
 *    Description:  The first state disc's description (#584): what main.c asks Janus's first_state_set for, beyond
 *                  Janus's base state, and what its control changes after it. Shared by main.c and
 *                  sdk/tests/first_state.py, which parses this file.
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FIRST_STATE_TEST_H
#define FIRST_STATE_TEST_H

// ---------- The TV mode ----------
// 352 by 240, non-interlaced: HRESO 001 and VRESO 01 (ST-058-R2 TVMD, p. 17), the 352 family, which runs on the
// 352 mode's clock (SMPC User's Manual ST-169-R1, Table 1.1, p. 3), so the clock step changes the clock: Janus's
// start leaves the 320 mode's. LSMD 00. The control's clock step asks for the 320 family's clock instead.
#define FS_HRESO		1
#define FS_VRESO		1
#define FS_LSMD			0
#define FS_WIDTH		352
#define FS_HEIGHT		240
#define FS_CONTROL_HRESO	0

// ---------- VDP2 VRAM ----------
// Janus's cell set copied to two places of the test's own, 40H past the start of an area of 64-byte cells
// (first-state.h), away from the base state's rotation parameter tables (25E3FF00H and 25E63F50H).
#define FS_CELLS_ADDRESS0	0x25E10040
#define FS_CELLS_ADDRESS1	0x25E50040
// The word the test's own call step writes: the shadow's TVMD when the call runs, which shows it ran after the TV
// mode step and after VDP2 VRAM's clear.
#define FS_CALL_ADDRESS		0x25E70000

// ---------- VDP2 registers ----------
// Two register words of the test's own on top of the base state's (ST-058-R2 16.1): BKTAU and BKTAL, the back
// screen table's address (Janus's vdp2/map.h, 1800ACH and 1800AEH).
#define FS_REG0_OFFSET		0x0AC
#define FS_REG0_VALUE		0x0003
#define FS_REG1_OFFSET		0x0AE
#define FS_REG1_VALUE		0xFFFE

// ---------- VDP1 VRAM ----------
// The four command tables, 32 bytes each from VDP1 VRAM's start (ST-013-R3 5.4, p. 66), are filled before the
// init with the mark and each word's index (word i of the 64 holds FS_FILL_MARK | i), so a word the init must leave
// is told from one it wrote. No word of the base state's tables has the mark's high byte.
#define FS_FILL_ADDRESS		0x25C00000
#define FS_FILL_WORDS		64
#define FS_FILL_MARK		0xA500

// ---------- The control ----------
// After the init the control writes one word of each part the script checks, and its clock step asks for the 320
// family's clock: every part must fail. VDP2 VRAM's word at the call's address plus 2, VDP2's BKTAL, table 2's
// CMDSRCA (word 4, which the base state leaves), the grey tables' first word (the base state's 0000H, its first
// grey's), the first color RAM word the base state writes (at 2), and a seventh VDP1 register write, EWRR again,
// before the end mark.
#define FS_CONTROL_VRAM_ADDRESS	0x25E70002
#define FS_CONTROL_VRAM_VALUE	0x1234
#define FS_CONTROL_REG_OFFSET	0x0AE
#define FS_CONTROL_REG_VALUE	0x0000
#define FS_CONTROL_TABLE_WORD	36	// table 2 (16 words a table), word 4
#define FS_CONTROL_TABLE_VALUE	0x0000
#define FS_CONTROL_GREY_WORD	0
#define FS_CONTROL_GREY_VALUE	0x7FFF
#define FS_CONTROL_CRAM_ADDRESS	0x25F00002
#define FS_CONTROL_CRAM_VALUE	0x7FFF
#define FS_CONTROL_VDP1_OFFSET	0x000A
#define FS_CONTROL_VDP1_VALUE	0x0000

#endif /* FIRST_STATE_TEST_H */
