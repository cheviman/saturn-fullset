/**
 *    Name:         bus_timing_test.h
 *    Description:  The bus timing disc (#117): what it measures, the kernels' states by the SH7604 manual, the areas,
 *                  the cases and where it leaves the ticks. The one source for main.c, loops.sx and
 *                  sdk/tests/bus_timing.py, which reads it.
 *    Version:      0.3.0
 *    Created:      27-11-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The question (#117): what an SH-2's access to each area costs, which the manuals don't give whole. The SH7604
 *    manual gives the CPU's bus cycles for the bus state controller's settings, which the BIOS chose (the disc shows
 *    BCR1, BCR2, WCR and MCR); what the SCU adds for the B-bus, what the VDPs' own accesses take from the CPU, and how
 *    much the master and the slave slow each other are in no manual we have. So the console measures them, and the
 *    native emulator is checked against the console (bus_timing.py).
 *
 *    How a case measures: a kernel of loops.sx runs N and then 2N iterations between cpu_perf_start and
 *    cpu_perf_stop (#114's counters, the FRT at phi/8), and the difference of the two cancels the call and the
 *    counter's own cycles. A kernel's iteration is a fixed frame (DT, the body, BF/S and its slot) around a number of
 *    accesses, so
 *    	cycles per access = ((ticks(2N) - ticks(N)) * 8 / N - BT_K_x_OVERHEAD) / BT_K_x_ACCESSES
 *    where the overhead is the frame's states with no contention (table 2.13 for DT and ADD, 2.16 for BF/S, 2.17
 *    for NOP, as sh2-ops.def has them). An access with no wait costs its instruction's 1 state (table 2.12), so a
 *    figure of 1.00 is an access the bus answered at once. The kernels run from the cache, so their fetches take no
 *    bus cycle, except the _CT ones, whose figure is an access and its share of the frame's fetches, all on the bus
 *    (#323); the areas are read and written through the cache-through partition (SH7604 manual table 8.2, p. 216),
 *    so every access goes to the bus.
 */

#ifndef BUS_TIMING_TEST_H
#define BUS_TIMING_TEST_H

// ---------- The kernels (loops.sx) ----------
// Each takes the iteration count in R4 (at least 1) and the address in R5; R0-R3 are scratch. The overhead is DT 1,
// BF/S 2 when it branches, the slot's NOP 1: 4 states. The last iteration's BF/S doesn't branch, which the N and 2N
// difference cancels.
#define BT_K_NOPS		0	// 8 NOPs: the control, 1.00 a NOP by table 2.17
#define BT_K_READ_B		1	// 8 MOV.B @R5,Rn
#define BT_K_READ_W		2	// 8 MOV.W @R5,Rn
#define BT_K_READ_L		3	// 8 MOV.L @R5,Rn
#define BT_K_WRITE_B		4	// 8 MOV.B R0,@R5
#define BT_K_WRITE_W		5	// 8 MOV.W R0,@R5
#define BT_K_WRITE_L		6	// 8 MOV.L R0,@R5
#define BT_K_WRITE_L_SPACED	7	// 1 MOV.L R0,@R5 then 15 NOPs: a write with time to finish before the next
#define BT_K_READ_L_STRIDE	8	// 8 of MOV.L @R5,R0; ADD #16,R5: a new 16-byte line each read (cache misses)
// The NOPs and the longword writes again, run from their cache-through address (A31-A29 = 001, SH7604 manual table
// 8.2, p.216) with the cache on: every fetch goes to the bus, as an __uncached_function's do (#244). libmic3d's area
// purges run that way since #244, and mic3d_dual's slave and split master took longer on the console than on the
// native with them (#323).
#define BT_K_NOPS_CT		9	// BT_K_NOPS from the cache-through partition
#define BT_K_WRITE_L_CT		10	// BT_K_WRITE_L from the cache-through partition
// 0.3.0. Writes that take their value from R6 (the third argument), for registers that must not get a leftover of R0:
// back to back, and one write and then 15 or 48 NOPs (cheviman/saturn-chevoz#186, #187, #192).
#define BT_K_REG_WW		11	// 8 MOV.W R6,@R5
#define BT_K_REG_WL		12	// 8 MOV.L R6,@R5
#define BT_K_REG_WW_S15		13
#define BT_K_REG_WW_S48		14
#define BT_K_REG_WL_S15		15
#define BT_K_REG_WL_S48		16
// A longword write and then 48 NOPs: past the longest hold the native has (34.30, sound RAM), so the bus is free
// again at the next write and the figure carries none of the hold (cheviman/saturn-chevoz#193).
#define BT_K_WRITE_L_S48	17
// BT_K_NOPS again, copied to low work RAM and run there with the cache off (cheviman/saturn-chevoz#189).
#define BT_K_NOPS_COPY		18
#define BT_KERNELS		19

