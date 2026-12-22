/**
 *    Name:         rdbs_cpu_test.h
 *    Description:  What the RDBS disc (#34's memcpy control into VDP2 VRAM) and sdk/tests/rdbs_cpu.py share: the
 *                  RAMCTL arms, the destinations, the reps and the record's layout in VDP2 VRAM.
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     22-12-2026 (0.2.2: the tolerance under what the handler costs since #931); 21-12-2026 (0.2.1: the wrap control's own tolerance, from the console; 0.2.0: the failures and the
 *                  wrap control, #865), 08-12-2026 (the console's answer)
 *    Author:       Sebastian Toyos
 *
 *    rdbs_cpu.py reads every RDBS_ define here with compress.py's reader, so each is one integer, an expression of
 *    integers and earlier RDBS_ names, on one line.
 *
 *    Why the disc: compress 0.2.1's memcpy into VDP2 VRAM bank A0, display off, gave the console 6.22 cycles a
 *    longword on 29-11 and 30-11-2026 (built before #389, RAMCTL 0301H) and 6.15 on 08-12-2026 (built from
 *    904837ad, RAMCTL 1300H; `I-392 compress 904837a`), while high work RAM (6.15/6.16) and VDP1 VRAM
 *    (12.15/12.16) didn't move. #389 changed two RAMCTL fields: CRMD 0 -> 1, and RDBSA0 01B -> 00B (A0 no longer
 *    RBG0's coefficient table bank). ST-058-R2 p. 45 states that the RDBS bits apply only while a rotation scroll
 *    screen is being shown, and nothing is displayed here. This disc times the same memcpy under each of
 *    the four combinations, in turn, on the same console and disc.
 *
 *    The console's answer (`E-34 rdbs 50e59d8`, SAROO, 08-12-2026): every arm reads back as written and gives
 *    the same figure, high work RAM 6.12 and A0, A1 and B0 6.18-6.19, at most 0.01 apart against spreads of
 *    0.03-0.06. Neither field moves the copy with the display off, nor the bank; the figure moves with the program
 *    (VDP2 VRAM 0.06 over high work RAM here, level on compress's 08-12 disc), `//?` why. docs/decisions.md, #34.
 */

#ifndef RDBS_CPU_TEST_H
#define RDBS_CPU_TEST_H

// ---------- The arms: RAMCTL's value (18000EH, ST-058-R2 p. 45) ----------

// VRBMD and VRAMD set: both VRAMs divided, Janus's partition (vdp2_vram.c's default control), in every arm.
#define RDBS_RAMCTL_PARTITION		0x0300
// CRMD 01B: colour RAM mode 1 (bits 13-12), Janus's since #389.
#define RDBS_RAMCTL_CRMD_SHIFT		12
#define RDBS_RAMCTL_CRMD_MASK		0x3
#define RDBS_RAMCTL_CRMD1		0x1000
// RDBSA0 01B: VRAM-A0 is RBG0's coefficient table (bits 1-0), what libyaul's vdp2_vram_control_set left before #389.
#define RDBS_RAMCTL_RDBSA0_COEFF	0x0001

#define RDBS_ARM_JANUS			0	// 1300H: Janus since #389, compress's disc of 08-12-2026
#define RDBS_ARM_RDBS			1	// 1301H: RDBSA0 alone back to the old value
#define RDBS_ARM_CRMD			2	// 0300H: CRMD alone back to the old value
#define RDBS_ARM_OLD			3	// 0301H: both, compress's discs of 29-11 and 30-11-2026
#define RDBS_ARMS			4

#define RDBS_RAMCTL_ARM0		(RDBS_RAMCTL_PARTITION + RDBS_RAMCTL_CRMD1)
#define RDBS_RAMCTL_ARM1		(RDBS_RAMCTL_PARTITION + RDBS_RAMCTL_CRMD1 + RDBS_RAMCTL_RDBSA0_COEFF)
#define RDBS_RAMCTL_ARM2		(RDBS_RAMCTL_PARTITION)
#define RDBS_RAMCTL_ARM3		(RDBS_RAMCTL_PARTITION + RDBS_RAMCTL_RDBSA0_COEFF)

// ---------- The destinations ----------

// High work RAM (a control: no VDP2 field touches it), then the first 2 KB of VDP2 VRAM banks A0 (compress's
// destination), A1 and B0, through the cache-through partition. B1 is dbgio's, for the page at the end.
#define RDBS_DEST_HWRAM			0
#define RDBS_DEST_A0			1
#define RDBS_DEST_A1			2
#define RDBS_DEST_B0			3
#define RDBS_DESTS			4

// Each rep times every arm once, the arms in an order rotated by the rep (arm (i + rep) % RDBS_ARMS takes
// position i): with twice as many reps as arms each arm takes every position twice (CLAUDE.md's method).
#define RDBS_REPS			(2 * RDBS_ARMS)

// ---------- The record: 32-bit words in VDP2 VRAM bank B0, past the B0 destination ----------

#define RDBS_RECORD_OFFSET		0x50000
#define RDBS_MAGIC			0x52444253	// "RDBS"
#define RDBS_DONE			0x444F4E45	// "DONE", written last

#define RDBS_W_MAGIC			0
#define RDBS_W_CLOCK			1	// cpu_perf_clock_get()
// Per arm: RAMCTL as the VDP2 gives it back after the arm's write, before its times.
#define RDBS_W_RAMCTL			2
// Per arm, destination and rep: the ticks of COMPRESS_CTL_COPIES whole copies, then of as many half copies.
#define RDBS_W_TICKS			(RDBS_W_RAMCTL + RDBS_ARMS)
// The windows that read one FRT wrap or more: at COMPRESS_CTL_MASK 15 a window counts one wrap at most, so a longer
// one reads wrong, not slow (compress_test.h, #865). Must be 0.
#define RDBS_W_FAILURES		(RDBS_W_TICKS + RDBS_ARMS * RDBS_DESTS * RDBS_REPS * 2)
// The wrap control (#865, compress's #850): the whole copies to high work RAM with the wrap past the window, then with
// the wrap in its middle; within RDBS_WRAP_TOLERANCE_TICKS of each other when the overflow handler is out.
#define RDBS_W_WRAP			(RDBS_W_FAILURES + 1)
#define RDBS_W_DONE			(RDBS_W_WRAP + 2)
#define RDBS_RECORD_WORDS		(RDBS_W_DONE + 1)

// The wrap control's tolerance, in FRT ticks: this disc's own, not compress's 12. A wrap in the window costs it ticks
// at mask 15 too, on the console as on the native: cpu_perf's stop with the overflow pending, not the handler. US
// Model 2, 21-12-2026: 30 at mask 15 (12712 and 12742) and 53 at mask 14 (12713 and 12766); the native (d56cf4d7):
// 21 and 37. Since #931 took an interrupt mask out of cpu_perf_count_get the native gives 9 and 32 (22-12-2026, emulator
// 0433f25a). 30, the console's own pass, passes at 15 and fails at 14 in all four.
//? The console hasn't run the disc since #931: its two figures are the library's of before, and should come down too.
#define RDBS_WRAP_TOLERANCE_TICKS	30

#endif /* RDBS_CPU_TEST_H */
