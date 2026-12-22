/**
 *    Name:         cpu_profile_test.h
 *    Description:  The CPU profile disc (cheviman/saturn-chevoz#229 and #292): its kernels' layout and states by the
 *                  SH7604 manual, and its record. The one source for main.c, loops.sx and sdk/tests/cpu_profile.py,
 *                  which reads it.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The question (chevoz#229, #292): the native emulator's --profile gives the cycles each SH-2 spent at each PC in
 *    a frame, and --counts each frame's instructions and instruction cache misses. Both are checked here against
 *    what the manual says the code costs, not against what the emulator once gave:
 *    - Kernel A is DT; CP_A_NOPS NOPs; BF/S back; NOP in its slot. Every instruction's states are table 2.17's
 *      (pp. 35-41): DT 1, NOP 1, BF/S 2 when it branches and 1 when it doesn't, the slot's NOP 1. With the code in
 *      the cache, no data access and the interrupts masked, nothing holds the CPU: each PC's cycles are its runs
 *      times its states.
 *    - Kernel B is kernel A with one NOP more, the control (#229's): its iteration reads that NOP's 1 state more,
 *      at that NOP's own address.
 *    - The thrash kernel is five blocks of code 1024 bytes apart, every block's first line in cache entry 0 (address
 *      bits A9-A4, 8.4.1, p. 217): five lines for the entry's four ways, taken round in order, so the LRU (8.4.5,
 *      table 8.4, p. 223) has always just replaced the block that comes next. Every fetch of a block's first
 *      instruction misses, past the first pass; the rest of each block's line is then in the cache.
 *    main.c runs the three kernels forever with interrupts masked, so a frame profiled once the program is in its
 *    loop holds only them and the loop that calls them.
 */

#ifndef CPU_PROFILE_TEST_H
#define CPU_PROFILE_TEST_H

// ---------- The kernels (loops.sx) ----------
// void cp_kernel_a(uint32_t iterations), cp_kernel_b and cp_kernel_thrash the same: the count in R4, at least 1.
// Kernels A and B: DT R4 at the symbol, the NOPs, BF/S, its slot, then RTS and its slot's NOP.
#define CP_A_NOPS		4
#define CP_B_NOPS		(CP_A_NOPS + 1)
#define CP_INSTRUCTION_BYTES	2	// every SH-2 instruction is 16 bits (SH7604 manual 2.3, p. 19)
// The states (table 2.17, pp. 35-41).
#define CP_DT_STATES		1
#define CP_NOP_STATES		1
#define CP_BFS_TAKEN_STATES	2
#define CP_BFS_NOT_TAKEN_STATES	1
#define CP_RTS_STATES		2

// The thrash kernel's blocks: at the symbol cp_thrash_block0 and each CP_THRASH_STRIDE bytes on. Block 0 is
// DT R4; BT out; BRA block 1; NOP; out: RTS; NOP. Blocks 1 to 3: BRA to the next; NOP. Block 4: JMP @R5 (block 0); NOP.
#define CP_THRASH_BLOCKS	5
#define CP_THRASH_STRIDE	1024	// a multiple of the 64 entries' 16-byte lines: the same entry (8.4.1)
#define CP_CACHE_WAYS		4	// 8.1, p. 213

// Iterations a call: enough that a call's entry and return are a small part of its cycles.
#define CP_ITERATIONS		1000
#define CP_THRASH_PASSES	100

// Kernels A and B sit in block 0's 1024 bytes, past its code, in entries of their own: the thrash kernel's
// lines never replace them (loops.sx).
#define CP_A_OFFSET		0x100	// from cp_thrash_block0
#define CP_B_OFFSET		0x200

// ---------- The record ----------
// In VDP2 VRAM's bank B0 at CP_RECORD_OFFSET (from the start of VDP2 VRAM, as the emulator's dump is); 32-bit words,
// big-endian:
//	CP_W_CCR	the master's CCR as the loop started
//	CP_W_PASSES	the loop's passes so far, each pass one call of each kernel
//	CP_W_DONE	CP_DONE, written once, as the loop starts
#define CP_RECORD_OFFSET	0x5C000
#define CP_W_CCR		0
#define CP_W_PASSES		1
#define CP_W_DONE		2
#define CP_RECORD_WORDS		3
#define CP_DONE			0x43505246UL	/* "CPRF" */

// The master's CCR (H'FFFFFE92, 8.2, p. 214), a byte.
#define CP_CCR			0xFFFFFE92UL

#endif /* !CPU_PROFILE_TEST_H */