#define BT_FRAME_STATES		4	// DT 1 + BF/S 2 + NOP 1
#define BT_K_ACCESSES		8	// the accesses of every kernel but the spaced write
#define BT_K_SPACED_ACCESSES	1
#define BT_K_SPACED_NOPS	15
#define BT_K_SPACED48_NOPS	48
#define BT_K_STRIDE		16	// SH7604 manual 8.1: a cache line is 16 bytes
#define BT_K_STRIDE_ADD_STATES	1	// ADD #imm,Rn, table 2.13

// ---------- The areas ----------
// The cache-through addresses of the SCU's map (SCU User's Manual, Figure 1.5), each at a place nothing else uses
// while the disc runs. The HWRAM areas are main.c's own buffer, which only it knows the address of.
#define BT_AREA_HWRAM		0	// main.c's buffer, cache-through
#define BT_AREA_HWRAM_CACHED	1	// main.c's buffer through the cache, after a first read: the hit, a control
#define BT_AREA_HWRAM_SWEEP	2	// BT_SWEEP_BASE through the cache, a line each read: the line fill (#116)
#define BT_AREA_LWRAM		3	// 0x202F0000: the last 64 KB of low work RAM
#define BT_AREA_VDP1_VRAM	4	// 0x25C7F000: the end of VDP1 VRAM, past any command list; VDP1 idle (PTMR 0)
#define BT_AREA_VDP1_FB		5	// 0x25CBF000: the end of the frame buffer VDP1 isn't drawing
#define BT_AREA_VDP2_VRAM	6	// 0x25E5F000: bank B0's end, which no screen reads; display off
#define BT_AREA_VDP2_VRAM_ON	7	// the same, display on
#define BT_AREA_VDP2_VRAM_B1	8	// 0x25E7B000: bank B1, whose cycles the text screen reads (NBG3's character data in
					// T3 and pattern names in T7, CYCB1 0xFFF7 0xFFF3), below its font (0x7C000); display
					// on. No bank gives the CPU a timing (access command 0xE): the others are all 0xF.
