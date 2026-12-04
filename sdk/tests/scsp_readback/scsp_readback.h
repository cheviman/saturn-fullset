/**
 *    Name:         scsp_readback.h
 *    Description:  What the SCSP readback disc (#291) writes and where the 68000 leaves what it read: the registers,
 *                  the two patterns each one is written with, the bits no pattern may change, and the mailbox in
 *                  sound RAM. Shared by the SH-2's program (main.c) and the 68000's (m68k.c).
 *                  0.2.0: the 68000 does one step at a time, when the SH-2 tells it to, and the registers the manual
 *                  doesn't name go last (0.1.0 hung on the console after the 68000 started, 04-12-2026).
 *    Version:      0.2.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCSP_READBACK_H
#define SCSP_READBACK_H

#include <stdint.h>

// ---------- The registers ----------
// The common control registers, $400-$42F (ST-077-R2 Figure 4.3), a word at a time: 24 words, every one written,
// the four the manual leaves without a name ($40A-$410) too. The control first: slot 0's SA[15:0] ($002), (R/W) in
// the slot's text (ST-077-R2 p. 35), so it must read back what was written on both CPUs. Then the named words in
// address order (SCIEB before SCILV0-2, below), and the four unnamed ones last: what they do isn't known, and 0.1.0
// hung somewhere in the 68000's pass, so a register that stops the bus there leaves every other row measured.
#define RB_CONTROL_REG		0x002
#define RB_REG_COUNT		25
#define RB_REG_LIST		{ \
	RB_CONTROL_REG, \
	0x400, 0x402, 0x404, 0x406, 0x408, 0x412, 0x414, 0x416, 0x418, 0x41A, 0x41C, \
	0x41E, 0x420, 0x422, 0x424, 0x426, 0x428, 0x42A, 0x42C, 0x42E, \
	0x40A, 0x40C, 0x40E, 0x410 }

// ---------- The patterns ----------
// Two patterns a register: every bit at 1, then every bit at 0, except the bits below. A bit that reads 1 after
// the first and 0 after the second gives back what was written; one that reads 0 after both reads 0.
#define RB_PATTERN_COUNT	2
#define RB_ONES			0xFFFF
#define RB_ZEROS		0x0000

// Bits held at 1 in both patterns: MEM4MB ($400 bit 9) selects 4 Mbit sound RAM (ST-077-R2 Table 4.4, p. 29); at 0
// the RAM would be 128 KB mirrored (sdk/cmake/m68k-sound-ram.ld), under the 68000's stack and this mailbox.
#define RB_MEM4MB_REG		0x400
#define RB_MEM4MB		0x0200
// Bits held at 0 in both patterns: DEXE ($416 bit 12) starts the SCSP's DMA (ST-077-R2 p. 101-102), which would move
// the random DMEA/DRGA/DTLG over sound RAM or the registers.
#define RB_DEXE_REG		0x416
#define RB_DEXE			0x1000

#define RB_KEEP_ONE(reg)	(((reg) == RB_MEM4MB_REG) ? RB_MEM4MB : 0)
#define RB_KEEP_ZERO(reg)	(((reg) == RB_DEXE_REG) ? RB_DEXE : 0)
#define RB_PATTERN(reg, p)	((uint16_t)((((p) == 0 ? RB_ONES : RB_ZEROS) & ~RB_KEEP_ZERO(reg)) | RB_KEEP_ONE(reg)))

// ---------- Interrupts while the registers are written ----------
// SCIEB ($41E) enables the 68000's interrupt sources and SCILV0-2 ($424-$428) give each its level (ST-077-R2
// p. 96-99); level 7 is one the 68000 can't mask. Each CPU's pass starts with every source disabled and every level
// 0, and goes in address order: SCIEB ends its two patterns at 0 before SCILV0-2 are written with 1s, so no source
// is ever enabled with a level above 0. MCIEB ($42A) enables the SH-2's, which the SCU keeps masked (Janus's reset
// masks every SCU source, libjanus/kernel/reset-internal.c). The pending bits are cleared before and after.
#define RB_SCIEB		0x41E
#define RB_SCIRE		0x422
#define RB_SCILV0		0x424
#define RB_SCILV1		0x426
#define RB_SCILV2		0x428
#define RB_MCIEB		0x42A
#define RB_MCIRE		0x42E
#define RB_RESET_ALL		0x07FF	// bits 10-0 of SCIRE and MCIRE: every source (p. 96-97)

// ---------- The 68000's mailbox ----------
// In sound RAM, past the 68000's program (about 2 KB) and under 128 KB, as tests/m68k's counter. 16-bit words, the
// 68000's own bus width to sound RAM: the SH-2 reads them a word at a time. A step is row * RB_PATTERN_COUNT +
// pattern; the SH-2 writes step + 1 in RB_M_COMMAND, the 68000 writes that register with that pattern, reads it, puts
// the read in RB_M_RESULT and then step + 1 in RB_M_ANSWER. 0 is no step.
#define RB_MAILBOX		0x010000
#define RB_M_ALIVE		0	// RB_ALIVE once the 68000 runs, its interrupts off
#define RB_M_COMMAND		1
#define RB_M_ANSWER		2
#define RB_M_RESULT		3
#define RB_MAILBOX_WORDS	4
#define RB_ALIVE		0x68AA
#define RB_STEP_COUNT		(RB_REG_COUNT * RB_PATTERN_COUNT)

#endif /* SCSP_READBACK_H */
