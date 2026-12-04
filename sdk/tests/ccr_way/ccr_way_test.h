/**
 *    Name:         ccr_way_test.h
 *    Description:  The CCR way select test disc (#422): which way a read of the cache address array sees after a
 *                  write of CCR's W1-W0, by the instructions between them, the write's place in its longword and
 *                  whether the code runs cached or through the cache-through partition. The one source for main.c
 *                  and sdk/tests/ccr_way.py, which reads it.
 *    Version:      0.1.1
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CCR_WAY_TEST_H
#define CCR_WAY_TEST_H

// What each probe does, all in one assembly routine so that no other code runs between its steps: it writes a tag
// of its own into each of the four ways of one entry of the address array (W1-W0 selected and CCR read back before
// each write), selects CCR_WAY_PREV and reads CCR back, writes CCR_WAY_NEW to W1-W0, does the case's step and reads
// the entry. The tag it gives says the way it came from. Then it writes the four ways invalid and selects way 0
// again, read back. A write to an on-chip module is reported done before it lands and a read of the same module
// waits for it (SH7604 hardware manual 7.11.2, pp.210-211); the address array is not CCR, so a read of it may come
// before the write lands (#243, #311).
#define CCR_WAY_PREV			1
#define CCR_WAY_NEW			2
#define CCR_WAY_WAYS			4
// W1-W0 are CCR's bits 7-6 (CCR, 8.2.1, p.214). Plain numbers, without U: the probes' assembly takes them as text.
#define CCR_WAY_W_SHIFT			6

// (cartridge), which the disc never reads, so a tag left valid could not give a hit to any of its accesses.
// An address array write takes the tag (A28-A10) and V (A2) from the address, and the entry from A9-A4; a read
// gives the tag in bits 28-10 and V in bit 2 (8.4.9, pp.225-226; Figure 8.11, p.226). Address array: A31-A29 =
// 011 (Table 8.2, p.216), Janus's CPU_CACHE_ADDRESS_RW.
#define CCR_WAY_TAG_BASE		0x05000000UL
#define CCR_WAY_TAG_SHIFT		10
#define CCR_WAY_TAG_MASK		0x0007FFFFUL
#define CCR_WAY_VALID			0x00000004UL
#define CCR_WAY_ENTRY_SHIFT		4
#define CCR_WAY_ENTRIES			64

// The entry the probe uses is CCR_WAY_ENTRY_SKIP entries past the one its own first line maps to, so none of its
// own fetches or literal reads, which in the cached run go through the cache, can replace a way of it: the routine
// must stay shorter than CCR_WAY_ENTRY_SKIP lines (main.c checks it and fails the run when not).
#define CCR_WAY_ENTRY_SKIP		32
#define CCR_WAY_LINE_BYTES		16

// The cases. The step between the write of W1-W0 and the read:
//	CCR_WAY_NEXT_4N		none, the write at 4n: the read is the other half of the write's longword
//	CCR_WAY_NEXT_4N2	none, the write at 4n+2: the read is the first half of the next longword
//	CCR_WAY_NOP1_4N		one NOP, the write at 4n
//	CCR_WAY_NOP1_4N2	one NOP, the write at 4n+2
//	CCR_WAY_NOP2_4N		two NOPs, the write at 4n
//	CCR_WAY_NOP2_4N2	two NOPs, the write at 4n+2
//	CCR_WAY_READBACK	CCR read back (the write at 4n): the control, the read waits for the write, so the new
//				way (7.11.2, pp.210-211)
//	CCR_WAY_NOPS		CCR_WAY_NOP_COUNT NOPs (the write at 4n): the control, a read long after the write,
//				the new way
// The SH-2 fetches instructions a longword at a time from a 32-bit bus, so in the cache-through run the read in
// NEXT_4N needs no fetch after the write and the one in NEXT_4N2 does. In the cached run every fetch is a cache hit
// (each probe runs once before the measured run, which loads its lines). In sh2_cache 0.4.0 the console gave the way
// before with the code of NEXT_4N and the new one with that of NEXT_4N2, both through the cache-through partition
// (SAROO, 29-11-2026, #243): this disc measures that on its own, with the steps between.
#define CCR_WAY_NEXT_4N			0
#define CCR_WAY_NEXT_4N2		1
#define CCR_WAY_NOP1_4N			2
#define CCR_WAY_NOP1_4N2		3
#define CCR_WAY_NOP2_4N			4
#define CCR_WAY_NOP2_4N2		5
#define CCR_WAY_READBACK		6
#define CCR_WAY_NOPS			7
#define CCR_WAY_CASES			8

// What the console gave (SAROO, 04-12-2026, ccr_way 0.1.0, #422; background green): the way each case's read saw,
// cached and through. Through the cache-through partition the new way from the first longword fetched after the
// write's own; cached, only from the second. sdk/tests/ccr_way.py judges every case against them; the disc itself
// judges only the controls.
#define CCR_WAY_NEXT_4N_CACHED		CCR_WAY_PREV
#define CCR_WAY_NEXT_4N_THROUGH		CCR_WAY_PREV
#define CCR_WAY_NEXT_4N2_CACHED		CCR_WAY_PREV
#define CCR_WAY_NEXT_4N2_THROUGH	CCR_WAY_NEW
#define CCR_WAY_NOP1_4N_CACHED		CCR_WAY_PREV
#define CCR_WAY_NOP1_4N_THROUGH		CCR_WAY_NEW
#define CCR_WAY_NOP1_4N2_CACHED		CCR_WAY_PREV
#define CCR_WAY_NOP1_4N2_THROUGH	CCR_WAY_NEW
#define CCR_WAY_NOP2_4N_CACHED		CCR_WAY_PREV
#define CCR_WAY_NOP2_4N_THROUGH		CCR_WAY_NEW
#define CCR_WAY_NOP2_4N2_CACHED		CCR_WAY_NEW
#define CCR_WAY_NOP2_4N2_THROUGH	CCR_WAY_NEW
#define CCR_WAY_READBACK_CACHED		CCR_WAY_NEW
#define CCR_WAY_READBACK_THROUGH	CCR_WAY_NEW
#define CCR_WAY_NOPS_CACHED		CCR_WAY_NEW
#define CCR_WAY_NOPS_THROUGH		CCR_WAY_NEW
//? The console's words also hold bits 31-29, 3, 1 and 0, which figure 8.11 (p.226) leaves out and which changed from
//? case to case for one tag (E5000805, 6500080C, E5000807); the way is read from the tag and V only.

// NOPS's count: twice the eight the manual asks after a write to another on-chip register, the frequency
// modification register ("at least eight consecutive NOP instructions", 3.2.5, p.56).
#define CCR_WAY_NOP_COUNT		16

// The two runs of each case: the routine called at its cached address, and at its cache-through one (A31-A29 =
// 001, p.216).
#define CCR_WAY_CACHED			0
#define CCR_WAY_THROUGH			1
#define CCR_WAY_RUNS			2

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 512 bytes of bank B0, as
// sh2_cache's. Offset from the start of VDP2 VRAM. Its 32-bit words, big-endian:
//	CCR_WAY_W_READ + 2c + r		case c's entry as run r read it
//	CCR_WAY_W_CCR			the master's CCR before the probes (CE is bit 0: the cached run needs it)
//	CCR_WAY_W_SIZE			the longest probe routine, in bytes
//	CCR_WAY_W_DONE			CCR_WAY_DONE, written last
#define CCR_WAY_RECORD_OFFSET		0x5FE00
#define CCR_WAY_W_READ			0
#define CCR_WAY_W_CCR			(CCR_WAY_W_READ + CCR_WAY_RUNS * CCR_WAY_CASES)
#define CCR_WAY_W_SIZE			(CCR_WAY_W_CCR + 1)
#define CCR_WAY_W_DONE			(CCR_WAY_W_SIZE + 1)
#define CCR_WAY_RECORD_WORDS		(CCR_WAY_W_DONE + 1)
#define CCR_WAY_DONE			0x43435257UL	/* "CCRW" */

#endif /* !CCR_WAY_TEST_H */