#define BT_AREA_VDP2_CRAM	9	// 0x25F00400: colour RAM's palette 32, which no screen uses
#define BT_AREA_SOUND_RAM	10	// 0x25A7F000: the end of sound RAM; the 68000 off (SMPC SNDOFF)
#define BT_AREA_BIOS_ROM	11	// 0x20000100: read only
#define BT_AREA_SMPC		12	// 0x20100063: SF, read only, a byte
#define BT_AREA_SCU		13	// 0x25FE00C8: VER, read only, a longword
#define BT_AREA_VDP1_REG	14	// 0x25D00010: EDSR, read only, a word
#define BT_AREA_VDP2_REG	15	// 0x25F8000A: VCNT, read only, a word
// The NOPs kernel run with the cache off (CCR's CE cleared, SH7604 manual 8.2.1): its fetches go to high work RAM,
// where it is, so the figure is a NOP's cost with its fetch on the bus. main.c turns the cache on and purges it after.
#define BT_AREA_CACHE_OFF	16
// #228: bank B0's end again, display on, with B0's cycle pattern registers giving the CPU every timing (CYCB0L and
// CYCB0U 0xEEEE, access command 1110: ST-058-R2 p. 40, Table 3.5); B0 holds nothing a screen reads. By the manual
// (pp. 35-36) the VDP2 then lets the CPU in at once, so the figure should be the display-off one. Measured last,
// after the other display-on cases, so that their beam positions stay as on the console's first run (27-11-2026).
#define BT_AREA_VDP2_VRAM_CPU	17
// The associative purge partition (A31-A29 = 010, SH7604 manual 8.4.7, p.224) over main.c's buffer: a write there
// invalidates the buffer's line in this CPU's cache and is what cpu_cache_area_purge does a line (#323). Its cases
// and NOPS_CT run after #228's (the display doesn't touch them: high work RAM, and the purge reaches no bus).
#define BT_AREA_PURGE		18
// 0.3.0 (cheviman/saturn-chevoz#186, #187, #188, #189, #192, #193). Registers that a write leaves as they were or
// that nothing uses while the disc runs: the CD block's HIRQ written 0xFFFF (a 0 bit clears, a 1 leaves it); the SCSP's
// slot 31 LEA, the slot never keyed on and the 68000 off; VDP1's EWDR; VDP2's colour offset B blue, no screen using
// offset B; the SCU's T0C, its timer off.
#define BT_AREA_CD_HIRQ		19	// 0x25890008
#define BT_AREA_CD_DATA		20	// 0x25818000, the data port, read with no transfer set up
#define BT_AREA_SCSP_REG	21	// 0x25B003E6
#define BT_AREA_VDP1_EWDR	22	// 0x25D00006
#define BT_AREA_VDP2_COBB	23	// 0x25F8011E
#define BT_AREA_SCU_T0C		24	// 0x25FE0090
#define BT_AREA_BACKUP		25	// 0x20180001: backup RAM's odd bytes hold the data. READ ONLY: the user's saves.
#define BT_AREA_BACKUP_WORD	26	// 0x20180000, read only
#define BT_AREA_LWRAM_SWEEP	27	// BT_LWRAM_SWEEP_BASE through the cache, a line each read
#define BT_AREA_LWRAM_CACHE_OFF	28	// the NOPs run from BT_ADDR_LWRAM_CODE with the cache off
#define BT_AREAS		29

#define BT_ADDR_CD_HIRQ		0x25890008UL
#define BT_ADDR_CD_DATA		0x25818000UL
#define BT_ADDR_SCSP_LEA31	0x25B003E6UL
#define BT_ADDR_VDP1_EWDR	0x25D00006UL
#define BT_ADDR_VDP2_COBB	0x25F8011EUL
#define BT_ADDR_SCU_T0C		0x25FE0090UL
#define BT_ADDR_BACKUP_B	0x20180001UL
#define BT_ADDR_BACKUP_W	0x20180000UL
#define BT_LWRAM_SWEEP_BASE	0x00280000UL
#define BT_ADDR_LWRAM_CODE	0x202E0000UL
#define BT_LWRAM_CODE_BYTES	64

#define BT_ADDR_LWRAM		0x202F0000UL
#define BT_ADDR_VDP1_VRAM	0x25C7F000UL
#define BT_ADDR_VDP1_FB		0x25CBF000UL
#define BT_ADDR_VDP2_VRAM	0x25E5F000UL
#define BT_ADDR_VDP2_VRAM_B1	0x25E7B000UL
#define BT_ADDR_VDP2_CRAM	0x25F00400UL
#define BT_ADDR_SOUND_RAM	0x25A7F000UL
#define BT_ADDR_BIOS_ROM	0x20000100UL
#define BT_ADDR_SMPC_SF		0x20100063UL
#define BT_ADDR_SCU_VER		0x25FE00C8UL
#define BT_ADDR_VDP1_EDSR	0x25D00010UL
#define BT_ADDR_VDP2_VCNT	0x25F8000AUL
// The sweep reads 2N iterations of 8 lines: 2 * BT_ITERATIONS * 8 * 16 bytes = 64 KB of high work RAM past the program.
#define BT_SWEEP_BASE		0x06080000UL

