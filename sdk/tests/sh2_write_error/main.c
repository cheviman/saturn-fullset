/**
 *    Name:         main.c
 *    Description:  The SH-2 write error probe (#364): where a longword write that takes a CPU address error lands, in
 *                  high work RAM and in sound RAM, how many instructions complete after it when it is in a delay
 *                  slot, and whether a second write right after it goes out, as slCloseEvent's two link writes in
 *                  spec/sgl/event.md's s9. One row per case on the screen, for a photo of the console against the
 *                  native emulator's frame, and the same over the SCI.
 *    Version:      0.4.0
 *    Created:      05-12-2026
 *    Modified:     26-12-2026 (0.4.0: pages 2 to 5, cheviman/saturn-chevoz#221-#223), 08-12-2026 (0.2.0 after 0.1.0's photo; 0.3.0 after 0.2.0's: every row judged)
 *    Author:       Sebastian Toyos
 *
 *    Why: event.md's s9 has SGL take an address error on a longword write at 0xa5a5a5a9, which on the native lands in
 *    sound RAM at 0x5A5A8 (the native drops the two low bits, #233), and no second write after it. #233 measured on
 *    the console where a misaligned write lands in work RAM, high and low; nothing was measured for sound RAM, on the
 *    B-bus behind the SCU. #162 measured how many instructions complete after a write that errs (one after a MOV's,
 *    one more in a delay slot for a read), not for a write in a slot. libsgl's slCloseEvent (event.c, #364) follows
 *    each link write with SGL_LINK_GUARD instructions that write nothing: this disc says, on the console, whether
 *    that guard is enough and where s9's write lands.
 *
 *    The harness is sh2_exceptions' (#161: each case with its own VBR table and SR, the handlers record what was
 *    stacked, NONE's three ADD #1,R6 count what ran after the write), with one change: the handlers read the target's
 *    memory back themselves, three longwords, before anything else runs (cases.sx).
 *
 *    Each row fills three longwords with a pattern (WR_PATTERN_0..2), makes its write at the middle one (+0, +1, +2
 *    or +3 into it, the offset the row's label gives after W or S), shows the three longwords as the handler read
 *    them, and puts them back as they were: nothing is left changed. Judged (' ' as expected, '*' not): the TRAPA
 *    control, a longword write at +1 in high work RAM through the cache-through partition (#233 on the console: it
 *    lands aligned down, vector 09, R6 = 1; sh2_exceptions 0.5.0's rows 53-62, their +5 from the line's start) and
 *    an aligned longword write to sound RAM (no exception, the value at +0). Open ('?', shown, not
 *    judged): everything in sound RAM misaligned, every write in a delay slot, every second write. The back screen
 *    is green when every judged row is as expected, red when one is not; the control, sh2_write_error_control,
 *    expects TRAPA's vector one off and must come out red. The rows run in order of risk, s9's own address last.
 *
 *    0.2.0, after 0.1.0 on the console (US console + SAROO, folder "C-364 wrerr 904837a", 08-12-2026, green, SUM
 *    ACE229A8; docs/decisions.md, #364): rows 02-12 are judged by what the console gave, _expected's rule. Sound RAM,
 *    behind the SCU on the B-bus, drops only A0 of a misaligned longword write and takes it as two words from there
 *    (rows 05-06: 8485C1C2 C3C48A8B); high work RAM drops A1-A0 (#233). R6: one after the write, in a delay slot too
 *    (rows 07-08); with a second write right after that errs too, one after the second (rows 09-10), but none after
 *    it when the first was in a delay slot (rows 11-12). Row 13 too: on the console neither of s9's writes reached
 *    sound RAM by the handler's readback, where row 12, the same code and timing through the cache-through
 *    partition, showed both; so a write through the 101 partition reaches no memory there (where it goes, if
 *    anywhere, is rows 15-17's and the scan's question). Rows 14-21 are new and open, each a question 0.1.0 left:
 *    - 14, 15: rows 12 and 13 read back WR_LATE_FRAMES after the handler: whether s9's writes reach sound RAM later
 *      (14 is the control: row 12's writes are there at the handler already).
 *    - 16, 17: an aligned longword write through the 101 partition (table 7.3, p. 135: reserved), to sound RAM at
 *      0xA5A5A5A8 and to high work RAM: whether that partition reaches the bus when nothing else errs.
 *    - 18, 19: the two rules that give rows 09-13's R6 apart (cf1adab9's emu/src/sh2/sh2.cpp, AE_REARM_OWN): 2ND
 *      with the first write in the second half of its fetch longword, SL2 with both writes in one fetch longword. By
 *      the slot rule 18 gives R6 1 and 19 R6 0; by the fetch rule 18 gives 0 and 19 1.
 *    - 20: a longword read at +1 in a BRA's slot (#162's row 17 read a word there, R6 2; rows 07-08 wrote, R6 1).
 *    - 21: the faulting write, then an aligned write that doesn't err: R6 0 if rows 09-10's one more is the second
 *      error's, 1 if it is the second write's.
 *    And the scan: the bytes C1C2C3C4 as two words anywhere in sound RAM, VDP1 VRAM, VDP2 VRAM and low work RAM,
 *    counted before the rows and after them, with the first address after: where the 101 partition's writes of
 *    rows 13, 15 and 16 went, if anywhere. The legend lines are gone to make room; sdk/README.md has them.
 *
 *    0.3.0, after 0.2.0 on the console (folder "C-364 wrerr2 cf1adab", 08-12-2026, green, OK 13 BAD 00 OPEN 08,
 *    SUM 631EC331, SCAN 02 02 FFFFFFFF; the native 671E4033, SCAN 01 01): every row is judged, _expected's rule.
 *    Rows 14-17 as the native: nothing of the 101 partition's writes in sound RAM two frames later, nor of an
 *    aligned write there, to sound RAM or to high work RAM, nor anywhere the scan reads (two matches before the rows
 *    on the console, the same two after). R6 in rows 18-21 0, 1, 1 and 1, where the native gave 1, 0, 2 and 0: neither
 *    the slot nor a second error is what adds one, but the access's place in its fetch longword: with the faulting
 *    access first in it (A1 clear), one more completes when it is a delay slot or the next instruction makes an
 *    access of its own (rows 09-10, 19, 21; #162's row 17), and none more with A1 set (rows 07-08, 11-13, 18, 20).
 *    The cases are 0.2.0's, the same code: each case's first access has a label (cases.sx 0.3.0) for that rule.
 *
 *    0.4.0: page 1 is 0.3.0's, the control of the run. Then, all shown and none judged, the pages taking turns every
 *    8 s: page 2 the late address error's cases that could still move its rule (cheviman/saturn-chevoz#223); pages 3
 *    and 4 misaligned writes and reads in VDP1 VRAM, VDP2 VRAM and sound RAM (#221), R3 what a read loaded; page 5
 *    reads and writes through the reserved partitions 100 and 101 beside the cache-through one, and their time (#222).
 *    The A-bus is left out: SAROO answers there. Every longword the rows write is put back.
 */

