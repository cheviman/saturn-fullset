/**
 *    Name:         main.c
 *    Description:  The SH-2 write error probe (#364): where a longword write that takes a CPU address error lands, in
 *                  high work RAM and in sound RAM, how many instructions complete after it when it is in a delay
 *                  slot, and whether a second write right after it goes out, as slCloseEvent's two link writes in
 *                  spec/sgl/event.md's s9. One row per case on the screen, for a photo of the console against the
 *                  native emulator's frame, and the same over the SCI.
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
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
 */

#include <janus.h>

#include <stdio.h>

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

// s9's write (event.md, slCloseEvent): 0xa5a5a5a9, A31-A29 = 101. On the native it lands in sound RAM at 0x5A5A8,
// its low 27 bits 0x05A5A5A9 being sound RAM's region (SCU User's Manual, figure 1.5, "Sound Region", 0x05A00000)
// with the two low bits dropped (#233). The sound RAM rows aim at the same longword through the cache-through
// partition. //? Where the 101 partition goes on the console is row 13's question: its
// readback reads sound RAM where the native puts the write.
#define WR_S9_ADDRESS		0xA5A5A5A9UL
#define WR_SOUND_RAM_BASE	0x25A00000UL	// figure 1.5's 0x05A00000, cache-through (libjanus's SOUND_RAM)
#define WR_SOUND_OFFSET		0x0005A5A8UL
#define WR_SOUND		(WR_SOUND_RAM_BASE + WR_SOUND_OFFSET)

// The screen: 352 x 224 (HORZ_NORMAL_B), 44 columns of 8 pixels and 28 rows, sh2_exceptions' layout. One row per
// case: "NN*VV R6 LABEL   -4       +0       +4": its number, the mark, the vector (-- none), R6 and the three
// longwords, the first write's at +0.
#define LEFT_COL		1
#define TITLE_ROW		1
#define HEADER_ROW		2
#define FIRST_ROW		3
#define LEGEND_ROW		18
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
#define TITLE			"SH7604 WRITE ERROR #364 V1.0 CONTROL"
#else
#define VEC_TRAPA_EXPECTED	VEC_TRAPA
#define TITLE			"SH7604 WRITE ERROR #364 V1.0"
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
#define REC_WORDS		(REC_MEM + WR_LONGS)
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

uint32_t wr_vbr_table[VBR_VECTORS] __aligned(1024) __used;

// High work RAM's three longwords: the program's own, reached through the cache-through partition.
static uint32_t _wram_line[WR_LONGS] __aligned(16);

typedef enum {
	WR_TRAPA,		// no write
	WR_WRAM,		// high work RAM, cache-through
	WR_SOUND_RAM,		// sound RAM, cache-through
	WR_S9			// s9's own address
} wr_where_t;

typedef enum {
	JUDGE_TRAPA,		// the vector only
	JUDGE_LATE,		// vector 09, R6 = LATE_ACCESS, the value aligned down
	JUDGE_NONE,		// no exception, R6 = NONE_ADDS, the value where it was written
	JUDGE_OPEN		// shown, not judged
} wr_judge_t;

typedef struct {
	uint8_t id;
	const char *label;
	void (*entry)(void);
	wr_where_t where;
	uint32_t offset;	// the first write's distance from the readback's middle longword
	wr_judge_t judge;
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
	{1, "TRAPA", case_trapa, WR_TRAPA, 0, JUDGE_TRAPA},
	{2, "W+1 LW", case_lw, WR_WRAM, 1, JUDGE_LATE},
	{3, "S+0 LW", case_lw, WR_SOUND_RAM, 0, JUDGE_NONE},
	{4, "S+1 LW", case_lw, WR_SOUND_RAM, 1, JUDGE_OPEN},
	{5, "S+2 LW", case_lw, WR_SOUND_RAM, 2, JUDGE_OPEN},
	{6, "S+3 LW", case_lw, WR_SOUND_RAM, 3, JUDGE_OPEN},
	{7, "W+1 SL", case_lw_slot, WR_WRAM, 1, JUDGE_OPEN},
	{8, "S+1 SL", case_lw_slot, WR_SOUND_RAM, 1, JUDGE_OPEN},
	{9, "W+1 2ND", case_lw_second, WR_WRAM, 1, JUDGE_OPEN},
	{10, "S+1 2ND", case_lw_second, WR_SOUND_RAM, 1, JUDGE_OPEN},
	{11, "W+1 SL2", case_lw_slot_second, WR_WRAM, 1, JUDGE_OPEN},
	{12, "S+1 SL2", case_lw_slot_second, WR_SOUND_RAM, 1, JUDGE_OPEN},
	{13, "S9 SL2", case_lw_slot_second, WR_S9, 1, JUDGE_OPEN},
};