// ---------- The cases ----------
// X(name, area, kernel): every case runs on the master, alone. The order is the record's and the pages'.
#define BT_CASES(X) \
	X(NOPS,			BT_AREA_HWRAM,		BT_K_NOPS) \
	X(NOPS_CACHE_OFF,	BT_AREA_CACHE_OFF,	BT_K_NOPS) \
	X(HWRAM_CACHED_RL,	BT_AREA_HWRAM_CACHED,	BT_K_READ_L) \
	X(HWRAM_RB,		BT_AREA_HWRAM,		BT_K_READ_B) \
	X(HWRAM_RW,		BT_AREA_HWRAM,		BT_K_READ_W) \
	X(HWRAM_RL,		BT_AREA_HWRAM,		BT_K_READ_L) \
	X(HWRAM_WB,		BT_AREA_HWRAM,		BT_K_WRITE_B) \
	X(HWRAM_WW,		BT_AREA_HWRAM,		BT_K_WRITE_W) \
	X(HWRAM_WL,		BT_AREA_HWRAM,		BT_K_WRITE_L) \
	X(HWRAM_WLS,		BT_AREA_HWRAM,		BT_K_WRITE_L_SPACED) \
	X(HWRAM_SWEEP,		BT_AREA_HWRAM_SWEEP,	BT_K_READ_L_STRIDE) \
	X(LWRAM_RB,		BT_AREA_LWRAM,		BT_K_READ_B) \
	X(LWRAM_RW,		BT_AREA_LWRAM,		BT_K_READ_W) \
	X(LWRAM_RL,		BT_AREA_LWRAM,		BT_K_READ_L) \
	X(LWRAM_WB,		BT_AREA_LWRAM,		BT_K_WRITE_B) \
	X(LWRAM_WW,		BT_AREA_LWRAM,		BT_K_WRITE_W) \
	X(LWRAM_WL,		BT_AREA_LWRAM,		BT_K_WRITE_L) \
	X(LWRAM_WLS,		BT_AREA_LWRAM,		BT_K_WRITE_L_SPACED) \
	X(VDP1_VRAM_RB,		BT_AREA_VDP1_VRAM,	BT_K_READ_B) \
	X(VDP1_VRAM_RW,		BT_AREA_VDP1_VRAM,	BT_K_READ_W) \
	X(VDP1_VRAM_RL,		BT_AREA_VDP1_VRAM,	BT_K_READ_L) \
	X(VDP1_VRAM_WB,		BT_AREA_VDP1_VRAM,	BT_K_WRITE_B) \
	X(VDP1_VRAM_WW,		BT_AREA_VDP1_VRAM,	BT_K_WRITE_W) \
	X(VDP1_VRAM_WL,		BT_AREA_VDP1_VRAM,	BT_K_WRITE_L) \
	X(VDP1_VRAM_WLS,	BT_AREA_VDP1_VRAM,	BT_K_WRITE_L_SPACED) \
	X(VDP1_FB_RB,		BT_AREA_VDP1_FB,	BT_K_READ_B) \
	X(VDP1_FB_RW,		BT_AREA_VDP1_FB,	BT_K_READ_W) \
	X(VDP1_FB_RL,		BT_AREA_VDP1_FB,	BT_K_READ_L) \
	X(VDP1_FB_WB,		BT_AREA_VDP1_FB,	BT_K_WRITE_B) \
	X(VDP1_FB_WW,		BT_AREA_VDP1_FB,	BT_K_WRITE_W) \
	X(VDP1_FB_WL,		BT_AREA_VDP1_FB,	BT_K_WRITE_L) \
	X(VDP1_FB_WLS,		BT_AREA_VDP1_FB,	BT_K_WRITE_L_SPACED) \
	X(VDP2_VRAM_RB,		BT_AREA_VDP2_VRAM,	BT_K_READ_B) \
	X(VDP2_VRAM_RW,		BT_AREA_VDP2_VRAM,	BT_K_READ_W) \
	X(VDP2_VRAM_RL,		BT_AREA_VDP2_VRAM,	BT_K_READ_L) \
	X(VDP2_VRAM_WB,		BT_AREA_VDP2_VRAM,	BT_K_WRITE_B) \
	X(VDP2_VRAM_WW,		BT_AREA_VDP2_VRAM,	BT_K_WRITE_W) \
	X(VDP2_VRAM_WL,		BT_AREA_VDP2_VRAM,	BT_K_WRITE_L) \
	X(VDP2_VRAM_WLS,	BT_AREA_VDP2_VRAM,	BT_K_WRITE_L_SPACED) \
	X(VDP2_VRAM_ON_RL,	BT_AREA_VDP2_VRAM_ON,	BT_K_READ_L) \
	X(VDP2_VRAM_ON_WL,	BT_AREA_VDP2_VRAM_ON,	BT_K_WRITE_L) \
	X(VDP2_VRAM_B1_RL,	BT_AREA_VDP2_VRAM_B1,	BT_K_READ_L) \
	X(VDP2_VRAM_B1_WL,	BT_AREA_VDP2_VRAM_B1,	BT_K_WRITE_L) \
	X(VDP2_CRAM_RW,		BT_AREA_VDP2_CRAM,	BT_K_READ_W) \
	X(VDP2_CRAM_RL,		BT_AREA_VDP2_CRAM,	BT_K_READ_L) \
	X(VDP2_CRAM_WW,		BT_AREA_VDP2_CRAM,	BT_K_WRITE_W) \
	X(VDP2_CRAM_WL,		BT_AREA_VDP2_CRAM,	BT_K_WRITE_L) \
	X(VDP2_CRAM_WLS,	BT_AREA_VDP2_CRAM,	BT_K_WRITE_L_SPACED) \
	X(SOUND_RAM_RB,		BT_AREA_SOUND_RAM,	BT_K_READ_B) \
	X(SOUND_RAM_RW,		BT_AREA_SOUND_RAM,	BT_K_READ_W) \
	X(SOUND_RAM_RL,		BT_AREA_SOUND_RAM,	BT_K_READ_L) \
	X(SOUND_RAM_WB,		BT_AREA_SOUND_RAM,	BT_K_WRITE_B) \
	X(SOUND_RAM_WW,		BT_AREA_SOUND_RAM,	BT_K_WRITE_W) \
	X(SOUND_RAM_WL,		BT_AREA_SOUND_RAM,	BT_K_WRITE_L) \
	X(SOUND_RAM_WLS,	BT_AREA_SOUND_RAM,	BT_K_WRITE_L_SPACED) \
	X(BIOS_ROM_RB,		BT_AREA_BIOS_ROM,	BT_K_READ_B) \
	X(BIOS_ROM_RW,		BT_AREA_BIOS_ROM,	BT_K_READ_W) \
	X(BIOS_ROM_RL,		BT_AREA_BIOS_ROM,	BT_K_READ_L) \
	X(SMPC_RB,		BT_AREA_SMPC,		BT_K_READ_B) \
	X(SCU_RL,		BT_AREA_SCU,		BT_K_READ_L) \
	X(VDP1_REG_RW,		BT_AREA_VDP1_REG,	BT_K_READ_W) \
	X(VDP2_REG_RW,		BT_AREA_VDP2_REG,	BT_K_READ_W) \
	X(VDP2_VRAM_CPU_RL,	BT_AREA_VDP2_VRAM_CPU,	BT_K_READ_L) \
	X(VDP2_VRAM_CPU_WL,	BT_AREA_VDP2_VRAM_CPU,	BT_K_WRITE_L) \
	X(NOPS_CT,		BT_AREA_HWRAM,		BT_K_NOPS_CT) \
	X(PURGE_WL,		BT_AREA_PURGE,		BT_K_WRITE_L) \
	X(PURGE_WL_CT,		BT_AREA_PURGE,		BT_K_WRITE_L_CT) \
	X(HW_WL48,	BT_AREA_HWRAM,		BT_K_WRITE_L_S48) \
	X(V1VRAM_WL48,		BT_AREA_VDP1_VRAM,	BT_K_WRITE_L_S48) \
	X(V2VRAM_WL48,		BT_AREA_VDP2_VRAM,	BT_K_WRITE_L_S48) \
	X(SNDRAM_WL48,		BT_AREA_SOUND_RAM,	BT_K_WRITE_L_S48) \
	X(V1REG_WW,		BT_AREA_VDP1_EWDR,	BT_K_REG_WW) \
	X(V1REG_WW15,		BT_AREA_VDP1_EWDR,	BT_K_REG_WW_S15) \
	X(V1REG_WW48,		BT_AREA_VDP1_EWDR,	BT_K_REG_WW_S48) \
	X(V2REG_WW,		BT_AREA_VDP2_COBB,	BT_K_REG_WW) \
	X(V2REG_WW15,		BT_AREA_VDP2_COBB,	BT_K_REG_WW_S15) \
	X(V2REG_WW48,		BT_AREA_VDP2_COBB,	BT_K_REG_WW_S48) \
	X(SCUREG_WL,		BT_AREA_SCU_T0C,	BT_K_REG_WL) \
	X(SCUREG_WL15,		BT_AREA_SCU_T0C,	BT_K_REG_WL_S15) \
	X(SCUREG_WL48,		BT_AREA_SCU_T0C,	BT_K_REG_WL_S48) \
	X(SCSP_RW,		BT_AREA_SCSP_REG,	BT_K_READ_W) \
	X(SCSP_WW,		BT_AREA_SCSP_REG,	BT_K_REG_WW) \
	X(SCSP_WW15,		BT_AREA_SCSP_REG,	BT_K_REG_WW_S15) \
	X(SCSP_WW48,		BT_AREA_SCSP_REG,	BT_K_REG_WW_S48) \
	X(BACKUP_RB,		BT_AREA_BACKUP,		BT_K_READ_B) \
	X(BACKUP_RW,		BT_AREA_BACKUP_WORD,	BT_K_READ_W) \
	X(LWRAM_SWEEP,		BT_AREA_LWRAM_SWEEP,	BT_K_READ_L_STRIDE) \
	X(LW_NOPS_COFF,		BT_AREA_LWRAM_CACHE_OFF, BT_K_NOPS_COPY) \
	X(CDHIRQ_RW,		BT_AREA_CD_HIRQ,	BT_K_READ_W) \
	X(CDHIRQ_WW,		BT_AREA_CD_HIRQ,	BT_K_REG_WW) \
	X(CDHIRQ_WW15,		BT_AREA_CD_HIRQ,	BT_K_REG_WW_S15) \
	X(CDHIRQ_WW48,		BT_AREA_CD_HIRQ,	BT_K_REG_WW_S48) \
	X(CDDATA_RL,		BT_AREA_CD_DATA,	BT_K_READ_L)