#include <janus.h>

#include <stdio.h>
#include <string.h>

// The CPU state cases.sx gives every case: SR_CASE (M, Q, I3-I0, S and T all 1, SR layout 2.1.3).
#define SR_CASE			0x000003F3UL

// Vector numbers, table 4.3 (p. 67); TRAPA's is cases.sx's TRAPA_IMM.
#define VEC_GENERAL_ILLEGAL	4UL
#define VEC_SLOT_ILLEGAL	6UL
#define VEC_CPU_ADDRESS_ERROR	9UL
#define VEC_DMA_ADDRESS_ERROR	10UL
#define VEC_TRAPA		32UL
#define VEC_NONE		0xFFFFFFFFUL	// what cases.sx's _wr_none records
#define VBR_VECTORS		256		// the vector table's size (table 4.3)

// cases.sx's NONE_ADDS: an end that ran whole counts this many.
#define NONE_ADDS		3UL
// How many of the ADDs the console runs after a MOV whose access errs (#162, sh2_exceptions' LATE_ACCESS): one.
#define LATE_ACCESS		1UL
// One more with the faulting access first in its fetch longword (A1 clear) and in a delay slot or followed by an
// instruction that makes an access of its own (#364, 0.2.0 on the console; emu/src/sh2/sh2.cpp's
// AE_LATE_NEXT_ON_BUS). //? Why is not known; a read as the next access was not measured.
#define LATE_NEXT_ON_BUS	1UL
// A1 of an instruction's address: the second half of its fetch longword (the SH-2 fetches 32 bits, figure 5.7, p. 100).
#define FETCH_HALF		2UL

// The three longwords each row fills, the value its first write writes and its second (cases.sx, SECOND_OFFSET
// bytes on). No byte of the pattern is a byte of either value, so a row shows which bytes each write reached.
#define WR_PATTERN_0		0x80818283UL
#define WR_PATTERN_1		0x84858687UL
#define WR_PATTERN_2		0x88898A8BUL
#define WR_VALUE		0xC1C2C3C4UL
#define WR_SECOND		0xD1D2D3D4UL
#define WR_LONGS		3
// The first write aims at the middle longword: the readback starts one longword before it.
#define WR_LONG_BYTES		4UL
#define WR_WORD_BYTES		2UL
// cases.sx's SECOND_OFFSET: the second write's distance from the first.
#define WR_SECOND_OFFSET	4UL

// s9's write (event.md, slCloseEvent): 0xa5a5a5a9, A31-A29 = 101. On the native it lands in sound RAM at 0x5A5A8,
// its low 27 bits 0x05A5A5A9 being sound RAM's region (SCU User's Manual, figure 1.5, "Sound Region", 0x05A00000)
// with the two low bits dropped (#233). The sound RAM rows aim at the same longword through the cache-through
// partition. //? Where the 101 partition goes on the console is row 13's question: its
// readback reads sound RAM where the native puts the write.
#define WR_S9_ADDRESS		0xA5A5A5A9UL
#define WR_SOUND_RAM_BASE	0x25A00000UL	// figure 1.5's 0x05A00000, cache-through (libjanus's SOUND_RAM)
#define WR_SOUND_OFFSET		0x0005A5A8UL
#define WR_SOUND		(WR_SOUND_RAM_BASE + WR_SOUND_OFFSET)
// The 101 partition, H'A0000000-H'BFFFFFFF, which table 7.3 (p. 135) calls reserved: rows 16 and 17 write through it
// with nothing misaligned, to the address s9's would be aligned (0xA5A5A5A8) and to high work RAM.
#define WR_PART_101		0xA0000000UL
#define WR_PART_MASK		0x1FFFFFFFUL	// A28-A0: the address below the partition bits (table 8.2, p. 216)
#define WR_S9_ALIGNED		(WR_S9_ADDRESS & ~(WR_LONG_BYTES - 1))
// Rows 14 and 15 read back this many frames after the handler, far longer than any bus cycle (a frame is ~16.7 ms).
#define WR_LATE_FRAMES		2

// The scan (rows 13, 15, 16): every word of these, through the cache-through partition, for WR_VALUE's two halves in
// a row. Sound RAM is 512 KB (ST-077-R2, p. 2); VDP1's and VDP2's VRAM 512 KB each (libjanus's VDP1_VRAM_SIZE and
// VDP2_VRAM_SIZE; SCU User's Manual, figure 1.5, p. 6, where they sit); low work RAM 1 MB (LWRAM_SIZE).
#define WR_SOUND_RAM_SIZE	0x00080000UL
#define WR_SCAN_HIGH		((WR_VALUE >> 16) & 0xFFFFUL)
#define WR_SCAN_LOW		(WR_VALUE & 0xFFFFUL)
#define WR_SCAN_NONE		0xFFFFFFFFUL	// no match after the rows that wasn't there before them
// The matches found before the rows that are kept, so the one after them that is new is the one shown: on the native
// the BIOS's sound driver leaves a byte ramp in sound RAM with C1C2C3C4 in it, at 0x25A03848 (one before, 08-12-2026).
#define WR_SCAN_KEEP		8

// The screen: 352 x 224 (HORZ_NORMAL_B), 44 columns of 8 pixels and 28 rows, sh2_exceptions' layout. One row per
// case: "NN*VV R6 LABEL   -4       +0       +4": its number, the mark, the vector (-- none), R6 and the three
// longwords, the first write's at +0.
// 0.2.0's 21 rows take screen rows 3-23; rows 25 and 28 stay empty for expected.json.
#define LEFT_COL		1
#define TITLE_ROW		1
#define HEADER_ROW		2
#define FIRST_ROW		3
#define SUMMARY_ROW		26
#define SUM_ROW			27

// The back screen says the verdict, as sh2_exceptions': expected.json checks rows 25 and 28, which hold no text.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The control (CMakeLists.txt): the same disc expecting TRAPA's vector one off, so its screen must come out red.
#ifndef SH2_WR_CONTROL
#define SH2_WR_CONTROL		0
#endif
#if SH2_WR_CONTROL
#define VEC_TRAPA_EXPECTED	(VEC_TRAPA + 1)
#define TITLE			"SH7604 WRITE ERROR V4.0 CONTROL   1/5"
#else
#define VEC_TRAPA_EXPECTED	VEC_TRAPA
#define TITLE			"SH7604 WRITE ERROR V4.0           1/5"
#endif

// The checksum's rotation, sh2_exceptions': each word is XORed into the sum rotated left by 5.
#define SUM_ROTATE		5

