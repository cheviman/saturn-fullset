/**
 *    Name:         cache_timing_test.h
 *    Description:  The cache timing disc (#227): what a load or a store that hits the SH-2's cache costs at
 *                  different spacings, the kernels' states by the SH7604 manual, the cases and where it leaves the
 *                  ticks. The one source for main.c, loops.sx and sdk/tests/cache_timing.py, which reads it.
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The question (#227): the SH7604 manual's tables give an access's states with no contention, and say they grow
 *    if an instruction fetch competes with a data access (table 2.12's note, p. 32): the cache answers
 *    one access a cycle (8.4.1, p. 216), and an instruction fetch is a longword (6.2.3, p. 113). How much a cached
 *    access costs past its state, and how that depends on what is between two accesses, the manual doesn't say. On
 *    the console a cached load in bus_timing's kernel of 8 in a row costs 1.48 (#117). This disc measures loads and
 *    stores that hit the cache with 0 to 3 NOPs after each, and loads from the data array (8.4.8, p. 224), which use
 *    the cache's bus only.
 *
 *    How a case measures (bus_timing_test.h's method): a kernel of loops.sx runs N and then 2N iterations between
 *    cpu_perf_start and cpu_perf_stop (the FRT at phi/8), and the difference cancels the call and the counter's own
 *    cycles. A kernel's iteration is DT, 8 accesses each followed by its gap of NOPs, BF/S and its slot's NOP, so
 *    	cycles per access = ((ticks(2N) - ticks(N)) * 8 / N - CT_FRAME_STATES - 8 * gap) / 8
 *    An access with no contention costs its 1 state (table 2.12), so 1.00 is an access that met no fetch.
 *
 *    0.3.0 (cheviman/saturn-chevoz#163, #75, #148): each case is timed four ways: N and 2N as before, with nothing
 *    between (N cold: the kernel's first run of the case, which may pay its misses), for every case; then, for every
 *    case again, after a short run of the kernel that leaves its lines in the cache, N and N again (warm). The page's figure is that first pair, the one the
 *    console has answered. CACHED_S2 and S3 also at N = 1024.
 *    And the 6-instruction loop of cheviman/saturn-fullset#399's probe (MOV.L of a cached flag, TST, BF, ADD, CMP/HS,
 *    BF) with its top at 0, 4, 8 and 12 bytes into a cache line (cheviman/saturn-chevoz#75's comment of 08-12-2026).
 */

#ifndef CACHE_TIMING_TEST_H
#define CACHE_TIMING_TEST_H

// ---------- The kernels (loops.sx) ----------
// Each takes the iteration count in R4 (at least 1) and the address in R5; R0-R3 are scratch. A load's destination
// rotates over R0-R3 and nothing reads it, so no load waits for another (table 2.12's other note).
#define CT_K_LOAD_G0		0	// 8 of MOV.L @R5,Rn
#define CT_K_LOAD_G1		1	// 8 of MOV.L @R5,Rn; NOP
#define CT_K_LOAD_G2		2	// 8 of MOV.L @R5,Rn; NOP; NOP
#define CT_K_LOAD_G3		3	// 8 of MOV.L @R5,Rn; NOP; NOP; NOP
#define CT_K_STORE_G0		4	// 8 of MOV.L R0,@R5
#define CT_K_STORE_G1		5	// the same, a NOP after each
#define CT_K_STORE_G2		6	// two NOPs after each
#define CT_K_STORE_G3		7	// three NOPs after each
#define CT_KERNELS		8
#define CT_GAPS			4	// the kernels' gaps: 0 to 3 NOPs, the kernel's number modulo CT_GAPS

#define CT_FRAME_STATES		4	// DT 1 (table 2.13) + BF/S 2 when it branches (2.16) + NOP 1 (2.17)
#define CT_ACCESSES		8
#define CT_NOP_STATES		1	// table 2.17

// ---------- The layout (#404) ----------
// Bytes of NOPs linked ahead of the kernels, 0 for none: another layout of the same program. What a figure moves
// with it is how far the code's place reaches, on the console as on the emulator (cache_timing.py --pad). Each kernel
// still starts on a cache line, so the kernels move by whole lines.
#ifndef CT_PADDING
#define CT_PADDING		0
#endif
#define CT_INSTRUCTION_BYTES	2	// every SH-2 instruction is 16 bits (SH7604 manual 2.3, p. 19)