#ifndef __ASSEMBLER__
#define BT_ENUM(name, area, kernel)	BT_CASE_##name,
enum { BT_CASES(BT_ENUM) BT_CASE_COUNT };
#undef BT_ENUM
#endif

// N: the sweep's 2N must stay inside its 64 KB, and the slowest case's 2N under the FRT's wraps cpu_perf counts.
#define BT_ITERATIONS		256

// ---------- SCU DMA (cheviman/saturn-chevoz#190, #210) ----------
// The master starts a level (software start) and runs a loop from its cache, a flag read and an add a round, until
// the level's end interrupt sets the flag; the FRT times the D_EN write to the loop's end (bt_dma_run). The flag
// through the cache: the loop uses no bus, so the time is the transfer's own, and the start, the interrupt's way in
// and the handler, which every case pays alike. The flag through the cache-through partition: each round goes to the
// C-bus, so the rounds done in the time say how long the master was held off it. Each case runs three times.
// X(name, level, source, destination): BTD_HW is work RAM-H, BTD_A the A-bus (CS0, read only), the rest B-bus.
#define BTD_HW			0
#define BTD_A			1
#define BTD_SND			2
#define BTD_V1			3
#define BTD_V2			4
#define BTD_DIRECT(X, l) \
	X(l, BTD_HW, BTD_SND) X(l, BTD_HW, BTD_V1) X(l, BTD_HW, BTD_V2) \
	X(l, BTD_A, BTD_SND) X(l, BTD_A, BTD_V1) X(l, BTD_A, BTD_V2) X(l, BTD_A, BTD_HW)