// _wr_rec's words (cases.sx) and _wr_args'.
#define REC_VECTOR		0
#define REC_PC			1
#define REC_SR			2
#define REC_SP_DROP		3
#define REC_COUNT		4
#define REC_MEM			5
#define REC_R3			(REC_MEM + WR_LONGS)
#define REC_WORDS		(REC_R3 + 1)
#define ARG_ADDRESS		0
#define ARG_VALUE		1
#define ARG_SECOND		2
#define ARG_READBACK		3
#define ARG_WORDS		4

extern void wr_run(void (*entry)(void));
extern void wr_vec4(void);
extern void wr_vec6(void);
extern void wr_vec9(void);
extern void wr_vec10(void);
extern void wr_vec32(void);
extern volatile uint32_t wr_rec[REC_WORDS];
extern volatile uint32_t wr_args[ARG_WORDS];
extern void case_trapa(void);
extern void case_lw(void);
extern void case_lw_slot(void);
extern void case_lw_second(void);
extern void case_lw_slot_second(void);
extern void case_lw_second_h1(void);
extern void case_lw_slot_second_h0(void);
extern void case_lr_slot(void);
extern void case_lw_then_aligned(void);
extern void case_lw_at(void);
extern void case_lw_slot_at(void);
extern void case_lw_second_at(void);
extern void case_lw_slot_second_at(void);
extern void case_lw_second_h1_at(void);
extern void case_lw_slot_second_h0_at(void);
extern void case_lr_slot_at(void);
extern void case_lw_then_aligned_at(void);

// 0.4.0.
extern void case_ww(void);
extern void case_ww_at(void);
extern void case_rl(void);
extern void case_rw(void);
extern void case_rb(void);
#define LATE_DECLARE(n)		extern void n(void); extern void n##_at(void)
LATE_DECLARE(case_rd0); LATE_DECLARE(case_rd1); LATE_DECLARE(case_pc0); LATE_DECLARE(case_pc1);
LATE_DECLARE(case_br0); LATE_DECLARE(case_br1); LATE_DECLARE(case_wn0); LATE_DECLARE(case_wn1);
LATE_DECLARE(case_mw0); LATE_DECLARE(case_mw1); LATE_DECLARE(case_sl0); LATE_DECLARE(case_sl1);
extern void wr_reads(uint32_t rounds, const volatile void *a);
extern void wr_writes(uint32_t rounds, volatile void *a, uint32_t value);

// The longword the module-write cases' following access writes (cases.sx, LATE_MW): its address.
uint32_t wr_after __used;
static uint32_t _after_long;

// A byte of DMAC channel 0's SAR0, a longword register from H'FFFFFF80: sh2_exceptions' row 46 writes it (#43).
#define WR_ONCHIP_SAR0		0xFFFFFF80UL

uint32_t wr_vbr_table[VBR_VECTORS] __aligned(1024) __used;

// High work RAM's three longwords: the program's own, reached through the cache-through partition.
static uint32_t _wram_line[WR_LONGS] __aligned(16);

typedef enum {
	WR_TRAPA,		// no write
	WR_WRAM,		// high work RAM, cache-through
	WR_SOUND_RAM,		// sound RAM, cache-through
	WR_S9,			// s9's own address
	WR_S9A,			// s9's address aligned, through the 101 partition (row 16)
	WR_W9A			// high work RAM through the 101 partition (row 17)
} wr_where_t;

typedef enum {
	JUDGE_TRAPA,		// the vector only
	JUDGE_RULE,		// _expected's: the console's rule since 0.1.0's photo
	JUDGE_OPEN		// shown, not judged
} wr_judge_t;

typedef enum {
	WR_EARLY,		// the memory as the handler read it back
	WR_LATE			// read again WR_LATE_FRAMES after the handler
} wr_when_t;

typedef struct {
	uint8_t id;
	const char *label;
	void (*entry)(void);
	wr_where_t where;
	uint32_t offset;	// the first write's distance from the readback's middle longword
	wr_judge_t judge;
	wr_when_t when;
} wr_case_t;

typedef struct {
	uint32_t vector;
	uint32_t pc;
	uint32_t sr;
	uint32_t sp_drop;
	uint32_t count;
	uint32_t mem[WR_LONGS];
	char mark;
} wr_result_t;