#define CASE_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static wr_result_t _results[CASE_COUNT];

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
		return WR_SOUND - WR_LONG_BYTES;
	case WR_TRAPA:
	default:
		return (uint32_t)_wram_line | CPU_CACHE_THROUGH;
	}
}

static uint32_t
_target(const wr_case_t *c, uint32_t readback)
{
	if (c->where == WR_S9) {
		return WR_S9_ADDRESS;
	}

	return readback + WR_LONG_BYTES + c->offset;
}

static char
_judge(const wr_case_t *c, const wr_result_t *r)
{
	const uint32_t landed[WR_LONGS] = {WR_PATTERN_0, WR_VALUE, WR_PATTERN_2};
	bool ok = true;

	switch (c->judge) {
	case JUDGE_TRAPA:
		ok = (r->vector == VEC_TRAPA_EXPECTED);
		break;
	case JUDGE_LATE:
		ok = (r->vector == VEC_CPU_ADDRESS_ERROR) && (r->count == LATE_ACCESS);
		break;
	case JUDGE_NONE:
		ok = (r->vector == VEC_NONE) && (r->count == NONE_ADDS);
		break;
	case JUDGE_OPEN:
	default:
		return '?';
	}

	if (c->judge != JUDGE_TRAPA) {
		for (uint32_t i = 0; i < WR_LONGS; i++) {
			ok = ok && (r->mem[i] == landed[i]);
		}
	}

	return ok ? ' ' : '*';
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

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf("\x1b[%u;%uH" TITLE, TITLE_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV R6 ROW     -4       +0       +4", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHW WORK RAM-H CT, S SOUND RAM %05lX CT", LEGEND_ROW, LEFT_COL,
	    (unsigned long)WR_SOUND_OFFSET);
	dbgio_printf("\x1b[%u;%uHS9 AT %08lX, SL IN A BRA SLOT,", LEGEND_ROW + 1, LEFT_COL, (unsigned long)WR_S9_ADDRESS);
	dbgio_printf("\x1b[%u;%uH2ND THEN +4. FILL %08lX-%02lX", LEGEND_ROW + 2, LEFT_COL, (unsigned long)WR_PATTERN_0,
	    (unsigned long)(WR_PATTERN_2 & 0xFFUL));
	dbgio_printf("\x1b[%u;%uHWRITES %08lX, 2ND %08lX", LEGEND_ROW + 3, LEFT_COL, (unsigned long)WR_VALUE,
	    (unsigned long)WR_SECOND);
	_screen_flush();

	_vbr_table_build();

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

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu OPEN %02lu  DONE", SUMMARY_ROW, LEFT_COL, (unsigned long)ok,
	    (unsigned long)bad, (unsigned long)open);
	dbgio_printf("\x1b[%u;%uHSUM %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum);
	(void)printf("wr done ok=%lu bad=%lu open=%lu sum=%08lX\n", (unsigned long)ok, (unsigned long)bad,
	    (unsigned long)open, (unsigned long)sum);

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (bad == 0) ? COLOR_PASS : COLOR_FAIL);
	_screen_flush();

	for (;;) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