// ---------- The areas ----------
#define CT_AREA_CACHED		0	// main.c's buffer through the cache, read once before so every access hits
#define CT_AREA_DATA_ARRAY	1	// the data array (A31-A29 = 110, table 8.2, p. 216): way 0's first line
#define CT_AREAS		2

// The data array's address (8.4.8, p. 224): way 0, entry 0. Read only: writing it would write a line the cache may
// hold (p. 225).
#define CT_ADDR_DATA_ARRAY	0xC0000000UL

// ---------- The cases ----------
// X(name, area, kernel): every case runs on the master, alone, with the cache on. The order is the record's and the
// page's.
#define CT_CASES(X) \
	X(CACHED_L0,		CT_AREA_CACHED,		CT_K_LOAD_G0) \
	X(CACHED_L1,		CT_AREA_CACHED,		CT_K_LOAD_G1) \
	X(CACHED_L2,		CT_AREA_CACHED,		CT_K_LOAD_G2) \
	X(CACHED_L3,		CT_AREA_CACHED,		CT_K_LOAD_G3) \
	X(CACHED_S0,		CT_AREA_CACHED,		CT_K_STORE_G0) \
	X(CACHED_S1,		CT_AREA_CACHED,		CT_K_STORE_G1) \
	X(CACHED_S2,		CT_AREA_CACHED,		CT_K_STORE_G2) \
	X(CACHED_S3,		CT_AREA_CACHED,		CT_K_STORE_G3) \
	X(ARRAY_L0,		CT_AREA_DATA_ARRAY,	CT_K_LOAD_G0) \
	X(ARRAY_L1,		CT_AREA_DATA_ARRAY,	CT_K_LOAD_G1) \
	X(ARRAY_L2,		CT_AREA_DATA_ARRAY,	CT_K_LOAD_G2) \
	X(ARRAY_L3,		CT_AREA_DATA_ARRAY,	CT_K_LOAD_G3)

#ifndef __ASSEMBLER__
#define CT_ENUM(name, area, kernel)	CT_CASE_##name,
enum { CT_CASES(CT_ENUM) CT_CASE_COUNT };
#undef CT_ENUM
#endif

// N, bus_timing's: the slowest case's 2N (the stores, about 3.6 cycles each past their gap) stays under one FRT wrap.
#define CT_ITERATIONS		256

// ---------- 0.3.0 ----------
#define CT_RUN_COLD		0
#define CT_RUN_WARM		1
#define CT_RUN_DOUBLE		2
#define CT_RUN_AGAIN		3
#define CT_RUNS			4
#define CT_WARM_ITERATIONS	4
// The longer runs, CACHED_S2's and S3's: 2N of S3 is 2048 x (4 + 8 x (3.1 + 3)) cycles, about 13,000 ticks.
#define CT_LONG_ITERATIONS	1024
#define CT_LONG_CASES		2
#define CT_LONG_FIRST		CT_CASE_CACHED_S2
// The flag loop's rounds, and its four places in a line.
#define CT_ROUNDS		2048
#define CT_LOOPS		4

// ---------- The record ----------
// In VDP2 VRAM's bank B0 at CT_RECORD_OFFSET (from the start of VDP2 VRAM, as the emulator's dump is); 32-bit words,
// big-endian:
//	CT_W_TICKS + 4k + run		case k's ticks by CT_RUN_* (N cold, N warm, 2N, N warm); every case's N and 2N run first
//	CT_W_LONG + 2j, + 2j + 1	CACHED_S2 and S3 at N = 1024 and 2N
//	CT_W_LOOP + 2o, + 2o + 1	the flag loop at offset 4o, N = CT_ROUNDS and 2N
//	CT_W_CCR			the master's CCR while it measured
//	CT_W_DONE			CT_DONE, written last
#define CT_RECORD_OFFSET	0x5C000
#define CT_W_TICKS		0
#define CT_W_LONG		(CT_W_TICKS + CT_RUNS * CT_CASE_COUNT)
#define CT_W_LOOP		(CT_W_LONG + 2 * CT_LONG_CASES)
#define CT_W_CCR		(CT_W_LOOP + 2 * CT_LOOPS)
#define CT_W_DONE		(CT_W_CCR + 1)
#define CT_RECORD_WORDS		(CT_W_DONE + 1)
#define CT_DONE			0x43544D47UL	/* "CTMG" */

// The master's CCR (H'FFFFFE92, 8.2, p. 214), a byte.
#define CT_CCR			0xFFFFFE92UL

#endif /* !CACHE_TIMING_TEST_H */