#define BTD_CASES(X)		BTD_DIRECT(X, 0) BTD_DIRECT(X, 1) BTD_DIRECT(X, 2)
#define BTD_ROWS		21
// After them, level 0 indirect: the same source and destination pairs, a table of 4 entries of a quarter each.
#define BTD_INDIRECT_ROWS	7
#define BTD_ALL_ROWS		(BTD_ROWS + BTD_INDIRECT_ROWS)
#define BTD_SIZES		4	// 4, 16, 64 and 1024 bytes
#define BTD_RUNS		3
#define BTD_ENTRIES		4
#define BTD_A_SOURCE		0x22400000UL	/* CS0; only read */
#define BTD_FREE_ROUNDS		2000		// the loop with no DMA: the free rate, and the no-start control
#define BTD_LIMIT		0x8000		// rounds before a case is given up

// ---------- Both SH-2 at once ----------
// A pair runs a victim's kernel N and 2N times, as above, while the other CPU runs the aggressor's kernel on its own
// area for BT_DUAL_AGGRESSOR_ITERATIONS, started first and long enough to cover both of the victim's runs. The
// victim's figure, against its case above, is what the other CPU takes from it. X(name, victim, victim's area,
// victim's kernel, aggressor's area, aggressor's kernel); the victim is BT_MASTER or BT_SLAVE.
#define BT_MASTER		0
#define BT_SLAVE		1
#define BT_DUAL(X) \
	X(S_HWRAM_RL,		BT_SLAVE,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_NOPS) \
	X(M_HWRAM_RL_S_HWRAM_RL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_READ_L) \
	X(S_HWRAM_RL_M_HWRAM_RL, BT_SLAVE,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_READ_L) \
	X(M_HWRAM_WL_S_HWRAM_WL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_HWRAM,	BT_K_WRITE_L) \
	X(M_HWRAM_RL_S_LWRAM_RL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_LWRAM,	BT_K_READ_L) \
	X(M_HWRAM_RL_S_VDP2_RL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_VDP2_VRAM, BT_K_READ_L) \
	X(M_HWRAM_RL_S_NOPS,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_NOPS) \
	X(S_NOPS_CT,		BT_SLAVE,	BT_AREA_HWRAM,	BT_K_NOPS_CT,	BT_AREA_HWRAM,	BT_K_NOPS) \
	X(M_HWRAM_RL_S_NOPS_CT,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_NOPS_CT) \
	X(S_NOPS_CT_M_HWRAM_RL,	BT_SLAVE,	BT_AREA_HWRAM,	BT_K_NOPS_CT,	BT_AREA_HWRAM,	BT_K_READ_L) \
	X(M_HWRAM_RL_S_HWRAM_WL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_WRITE_L) \
	X(M_HWRAM_WL_S_HWRAM_RL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_HWRAM,	BT_K_READ_L) \
	X(M_HWRAM_WW_S_HWRAM_WW, BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_W,	BT_AREA_HWRAM,	BT_K_WRITE_W) \
	X(M_HWRAM_WL_S_HWRAM_WB, BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_HWRAM,	BT_K_WRITE_B) \
	X(M_HWRAM_WL_S_LWRAM_WL, BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_LWRAM,	BT_K_WRITE_L) \
	X(M_HWRAM_WL_S_VDP2_WL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_VDP2_VRAM, BT_K_WRITE_L) \
	X(M_HWRAM_WL_S_VDP2_RL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_WRITE_L,	BT_AREA_VDP2_VRAM, BT_K_READ_L) \
	X(M_HWRAM_RL_S_VDP2_WL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_VDP2_VRAM, BT_K_WRITE_L) \
	X(M_HWRAM_RL_S_VDP1_RL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_VDP1_VRAM, BT_K_READ_L) \
	X(M_HWRAM_RL_S_VDP1_WL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_VDP1_VRAM, BT_K_WRITE_L) \
	X(M_HWRAM_RL_S_SND_RL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_SOUND_RAM, BT_K_READ_L) \
	X(M_HWRAM_RL_S_SND_WL,	BT_MASTER,	BT_AREA_HWRAM,	BT_K_READ_L,	BT_AREA_SOUND_RAM, BT_K_WRITE_L) \
	X(M_VDP2_RL_S_HWRAM_RL,	BT_MASTER,	BT_AREA_VDP2_VRAM, BT_K_READ_L,	BT_AREA_HWRAM,	BT_K_READ_L) \
	X(M_VDP2_WL_S_VDP2_WL,	BT_MASTER,	BT_AREA_VDP2_VRAM, BT_K_WRITE_L, BT_AREA_VDP2_VRAM, BT_K_WRITE_L) \
	X(M_VDP2_RL_S_VDP1_RL,	BT_MASTER,	BT_AREA_VDP2_VRAM, BT_K_READ_L,	BT_AREA_VDP1_VRAM, BT_K_READ_L)