// In order of risk: the controls, then the writes whose landing #233 measured, then sound RAM, the slots, the
// second writes, and s9's own address last.
static const wr_case_t _cases[] = {
	{1, "TRAPA", case_trapa, WR_TRAPA, 0, JUDGE_TRAPA, WR_EARLY},
	{2, "W+1 LW", case_lw, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{3, "S+0 LW", case_lw, WR_SOUND_RAM, 0, JUDGE_RULE, WR_EARLY},
	{4, "S+1 LW", case_lw, WR_SOUND_RAM, 1, JUDGE_RULE, WR_EARLY},
	{5, "S+2 LW", case_lw, WR_SOUND_RAM, 2, JUDGE_RULE, WR_EARLY},
	{6, "S+3 LW", case_lw, WR_SOUND_RAM, 3, JUDGE_RULE, WR_EARLY},
	{7, "W+1 SL", case_lw_slot, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{8, "S+1 SL", case_lw_slot, WR_SOUND_RAM, 1, JUDGE_RULE, WR_EARLY},
	{9, "W+1 2ND", case_lw_second, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{10, "S+1 2ND", case_lw_second, WR_SOUND_RAM, 1, JUDGE_RULE, WR_EARLY},
	{11, "W+1 SL2", case_lw_slot_second, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{12, "S+1 SL2", case_lw_slot_second, WR_SOUND_RAM, 1, JUDGE_RULE, WR_EARLY},
	{13, "S9 SL2", case_lw_slot_second, WR_S9, 1, JUDGE_RULE, WR_EARLY},
	{14, "S1 SL2L", case_lw_slot_second, WR_SOUND_RAM, 1, JUDGE_RULE, WR_LATE},
	{15, "S9 SL2L", case_lw_slot_second, WR_S9, 1, JUDGE_RULE, WR_LATE},
	{16, "S9A LW", case_lw, WR_S9A, 0, JUDGE_RULE, WR_EARLY},
	{17, "W9A LW", case_lw, WR_W9A, 0, JUDGE_RULE, WR_EARLY},
	{18, "W1 2NDH", case_lw_second_h1, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{19, "W1 SL2H", case_lw_slot_second_h0, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{20, "W1 SLR", case_lr_slot, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
	{21, "W1 2NDA", case_lw_then_aligned, WR_WRAM, 1, JUDGE_RULE, WR_EARLY},
};

#define CASE_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static wr_result_t _results[CASE_COUNT];

// The scan's regions (WR_SCAN_*), through the cache-through partition.
typedef struct {
	uint32_t base;
	uint32_t size;
} wr_region_t;

static const wr_region_t _scan_regions[] = {
	{WR_SOUND_RAM_BASE, WR_SOUND_RAM_SIZE},
	{VDP1_VRAM(0), VDP1_VRAM_SIZE},
	{VDP2_VRAM(0), VDP2_VRAM_SIZE},
	{LWRAM(0) | CPU_CACHE_THROUGH, LWRAM_SIZE},
};

#define SCAN_REGION_COUNT	(sizeof(_scan_regions) / sizeof(_scan_regions[0]))

static void
_screen_flush(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static uint32_t
_sum_fold(uint32_t sum, uint32_t word)
{
	return ((sum << SUM_ROTATE) | (sum >> (32 - SUM_ROTATE))) ^ word;
}

static void
_vbr_table_build(void)
{
	const uint32_t *current;

	__asm__ volatile ("stc vbr, %0" : "=r" (current));

	for (uint32_t v = 0; v < VBR_VECTORS; v++) {
		wr_vbr_table[v] = current[v];
	}

	wr_vbr_table[VEC_GENERAL_ILLEGAL] = (uint32_t)wr_vec4;
	wr_vbr_table[VEC_SLOT_ILLEGAL] = (uint32_t)wr_vec6;
	wr_vbr_table[VEC_CPU_ADDRESS_ERROR] = (uint32_t)wr_vec9;
	wr_vbr_table[VEC_DMA_ADDRESS_ERROR] = (uint32_t)wr_vec10;
	wr_vbr_table[VEC_TRAPA] = (uint32_t)wr_vec32;
}

// The readback's first longword, through the cache-through partition, and the first write's address.
static uint32_t
_readback(const wr_case_t *c)
{
	switch (c->where) {
	case WR_WRAM:
		return (uint32_t)_wram_line | CPU_CACHE_THROUGH;
	case WR_SOUND_RAM:
	case WR_S9:
	case WR_S9A:
		return WR_SOUND - WR_LONG_BYTES;
	case WR_TRAPA:
	default:
		return (uint32_t)_wram_line | CPU_CACHE_THROUGH;
	}
}

static uint32_t
_target(const wr_case_t *c, uint32_t readback)
{
	switch (c->where) {
	case WR_S9:
		return WR_S9_ADDRESS;
	case WR_S9A:
		return WR_S9_ALIGNED;
	case WR_W9A:
		return ((readback + WR_LONG_BYTES + c->offset) & WR_PART_MASK) | WR_PART_101;
	default:
		return readback + WR_LONG_BYTES + c->offset;
	}
}

// Where a longword written at byte `at` of the three longwords lands (0.1.0 on the console, #364): in high work RAM,
// at the longword with A1-A0 dropped (#233); in sound RAM, on the B-bus, as two words from the address with A0
// dropped, so with A1 set the lower word is the next longword's first.
static void
_land(uint8_t *bytes, wr_where_t where, uint32_t at, uint32_t value)
{
	uint32_t base = at & ~(WR_LONG_BYTES - 1);

	if ((where == WR_SOUND_RAM) && ((at & WR_WORD_BYTES) != 0)) {
		base = at & ~(WR_WORD_BYTES - 1);
	}

	for (uint32_t k = 0; k < WR_LONG_BYTES; k++) {
		bytes[base + k] = (uint8_t)(value >> (8 * (WR_LONG_BYTES - 1 - k)));
	}
}

// What each case is, from cases.sx: where its first access is, and what follows it before the ADDs.
typedef struct {
	void (*entry)(void);
	void (*at)(void);	// the first access, the one that errs
	bool slot;		// in a BRA's delay slot
	bool read;		// a read (nothing lands)
	bool second;		// a second write SECOND_OFFSET bytes on, which errs too
	bool aligned;		// an aligned write to the next longword, which doesn't
} wr_kind_t;

static const wr_kind_t _kinds[] = {
	{case_lw, case_lw_at, false, false, false, false},
	{case_lw_slot, case_lw_slot_at, true, false, false, false},
	{case_lw_second, case_lw_second_at, false, false, true, false},
	{case_lw_slot_second, case_lw_slot_second_at, true, false, true, false},
	{case_lw_second_h1, case_lw_second_h1_at, false, false, true, false},
	{case_lw_slot_second_h0, case_lw_slot_second_h0_at, true, false, true, false},
	{case_lr_slot, case_lr_slot_at, true, true, false, false},
	{case_lw_then_aligned, case_lw_then_aligned_at, false, false, false, true},
};

static const wr_kind_t *
_kind(const wr_case_t *c)
{
	for (uint32_t k = 0; k < (sizeof(_kinds) / sizeof(_kinds[0])); k++) {
		if (_kinds[k].entry == c->entry) {
			return &_kinds[k];
		}
	}

	return NULL;
}

// What the console gives for a JUDGE_RULE row (0.1.0's and 0.2.0's photos, #364): the bytes by _land, none through
// the 101 partition, and the ADDs by the late address error (#162): LATE_ACCESS after the access, LATE_NEXT_ON_BUS
// more with the access first in its fetch longword and in a delay slot or followed by an access; a second write or
// an aligned one right after it is one of those that complete. An aligned write takes no exception and every ADD
// runs.
static void
_expected(const wr_case_t *c, uint32_t *mem, uint32_t *vector, uint32_t *count)
{
	const uint32_t pattern[WR_LONGS] = {WR_PATTERN_0, WR_PATTERN_1, WR_PATTERN_2};
	const wr_kind_t * const kind = _kind(c);
	const uint32_t at = WR_LONG_BYTES + c->offset;
	const bool part_101 = (c->where == WR_S9) || (c->where == WR_S9A) || (c->where == WR_W9A);
	uint8_t bytes[WR_LONGS * WR_LONG_BYTES];

	for (uint32_t i = 0; i < sizeof(bytes); i++) {
		bytes[i] = (uint8_t)(pattern[i / WR_LONG_BYTES] >> (8 * (WR_LONG_BYTES - 1 - (i % WR_LONG_BYTES))));
	}

	// Through the 101 partition the writes reach no memory (row 13 against row 12, rows 15-17 and the scan).
	if (!part_101 && !kind->read) {
		_land(bytes, c->where, at, WR_VALUE);
		if (kind->second) {
			_land(bytes, c->where, at + WR_SECOND_OFFSET, WR_SECOND);
		}
		if (kind->aligned) {
			_land(bytes, c->where, (at & ~(WR_LONG_BYTES - 1)) + WR_SECOND_OFFSET, WR_SECOND);
		}
	}

	for (uint32_t w = 0; w < WR_LONGS; w++) {
		mem[w] = 0;
		for (uint32_t k = 0; k < WR_LONG_BYTES; k++) {
			mem[w] = (mem[w] << 8) | bytes[(w * WR_LONG_BYTES) + k];
		}
	}

	if ((c->offset & (WR_LONG_BYTES - 1)) == 0) {
		*vector = VEC_NONE;
		*count = NONE_ADDS;
		return;
	}

	const bool first_half = ((uint32_t)kind->at & FETCH_HALF) == 0;
	const bool next = kind->second || kind->aligned;
	uint32_t late = LATE_ACCESS;

	if (first_half && (kind->slot || next)) {
		late += LATE_NEXT_ON_BUS;
	}

	*vector = VEC_CPU_ADDRESS_ERROR;
	*count = late - (next ? 1UL : 0UL);
}

static uint32_t _scan_seen[WR_SCAN_KEEP];
static uint32_t _scan_seen_count;

static bool
_scan_was_seen(uint32_t at)
{
	for (uint32_t k = 0; k < _scan_seen_count; k++) {
		if (_scan_seen[k] == at) {
			return true;
		}
	}

	return false;
}

// How many times WR_VALUE's two halves sit in a row in the scan's regions, word by word. Before the rows (keep) the
// first WR_SCAN_KEEP addresses are kept; after them, first is the first address not kept then.
static uint32_t
_scan(bool keep, uint32_t *first)
{
	uint32_t count = 0;

	*first = WR_SCAN_NONE;
	if (keep) {
		_scan_seen_count = 0;
	}
	for (uint32_t r = 0; r < SCAN_REGION_COUNT; r++) {
		const volatile uint16_t * const w = (const volatile uint16_t *)_scan_regions[r].base;
		const uint32_t words = _scan_regions[r].size / WR_WORD_BYTES;

		for (uint32_t i = 0; (i + 1) < words; i++) {
			if ((w[i] == WR_SCAN_HIGH) && (w[i + 1] == WR_SCAN_LOW)) {
				const uint32_t at = _scan_regions[r].base + (i * WR_WORD_BYTES);

				if (keep && (_scan_seen_count < WR_SCAN_KEEP)) {
					_scan_seen[_scan_seen_count++] = at;
				} else if (!keep && (*first == WR_SCAN_NONE) && !_scan_was_seen(at)) {
					*first = at;
				}
				count++;
			}
		}
	}

	return count;
}

static char
_judge(const wr_case_t *c, const wr_result_t *r)
{
	uint32_t landed[WR_LONGS];
	uint32_t vector;
	uint32_t count;
	bool ok = true;

	switch (c->judge) {
	case JUDGE_TRAPA:
		ok = (r->vector == VEC_TRAPA_EXPECTED);
		break;
	case JUDGE_RULE:
		_expected(c, landed, &vector, &count);
		ok = (r->vector == vector) && (r->count == count);
		for (uint32_t i = 0; i < WR_LONGS; i++) {
			ok = ok && (r->mem[i] == landed[i]);
		}
		break;
	case JUDGE_OPEN:
	default:
		return '?';
	}

	return ok ? ' ' : '*';
}

// ---------- 0.4.0 ----------

// The places 0.4.0 adds. Offsets and addresses are through the cache-through partition unless said.
#define WR_VDP1_AT		0x25C7FF00UL	// the end of VDP1 VRAM; VDP1 draws nothing here
#define WR_VDP2_AT		0x25E5FF00UL	// the end of bank B0, which no screen reads
#define WR_LWRAM_AT		0x202D0000UL	// low work RAM, which the program doesn't use
#define WR_PART_CACHED		0x00000000UL
#define WR_PART_100		0x80000000UL
#define WR_PART_CT		0x20000000UL
#define PAGE_FIELDS		480
#define PAGES			5

typedef struct {
	const char *label;
	void (*entry)(void);
	void (*at)(void);
	uint32_t readback;		// the three longwords' address; 0 the program's own line
	uint32_t offset;		// from the middle longword
	bool cached;			// the access through the cacheable partition
	bool module;			// the first access a byte of WR_ONCHIP_SAR0
} wr_extra_t;

typedef struct {
	uint32_t vector;
	uint32_t pc;
	uint32_t count;
	uint32_t r3;
	uint32_t mem[WR_LONGS];
} wr_seen_t;

#define LATE_ROW(label, n, module)	{label, n, n##_at, 0, 1, false, module}
static const wr_extra_t _late[] = {
	LATE_ROW("RD h0", case_rd0, false), LATE_ROW("RD h1", case_rd1, false),
	LATE_ROW("PC h0", case_pc0, false), LATE_ROW("PC h1", case_pc1, false),
	LATE_ROW("BRA h0", case_br0, false), LATE_ROW("BRA h1", case_br1, false),
	LATE_ROW("WW h0", case_wn0, false), LATE_ROW("WW h1", case_wn1, false),
	LATE_ROW("MOD h0", case_mw0, true), LATE_ROW("MOD h1", case_mw1, true),
	LATE_ROW("SLT h0", case_sl0, false), LATE_ROW("SLT h1", case_sl1, false),
};

#define WRITE_ROWS(name, at, cached) \
	{name " L+1", case_lw, NULL, at, 1, cached, false}, {name " L+2", case_lw, NULL, at, 2, cached, false}, \
	{name " L+3", case_lw, NULL, at, 3, cached, false}, {name " W+1", case_ww, NULL, at, 1, cached, false}
static const wr_extra_t _writes[] = {
	WRITE_ROWS("V1", WR_VDP1_AT, false),
	WRITE_ROWS("V2", WR_VDP2_AT, false),
	WRITE_ROWS("SNc", WR_SOUND - WR_LONG_BYTES, true),
};

#define READ_ROWS(name, at) \
	{name " L+1", case_rl, NULL, at, 1, false, false}, {name " L+2", case_rl, NULL, at, 2, false, false}, \
	{name " L+3", case_rl, NULL, at, 3, false, false}, {name " W+1", case_rw, NULL, at, 1, false, false}
static const wr_extra_t _misreads[] = {
	READ_ROWS("SND", WR_SOUND - WR_LONG_BYTES),
	READ_ROWS("VD1", WR_VDP1_AT),
	READ_ROWS("VD2", WR_VDP2_AT),
};

#define COUNT_OF(a)		(sizeof(a) / sizeof((a)[0]))

static wr_seen_t _late_seen[COUNT_OF(_late)];
static wr_seen_t _write_seen[COUNT_OF(_writes)];
static wr_seen_t _misread_seen[COUNT_OF(_misreads)];

// Fills the three longwords, makes the case's accesses from address, keeps what the handler recorded and puts the
// longwords back.
static void
_probe(void (*entry)(void), uint32_t address, uint32_t readback, wr_seen_t *seen)
{
	volatile uint32_t * const mem = (volatile uint32_t *)readback;
	const uint32_t pattern[WR_LONGS] = {WR_PATTERN_0, WR_PATTERN_1, WR_PATTERN_2};
	uint32_t kept[WR_LONGS];

	for (uint32_t w = 0; w < WR_LONGS; w++) {
		kept[w] = mem[w];
		mem[w] = pattern[w];
	}
	for (uint32_t w = 0; w < REC_WORDS; w++) {
		wr_rec[w] = 0;
	}

	wr_args[ARG_ADDRESS] = address;
	wr_args[ARG_VALUE] = WR_VALUE;
	wr_args[ARG_SECOND] = WR_SECOND;
	wr_args[ARG_READBACK] = readback;
	cpu_cache_purge();

	wr_run(entry);

	seen->vector = wr_rec[REC_VECTOR];
	seen->pc = wr_rec[REC_PC];
	seen->count = wr_rec[REC_COUNT];
	seen->r3 = wr_rec[REC_R3];
	for (uint32_t w = 0; w < WR_LONGS; w++) {
		seen->mem[w] = wr_rec[REC_MEM + w];
		mem[w] = kept[w];
	}
	cpu_cache_purge();
}

static void
_run_extra(const wr_extra_t *rows, uint32_t count, wr_seen_t *seen)
{
	for (uint32_t i = 0; i < count; i++) {
		const wr_extra_t * const c = &rows[i];
		const uint32_t readback = (c->readback != 0) ? c->readback : ((uint32_t)_wram_line | CPU_CACHE_THROUGH);
		uint32_t address = readback + WR_LONG_BYTES + c->offset;

		if (c->cached) {
			address &= WR_PART_MASK;
		}
		if (c->module) {
			address = WR_ONCHIP_SAR0;
		}
		_probe(c->entry, address, readback, &seen[i]);
		(void)printf("wr4 %s vec=%08lX pc=%08lX r6=%lu r3=%08lX mem=%08lX,%08lX,%08lX\n", c->label,
		    (unsigned long)seen[i].vector, (unsigned long)seen[i].pc, (unsigned long)seen[i].count,
		    (unsigned long)seen[i].r3, (unsigned long)seen[i].mem[0], (unsigned long)seen[i].mem[1],
		    (unsigned long)seen[i].mem[2]);
	}
}

// ---------- The reserved partitions (cheviman/saturn-chevoz#222) ----------

#define TARGETS			3
#define SIZES			3
#define PARTS			3	// 100, 101, and the cache-through control
#define TIME_ROUNDS		64	// 16 accesses a round
#define WR_100_VALUE		0x5C3A96E1UL
// The longword writes: through 100 at each target, then one through the cache-through partition at the first. The
// program keeps copies of the value of its own (the registers it saves), so the last row is what "new" reads with a
// write that goes where it should.
#define PART_WRITES		(TARGETS + 1)

static const uint32_t _parts[PARTS] = {WR_PART_100, WR_PART_101, WR_PART_CT};
static const char * const _target_names[TARGETS] = {"HW ", "LW ", "SND"};
static const char * const _size_names[SIZES] = {"L", "W", "B"};
static void (* const _size_cases[SIZES])(void) = {case_rl, case_rw, case_rb};

static wr_seen_t _part_reads[TARGETS][SIZES][PARTS];
static wr_seen_t _part_writes[PART_WRITES];
static uint32_t _part_hits[PART_WRITES];
static uint32_t _part_hit_at[PART_WRITES];
static uint32_t _part_ticks[2][PARTS];	// reads and writes

static uint32_t
_target_readback(uint32_t t)
{
	switch (t) {
	case 0:
		return (uint32_t)_wram_line | CPU_CACHE_THROUGH;
	case 1:
		return WR_LWRAM_AT;
	default:
		return WR_SOUND - WR_LONG_BYTES;
	}
}

static uint32_t
_part_address(uint32_t readback, uint32_t part)
{
	return ((readback + WR_LONG_BYTES) & WR_PART_MASK) | part;
}

static uint32_t
_ticks_of(bool write, uint32_t address)
{
	const uint32_t scu_mask = scu_ic_mask_get();
	cpu_perf_t perf;

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_frt_count_set(0);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	if (write) {
		wr_writes(TIME_ROUNDS, (volatile void *)address, WR_PATTERN_1);
	} else {
		wr_reads(TIME_ROUNDS, (const volatile void *)address);
	}
	cpu_perf_stop(&perf);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
}

// How many longwords of high work RAM, from the program's load address on (the stack below it holds registers),
// have the value.
static uint32_t
_count_copies(uint32_t value, uint32_t *first)
{
	uint32_t hits = 0;

	for (uint32_t a = (HWRAM(0x4000) | CPU_CACHE_THROUGH); a < ((HWRAM(0) | CPU_CACHE_THROUGH) + HWRAM_SIZE);
	     a += WR_LONG_BYTES) {
		if (*(volatile uint32_t *)a == value) {
			if (hits == 0) {
				*first = a;
			}
			hits++;
		}
	}

	return hits;
}

static void
_run_parts(void)
{
	bool clean = true;

	for (uint32_t t = 0; t < TARGETS; t++) {
		for (uint32_t z = 0; z < SIZES; z++) {
			for (uint32_t p = 0; p < PARTS; p++) {
				const uint32_t readback = _target_readback(t);
				wr_seen_t * const seen = &_part_reads[t][z][p];

				_probe(_size_cases[z], _part_address(readback, _parts[p]), readback, seen);
				clean = clean && (seen->vector == VEC_NONE);
				(void)printf("wr4 part read %s %s %08lX vec=%08lX r3=%08lX\n", _target_names[t], _size_names[z],
				    (unsigned long)_parts[p], (unsigned long)seen->vector, (unsigned long)seen->r3);
			}
		}
	}

	// A longword write through 100, then where its value is now: the readback, and all of high work RAM outside the
	// words that hold the value as the row's argument and record.
	for (uint32_t t = 0; t < PART_WRITES; t++) {
		const uint32_t readback = _target_readback(t % TARGETS);
		volatile uint32_t * const mem = (volatile uint32_t *)readback;
		const uint32_t kept = mem[1];
		wr_seen_t * const seen = &_part_writes[t];

		mem[1] = WR_PATTERN_1;
		for (uint32_t w = 0; w < REC_WORDS; w++) {
			wr_rec[w] = 0;
		}
		wr_args[ARG_ADDRESS] = _part_address(readback, (t < TARGETS) ? WR_PART_100 : WR_PART_CT);
		wr_args[ARG_VALUE] = WR_100_VALUE;
		wr_args[ARG_SECOND] = WR_SECOND;
		wr_args[ARG_READBACK] = readback;
		cpu_cache_purge();
		uint32_t first = 0;
		const uint32_t before = _count_copies(WR_100_VALUE, &first);

		wr_run(case_lw);
		cpu_cache_purge();

		seen->vector = wr_rec[REC_VECTOR];
		seen->mem[1] = mem[1];
		_part_hit_at[t] = 0;
		_part_hits[t] = _count_copies(WR_100_VALUE, &_part_hit_at[t]) - before;
		mem[1] = kept;
		(void)printf("wr4 part write %lu vec=%08lX mem=%08lX hits=%lu at=%08lX\n", (unsigned long)t,
		    (unsigned long)seen->vector, (unsigned long)seen->mem[1], (unsigned long)_part_hits[t],
		    (unsigned long)_part_hit_at[t]);
	}

	// The time, only when no access took an exception: these run without the harness.
	if (clean && (_part_writes[0].vector == VEC_NONE)) {
		const uint32_t line = (uint32_t)_wram_line | CPU_CACHE_THROUGH;

		for (uint32_t p = 0; p < PARTS; p++) {
			_part_ticks[0][p] = _ticks_of(false, _part_address(line, _parts[p]));
			_part_ticks[1][p] = _ticks_of(true, _part_address(line, _parts[p]));
			(void)printf("wr4 part ticks %08lX reads %lu writes %lu\n", (unsigned long)_parts[p],
			    (unsigned long)_part_ticks[0][p], (unsigned long)_part_ticks[1][p]);
		}
	}
}

static void
_page_head(uint32_t page, const char *title, const char *columns)
{
	dbgio_puts("\x1b[2J");
	dbgio_printf("\x1b[%u;%uHWRITE ERROR V4.0 %lu/%u %s", TITLE_ROW, LEFT_COL, (unsigned long)page, PAGES, title);
	dbgio_printf("\x1b[%u;%uH%s", HEADER_ROW, LEFT_COL, columns);
}

static void
_vector_print(uint32_t vector)
{
	if (vector == VEC_NONE) {
		dbgio_puts("--");
	} else {
		dbgio_printf("%02lX", (unsigned long)(vector & 0xFFUL));
	}
}

// PC: what was stacked, from the faulting access.
static void
_page_late(void)
{
	_page_head(2, "LATE ERROR", "ROW     VV R6 PC-AT  MEM+0");
	for (uint32_t i = 0; i < COUNT_OF(_late); i++) {
		const wr_seen_t * const s = &_late_seen[i];
		const long past = (s->vector == VEC_NONE) ? 0 : (long)(s->pc - (uint32_t)_late[i].at);

		dbgio_printf("\x1b[%u;%uH%-7s ", (unsigned int)(FIRST_ROW + i), LEFT_COL, _late[i].label);
		_vector_print(s->vector);
		dbgio_printf(" %02lX %4ld   %08lX", (unsigned long)s->count, past, (unsigned long)s->mem[1]);
		// The label's half of the fetch longword, checked against where the linker put the access.
		if ((((uint32_t)_late[i].at >> 1) & 1UL) != (uint32_t)(_late[i].label[strlen(_late[i].label) - 1] - '0')) {
			dbgio_puts(" LAYOUT!");
		}
	}
}

static void
_page_writes(void)
{
	_page_head(3, "MISALIGNED WRITES", "ROW     VV R6 -4       +0       +4");
	for (uint32_t i = 0; i < COUNT_OF(_writes); i++) {
		const wr_seen_t * const s = &_write_seen[i];

		dbgio_printf("\x1b[%u;%uH%-7s ", (unsigned int)(FIRST_ROW + i), LEFT_COL, _writes[i].label);
		_vector_print(s->vector);
		dbgio_printf(" %02lX %08lX %08lX %08lX", (unsigned long)s->count, (unsigned long)s->mem[0],
		    (unsigned long)s->mem[1], (unsigned long)s->mem[2]);
	}
	dbgio_printf("\x1b[%u;%uHbefore: 80818283 84858687 88898A8B", (unsigned int)(FIRST_ROW + 13), LEFT_COL);
	dbgio_printf("\x1b[%u;%uHlong C1C2C3C4, word C3C4", (unsigned int)(FIRST_ROW + 14), LEFT_COL);
}

static void
_page_misreads(void)
{
	_page_head(4, "MISALIGNED READS", "ROW     VV R6 R3");
	for (uint32_t i = 0; i < COUNT_OF(_misreads); i++) {
		const wr_seen_t * const s = &_misread_seen[i];

		dbgio_printf("\x1b[%u;%uH%-7s ", (unsigned int)(FIRST_ROW + i), LEFT_COL, _misreads[i].label);
		_vector_print(s->vector);
		dbgio_printf(" %02lX %08lX", (unsigned long)s->count, (unsigned long)s->r3);
	}
	dbgio_printf("\x1b[%u;%uHmemory: 80818283 84858687 88898A8B", (unsigned int)(FIRST_ROW + 13), LEFT_COL);
	dbgio_printf("\x1b[%u;%uHread at +0: 84858687. D1D2D3D4: not loaded", (unsigned int)(FIRST_ROW + 14), LEFT_COL);
}

static void
_page_parts(void)
{
	_page_head(5, "PARTITIONS", "READ     100      101      20 (ctl)");
	uint32_t row = FIRST_ROW;

	for (uint32_t t = 0; t < TARGETS; t++) {
		for (uint32_t z = 0; z < SIZES; z++) {
			dbgio_printf("\x1b[%u;%uH%s %s ", (unsigned int)row++, LEFT_COL, _target_names[t], _size_names[z]);
			for (uint32_t p = 0; p < PARTS; p++) {
				const wr_seen_t * const s = &_part_reads[t][z][p];

				if (s->vector == VEC_NONE) {
					dbgio_printf(" %08lX", (unsigned long)s->r3);
				} else {
					dbgio_printf(" VEC %02lX  ", (unsigned long)(s->vector & 0xFFUL));
				}
			}
		}
	}

	dbgio_printf("\x1b[%u;%uHWRITE 100 vec  at tgt   new in HWRAM", (unsigned int)row++, LEFT_COL);
	for (uint32_t t = 0; t < PART_WRITES; t++) {
		dbgio_printf("\x1b[%u;%uH%s       ", (unsigned int)row++, LEFT_COL, (t < TARGETS) ? _target_names[t] : "20c");
		_vector_print(_part_writes[t].vector);
		dbgio_printf("  %08lX %lu %08lX", (unsigned long)_part_writes[t].mem[1], (unsigned long)_part_hits[t],
		    (unsigned long)(_part_hits[t] ? _part_hit_at[t] : 0));
	}
	dbgio_printf("\x1b[%u;%uHwrote 5C3A96E1 over 84858687", (unsigned int)row++, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHFRT, 1024 of   100    101     20", (unsigned int)row++, LEFT_COL);
	for (uint32_t w = 0; w < 2; w++) {
		dbgio_printf("\x1b[%u;%uH%-13s %5lu  %5lu  %5lu", (unsigned int)row++, LEFT_COL, w ? "writes" : "reads",
		    (unsigned long)_part_ticks[w][0], (unsigned long)_part_ticks[w][1], (unsigned long)_part_ticks[w][2]);
	}
}

static void
_row_print(uint32_t i)
{
	const wr_case_t * const c = &_cases[i];
	const wr_result_t * const r = &_results[i];

	dbgio_printf("\x1b[%u;%uH%02u%c", (unsigned int)(FIRST_ROW + i), LEFT_COL, (unsigned int)c->id, r->mark);
	if (r->vector == VEC_NONE) {
		dbgio_puts("--");
	} else {
		dbgio_printf("%02lX", (unsigned long)(r->vector & 0xFFUL));
	}
	dbgio_printf(" %02lX %-7s %08lX %08lX %08lX", (unsigned long)(r->count & 0xFFUL), c->label,
	    (unsigned long)r->mem[0], (unsigned long)r->mem[1], (unsigned long)r->mem[2]);

	(void)printf("wr %02u %s vec=%08lX pc=%08lX entry=%08lX sr=%03lX sp=%02lX r6=%lu mem=%08lX,%08lX,%08lX mark=%c\n",
	    (unsigned int)c->id, c->label, (unsigned long)r->vector, (unsigned long)r->pc, (unsigned long)c->entry,
	    (unsigned long)(r->sr & 0x3FFUL), (unsigned long)(r->sp_drop & 0xFFUL), (unsigned long)r->count,
	    (unsigned long)r->mem[0], (unsigned long)r->mem[1], (unsigned long)r->mem[2], r->mark);
}

static void
_run(uint32_t i)
{
	const wr_case_t * const c = &_cases[i];
	wr_result_t * const r = &_results[i];
	const uint32_t readback = _readback(c);
	volatile uint32_t * const mem = (volatile uint32_t *)readback;
	const uint32_t pattern[WR_LONGS] = {WR_PATTERN_0, WR_PATTERN_1, WR_PATTERN_2};
	uint32_t kept[WR_LONGS];

	for (uint32_t w = 0; w < WR_LONGS; w++) {
		kept[w] = mem[w];
		mem[w] = pattern[w];
	}
	for (uint32_t w = 0; w < REC_WORDS; w++) {
		wr_rec[w] = 0;
	}

	wr_args[ARG_ADDRESS] = _target(c, readback);
	wr_args[ARG_VALUE] = WR_VALUE;
	wr_args[ARG_SECOND] = WR_SECOND;
	wr_args[ARG_READBACK] = readback;

	wr_run(c->entry);

	if (c->when == WR_LATE) {
		vdp2_tvmd_vblank_in_next_wait(WR_LATE_FRAMES);
		for (uint32_t w = 0; w < WR_LONGS; w++) {
			wr_rec[REC_MEM + w] = mem[w];
		}
	}

	r->vector = wr_rec[REC_VECTOR];
	r->pc = wr_rec[REC_PC];
	r->sr = wr_rec[REC_SR];
	r->sp_drop = wr_rec[REC_SP_DROP];
	r->count = wr_rec[REC_COUNT];
	for (uint32_t w = 0; w < WR_LONGS; w++) {
		r->mem[w] = wr_rec[REC_MEM + w];
		mem[w] = kept[w];
	}

	// Nothing here goes through the cache, but a write the console made somewhere else would: drop it.
	cpu_cache_purge();

	r->mark = _judge(c, r);
}

void
main(void)
{
	uint32_t ok = 0;
	uint32_t bad = 0;
	uint32_t open = 0;
	uint32_t sum = 0;
	uint32_t scan_first;
	uint32_t scan_before;
	uint32_t scan_after;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf("\x1b[%u;%uH" TITLE, TITLE_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV R6 ROW     -4       +0       +4", HEADER_ROW, LEFT_COL);
	_screen_flush();

	_vbr_table_build();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();
	wr_after = (uint32_t)&_after_long | CPU_CACHE_THROUGH;

	// Before any row writes: what the scan finds that no row put there.
	scan_before = _scan(true, &scan_first);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		// A console that hangs shows the row it hung on.
		dbgio_printf("\x1b[%u;%uH%02u>", (unsigned int)(FIRST_ROW + i), LEFT_COL, (unsigned int)_cases[i].id);
		_screen_flush();

		_run(i);

		const char mark = _results[i].mark;

		if (mark == '*') {
			bad++;
		} else if (mark == '?') {
			open++;
		} else {
			ok++;
		}

		_row_print(i);
		_screen_flush();
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const wr_result_t * const r = &_results[i];

		sum = _sum_fold(sum, r->vector);
		sum = _sum_fold(sum, r->count);
		for (uint32_t w = 0; w < WR_LONGS; w++) {
			sum = _sum_fold(sum, r->mem[w]);
		}
	}

	scan_after = _scan(false, &scan_first);

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu OPEN %02lu  DONE", SUMMARY_ROW, LEFT_COL, (unsigned long)ok,
	    (unsigned long)bad, (unsigned long)open);
	dbgio_printf("\x1b[%u;%uHSUM %08lX SCAN %02lX %02lX %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum,
	    (unsigned long)(scan_before & 0xFFUL), (unsigned long)(scan_after & 0xFFUL), (unsigned long)scan_first);
	(void)printf("wr done ok=%lu bad=%lu open=%lu sum=%08lX scan before=%lu after=%lu first=%08lX\n",
	    (unsigned long)ok, (unsigned long)bad, (unsigned long)open, (unsigned long)sum, (unsigned long)scan_before,
	    (unsigned long)scan_after, (unsigned long)scan_first);

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (bad == 0) ? COLOR_PASS : COLOR_FAIL);
	_screen_flush();

	// 0.4.0's rows run after page 1 is up, so a console that hangs in one still shows it.
	_run_extra(_late, COUNT_OF(_late), _late_seen);
	_run_extra(_writes, COUNT_OF(_writes), _write_seen);
	_run_extra(_misreads, COUNT_OF(_misreads), _misread_seen);
	_run_parts();
	(void)printf("wr4 done\n");

	for (;;) {
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page_late();
		_screen_flush();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page_writes();
		_screen_flush();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page_misreads();
		_screen_flush();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page_parts();
		_screen_flush();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);

		// Page 1 again.
		dbgio_puts("\x1b[2J");
		dbgio_printf("\x1b[%u;%uH" TITLE, TITLE_ROW, LEFT_COL);
		dbgio_printf("\x1b[%u;%uHNN VV R6 ROW     -4       +0       +4", HEADER_ROW, LEFT_COL);
		for (uint32_t i = 0; i < CASE_COUNT; i++) {
			_row_print(i);
		}
		dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu OPEN %02lu  DONE", SUMMARY_ROW, LEFT_COL,
		    (unsigned long)ok, (unsigned long)bad, (unsigned long)open);
		dbgio_printf("\x1b[%u;%uHSUM %08lX SCAN %02lX %02lX %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum,
		    (unsigned long)(scan_before & 0xFFUL), (unsigned long)(scan_after & 0xFFUL), (unsigned long)scan_first);
		_screen_flush();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