// The pairs the console has figures for: page 3 shows them, the rest have their own page.
#define BT_DUAL_FIRST		10

#ifndef __ASSEMBLER__
#define BT_DUAL_ENUM(name, victim, varea, vkernel, aarea, akernel)	BT_DUAL_##name,
enum { BT_DUAL(BT_DUAL_ENUM) BT_DUAL_COUNT };
#undef BT_DUAL_ENUM
#endif

// The aggressor's iterations: 32 times the victim's 3N (its N and 2N). It covers both of the victim's runs while an
// iteration of its kernel takes at least a 32nd of one of the victim's: the NOPs' 12 states cover a read kernel's
// 4 + 8 accesses up to 47 cycles an access. //? Each CPU's figures come from the console; the disc shows the pairs'
// own spans (BT_W_DUAL_SPAN) so a pair the aggressor did not cover is seen. Its long run only costs time: up to
// 5 M cycles, 0.2 s, at 25 cycles an access.
#define BT_DUAL_AGGRESSOR_ITERATIONS	(32 * 3 * BT_ITERATIONS)
// What the victim runs first, NOPs, so that the aggressor, which set its flag before masking and starting its
// counter, is in its kernel when the victim's runs start: 64 iterations are 768 states, against the few dozen of
// _timed's start.
#define BT_DUAL_SETTLE_ITERATIONS	64

// ---------- The bus state controllers ----------
// What the BIOS left in each SH-2's BSC (SH7604 manual section 7.2, table 7.3): BCR1, BCR2, WCR, MCR, RTCSR and
// RTCOR, read as longwords (7.2: "must be accessed in longwords"), their low 16 bits kept.
#define BT_BSC_BCR1		0xFFFFFFE0UL
#define BT_BSC_BCR2		0xFFFFFFE4UL
#define BT_BSC_WCR		0xFFFFFFE8UL
#define BT_BSC_MCR		0xFFFFFFECUL
#define BT_BSC_RTCSR		0xFFFFFFF0UL
#define BT_BSC_RTCOR		0xFFFFFFF8UL
#define BT_BSC_REGS		6
// And the cache's CCR (H'FFFFFE92, section 8.2.1), a byte.
#define BT_CCR			0xFFFFFE92UL

// ---------- The record ----------
// In VDP2 VRAM's bank B0 at BT_RECORD_OFFSET (from the start of VDP2 VRAM, as the emulator's dump is), below the
// area the VDP2 cases use; 32-bit words, big-endian:
//	BT_W_TICKS + 2k, + 2k + 1	case k's ticks for N and for 2N
//	BT_W_DUAL + 2d, + 2d + 1	pair d's victim's ticks for N and for 2N
//	BT_W_DUAL_SPAN + d		pair d's aggressor's ticks for its whole run, on its own FRT: it must be
//					longer than the victim's N and 2N together
//	BT_W_BSC + 6c + r		CPU c's (master 0, slave 1) BSC register r, in BT_BSC_* order
//	BT_W_CCR + c			CPU c's CCR
//	BT_W_DONE			BT_DONE, written last
// The DMA cases are on the screen and on stdout only.
#define BT_RECORD_OFFSET	0x5C000
#define BT_W_TICKS		0
#define BT_W_DUAL		(BT_W_TICKS + 2 * BT_CASE_COUNT)
#define BT_W_DUAL_SPAN		(BT_W_DUAL + 2 * BT_DUAL_COUNT)
#define BT_W_BSC		(BT_W_DUAL_SPAN + BT_DUAL_COUNT)
#define BT_W_CCR		(BT_W_BSC + 2 * BT_BSC_REGS)
#define BT_W_DONE		(BT_W_CCR + 2)
#define BT_RECORD_WORDS		(BT_W_DONE + 1)
#define BT_DONE			0x42555354UL	/* "BUST" */

#endif /* !BUS_TIMING_TEST_H */
