/**
 *    Name:         main.c
 *    Description:  The interrupt hold test disc (#413): runs each case of cases.sx, which puts an interrupt's request
 *                  on the boundary after one instruction, and prints where the CPU took it: the vector, the stacked
 *                  PC as instructions past the boundary, and how many of the instructions after it ran. Each row is
 *                  judged against the SH7604 hardware manual and the back screen goes green when every row is as
 *                  expected, red when one is not.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:      04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What the manual says (4.6.2 and table 4.10, p. 75; 6.3.2 items 3 and 4, p. 121): no interrupt, the user break
 *    included, is accepted at the boundary right after LDC or LDC.L, STC or STC.L, LDS or LDS.L, STS or STS.L, nor
 *    between a delayed branch and its slot; the request is taken one instruction later. Each case's tail, _case_NN_t,
 *    is the boundary's far side: "+0" is the interrupt taken there, "+1" one instruction later. The controls (01, 02,
 *    28, 30) put the same request after an ordinary instruction, where it is taken at once; 34 and 35 put none that
 *    can be taken, and the tail runs out (R6 = 4).
 *
 *    Two kinds of request, the two the console can place to the instruction:
 *    - the user break of channel B on an instruction fetch (Janus keeps channel A for its stack guard, cpu/ubc.h),
 *      before the tail's first instruction (rows 01-26, 29-31) or after the instruction under test (27, 28);
 *    - the division unit's overflow request (a division by zero with OVFIE set), made while IMASK is 15, pending when
 *      LDC lowers the mask (32-35): the usual way a program opens the mask with a request waiting.
 *    Left out: the NMI and the IRL requests, which come from outside the CPU (the SMPC, the SCU) at a time the program
 *    cannot place to the instruction; emu/tests/sh2/irq_hold.cpp covers them on the native.
 *
 *    The SCU's interrupts are masked while the cases run, so no IRL request comes in between.
 */

#include <janus.h>

// The cases' SRs (cases.sx's, keep in step): IMASK 14 for the user break (an interrupt of level 15, 6.3.1 item 3,
// p. 120); for the division cases IMASK 15 while the request is made, 13 below its level, 14 at it.
#define SR_UBC			0x000000E0UL
#define SR_DIV_MASKED		0x000000F0UL
#define SR_DIV_OPEN		0x000000D0UL
#define SR_DIV_EQUAL		0x000000E0UL

// SP_DROP_STACKED: an interrupt stacks SR and PC, two longwords (5.4.3, p. 94).
#define SP_DROP_STACKED		8UL
#define VEC_USER_BREAK		12UL		// table 5.4 (p. 87)
#define VEC_DIVU		0x6EUL		// cases.sx's, VCRDIV's value here: Janus's CPU_INTC_INTERRUPT_DIVU_OVFI
#define VEC_NONE		0xFFFFFFFFUL	// what cases.sx's _irq_none records
#define VBR_VECTORS		256		// the vector table's size (table 4.3)
#define TAIL_ADDS		4UL		// cases.sx's TAIL_ADDS: R6 when no interrupt was taken
#define INSN_BYTES		2UL

// The division unit's level: IPRA bits 15-12 (table 5.5), 14, so that IMASK 13 accepts it and nothing on chip
// below it gets in. VCRDIV bits 6-0 hold its vector (10.2.5).
#define DIV_LEVEL		14U
#define IPRA_DIVU_SHIFT		12
#define IPRA_DIVU_MASK		(0xFU << IPRA_DIVU_SHIFT)
#define DVCR_OFF		0x0000UL

// Channel B of the user break controller (6.2, table 6.1): BBRB at a CPU cycle (CP 01, bits 7-6), an instruction
// fetch (ID 01, bits 5-4), a read (RW 01, bits 3-2), any size (6.2.5, p. 113); BAMRB 0, every address bit compared.
// BRCR (6.2.9, pp. 116-119): CMFCB bit 7 and CMFPB bit 6, channel B's flags; PCBB bit 2, the break after the
// instruction rather than before. UMD (bit 12) is Janus's, kept.
#define BBR_FETCH		0x0054U
#define BBR_OFF			0x0000U
#define BRCR_CMFCB		0x0080U
#define BRCR_CMFPB		0x0040U
#define BRCR_PCBB		0x0004U

// The screen: 352 x 224 in 8 x 8 characters, 44 columns. Two columns of 22: rows 3-20; the summary and the sum
// below; rows 25 and 28 stay empty for expected.json.
#define LEFT_COL		1
#define RIGHT_COL		23
#define TITLE_ROW		1
#define HEADER_ROW		2
#define FIRST_ROW		3
#define ROWS_PER_COLUMN		18
#define SUMMARY_ROW		22
#define SUM_ROW			23
#define LEGEND_ROW		24
#define SUM_ROTATE		5
#define DELTA_SHOWN		9		// a delta past +-9 instructions shows as "**"

#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The control build expects row 01, an ordinary NOP, to hold the break one instruction: its screen must come out
// red, and framecheck.py must fail it.
#ifndef SH2_IRQ_CONTROL
#define SH2_IRQ_CONTROL		0
#endif
#if SH2_IRQ_CONTROL
#define ROW01_DELTA		1
#define TITLE			"SH7604 IRQ HOLD #413 V0.1 CONTROL"
#else
#define ROW01_DELTA		0
#define TITLE			"SH7604 IRQ HOLD #413 V0.1"
#endif

#define CASE(nn)	extern void case_##nn(void); extern const uint16_t case_##nn##_i[]; \
			extern const uint16_t case_##nn##_t[]

CASE(01); CASE(02); CASE(03); CASE(04); CASE(05); CASE(06); CASE(07); CASE(08); CASE(09); CASE(10);
CASE(11); CASE(12); CASE(13); CASE(14); CASE(15); CASE(16); CASE(17); CASE(18); CASE(19); CASE(20);
CASE(21); CASE(22); CASE(23); CASE(24); CASE(25); CASE(26); CASE(27); CASE(28); CASE(29); CASE(30);
CASE(31); CASE(32); CASE(33); CASE(34); CASE(35);

extern void irq_run(void (*entry)(void), uint32_t sr);
extern void irq_vec_ubc(void);
extern void irq_vec_divu(void);
extern uint32_t irq_rec[];

#define REC_WORDS	5		// cases.sx's _irq_rec: vector, pc, sr, sp_drop, count

// The vector table the cases run with: a copy of the one in force, with cases.sx's handlers in the two vectors the
// cases take. Referenced from cases.sx only.
uint32_t irq_vbr_table[VBR_VECTORS] __aligned(1024) __used;

typedef enum {
	REQ_BREAK_BEFORE,	// the user break before the tail's first instruction
	REQ_BREAK_AFTER,	// the user break after the instruction under test (PCBB)
	REQ_DIV			// the division's overflow request, pending before LDC
} req_t;

typedef struct {
	uint8_t id;
	const char *name;	// 10 characters at most
	void (*entry)(void);
	const uint16_t *insn;	// the instruction under test
	const uint16_t *tail;	// the boundary's far side
	req_t req;
	uint32_t vector;	// expected
	int8_t delta;		// expected: instructions past the tail's first; -1 with VEC_NONE
	uint32_t count;		// expected R6
	uint32_t sr;		// expected stacked (or, with VEC_NONE, the SR at the tail's end)
} irq_case_t;

typedef struct {
	uint32_t vector;
	uint32_t pc;
	uint32_t sr;
	uint32_t sp_drop;
	uint32_t count;
	char mark;
} irq_result_t;

#define ID(nn)		(1##nn - 100)
// Held: taken one instruction later, after the tail's first ADD ran. At once: taken before it.
#define BEFORE(nn, name, d)	{ID(nn), name, case_##nn, case_##nn##_i, case_##nn##_t, REQ_BREAK_BEFORE, \
				 VEC_USER_BREAK, (d), (d), SR_UBC}
#define AFTER(nn, name, d)	{ID(nn), name, case_##nn, case_##nn##_i, case_##nn##_t, REQ_BREAK_AFTER, \
				 VEC_USER_BREAK, (d), (d), SR_UBC}
#define DIV(nn, name, d, sr)	{ID(nn), name, case_##nn, case_##nn##_i, case_##nn##_t, REQ_DIV, \
				 VEC_DIVU, (d), (d), (sr)}
#define DIV_NONE(nn, name, sr)	{ID(nn), name, case_##nn, case_##nn##_i, case_##nn##_t, REQ_DIV, \
				 VEC_NONE, -1, TAIL_ADDS, (sr)}

static const irq_case_t _cases[] = {
	BEFORE(01, "NOP", ROW01_DELTA),
	BEFORE(02, "MOV.L @R1+", 0),
	BEFORE(03, "STC SR", 1),
	BEFORE(04, "STC GBR", 1),
	BEFORE(05, "STC VBR", 1),
	BEFORE(06, "STS MACH", 1),
	BEFORE(07, "STS MACL", 1),
	BEFORE(08, "STS PR", 1),
	BEFORE(09, "LDC SR", 1),
	BEFORE(10, "LDC GBR", 1),
	BEFORE(11, "LDC VBR", 1),
	BEFORE(12, "LDS MACH", 1),
	BEFORE(13, "LDS MACL", 1),
	BEFORE(14, "LDS PR", 1),
	BEFORE(15, "STC.L SR", 1),
	BEFORE(16, "STC.L GBR", 1),
	BEFORE(17, "STC.L VBR", 1),
	BEFORE(18, "STS.L MACH", 1),
	BEFORE(19, "STS.L MACL", 1),
	BEFORE(20, "STS.L PR", 1),
	BEFORE(21, "LDC.L SR", 1),
	BEFORE(22, "LDC.L GBR", 1),
	BEFORE(23, "LDC.L VBR", 1),
	BEFORE(24, "LDS.L MACH", 1),
	BEFORE(25, "LDS.L MACL", 1),
	BEFORE(26, "LDS.L PR", 1),
	AFTER(27, "AFTER STC", 1),
	AFTER(28, "AFTER NOP", 0),
	BEFORE(29, "SLOT LDC", 1),
	BEFORE(30, "SLOT NOP", 0),
	BEFORE(31, "STC,STC", 1),
	DIV(32, "DIV LDC", 1, SR_DIV_OPEN),
	DIV(33, "DIV LDCSTC", 1, SR_DIV_OPEN),
	DIV_NONE(34, "DIV EQUAL", SR_DIV_EQUAL),
	DIV_NONE(35, "DIV OFF", SR_DIV_OPEN),
};

#define CASE_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static irq_result_t _results[CASE_COUNT];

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
_entry_at(uint32_t i, uint16_t *row, uint16_t *col)
{
	*row = FIRST_ROW + (i % ROWS_PER_COLUMN);
	*col = (i < ROWS_PER_COLUMN) ? LEFT_COL : RIGHT_COL;
}

static void
_vbr_table_build(void)
{
	const uint32_t *current;

	__asm__ volatile ("stc vbr, %0" : "=r" (current));

	for (uint32_t v = 0; v < VBR_VECTORS; v++) {
		irq_vbr_table[v] = current[v];
	}

	irq_vbr_table[VEC_USER_BREAK] = (uint32_t)irq_vec_ubc;
	irq_vbr_table[VEC_DIVU] = (uint32_t)irq_vec_divu;
}

// Channel B's flags and PCBB down, the rest of BRCR as Janus left it.
static void
_brcr_set(bool after)
{
	const uint16_t brcr = MEMORY_READ(16, CPU(BRCR)) & ~(BRCR_CMFCB | BRCR_CMFPB | BRCR_PCBB);

	MEMORY_WRITE(16, CPU(BRCR), brcr | (after ? BRCR_PCBB : 0));
}

static void
_break_arm(uint32_t address, bool after)
{
	MEMORY_WRITE(16, CPU(BBRB), BBR_OFF);
	MEMORY_WRITE(16, CPU(BARBH), address >> 16);
	MEMORY_WRITE(16, CPU(BARBL), address & 0xFFFF);
	MEMORY_WRITE(16, CPU(BAMRBH), 0x0000);
	MEMORY_WRITE(16, CPU(BAMRBL), 0x0000);
	_brcr_set(after);
	MEMORY_WRITE(16, CPU(BBRB), BBR_FETCH);
}

// The stacked PC as instructions past the tail's first: 0 at once, 1 one instruction later.
static int32_t
_delta(const irq_case_t *c, const irq_result_t *r)
{
	return ((int32_t)r->pc - (int32_t)(uint32_t)c->tail) / (int32_t)INSN_BYTES;
}

static char
_judge(const irq_case_t *c, const irq_result_t *r)
{
	bool bad = (r->vector != c->vector) || (r->count != c->count) || (r->sr != c->sr);

	if (c->vector == VEC_NONE) {
		bad = bad || (r->sp_drop != 0);
	} else {
		bad = bad || (r->sp_drop != SP_DROP_STACKED) || (_delta(c, r) != c->delta);
	}

	return bad ? '*' : ' ';
}

static void
_entry_print(uint32_t i)
{
	const irq_case_t * const c = &_cases[i];
	const irq_result_t * const r = &_results[i];
	uint16_t row;
	uint16_t col;

	_entry_at(i, &row, &col);
	dbgio_printf("\x1b[%u;%uH%02u%c", row, col, (unsigned int)c->id, r->mark);

	if (r->vector == VEC_NONE) {
		dbgio_puts("-- --");
	} else {
		const int32_t d = _delta(c, r);

		dbgio_printf("%02lX ", (unsigned long)(r->vector & 0xFFUL));

		if (d < -DELTA_SHOWN || d > DELTA_SHOWN) {
			dbgio_puts("**");
		} else {
			dbgio_printf("%c%ld", (d < 0) ? '-' : '+', (long)((d < 0) ? -d : d));
		}
	}

	dbgio_printf(" %lX %s", (unsigned long)(r->count & 0xFUL), c->name);
}

static void
_header_draw(void)
{
	dbgio_printf("\x1b[%u;%uH" TITLE, TITLE_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV PC R6", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV PC R6", HEADER_ROW, RIGHT_COL);
}

static void
_case_run(uint32_t i)
{
	const irq_case_t * const c = &_cases[i];
	irq_result_t * const r = &_results[i];
	uint32_t sr = SR_UBC;

	for (uint32_t w = 0; w < REC_WORDS; w++) {
		irq_rec[w] = 0;
	}

	if (c->req == REQ_DIV) {
		sr = SR_DIV_MASKED;
	} else {
		_break_arm((uint32_t)((c->req == REQ_BREAK_AFTER) ? c->insn : c->tail), c->req == REQ_BREAK_AFTER);
	}

	irq_run(c->entry, sr);

	// cases.sx's _irq_resume took BBRB and DVCR down; the flags go here.
	_brcr_set(false);

	r->vector = irq_rec[0];
	r->pc = irq_rec[1];
	r->sr = irq_rec[2];
	r->sp_drop = irq_rec[3];
	r->count = irq_rec[4];
	r->mark = _judge(c, r);
}

void
main(void)
{
	uint32_t ok = 0;
	uint32_t bad = 0;
	uint32_t sum = 0;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	_header_draw();
	_screen_flush();

	_vbr_table_build();

	const uint16_t ipra = MEMORY_READ(16, CPU(IPRA));
	const uint16_t vcrdiv = MEMORY_READ(16, CPU(VCRDIV));
	const uint32_t dvcr = MEMORY_READ(32, CPU(DVCR));

	MEMORY_WRITE(32, CPU(DVCR), DVCR_OFF);
	MEMORY_WRITE(16, CPU(IPRA), (ipra & ~IPRA_DIVU_MASK) | (DIV_LEVEL << IPRA_DIVU_SHIFT));
	MEMORY_WRITE(16, CPU(VCRDIV), VEC_DIVU);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		uint16_t row;
		uint16_t col;

		// A console that hangs shows the case it hung on.
		_entry_at(i, &row, &col);
		dbgio_printf("\x1b[%u;%uH%02u>", row, col, (unsigned int)_cases[i].id);
		_screen_flush();

		const scu_ic_mask_t ims = scu_ic_mask_get();

		scu_ic_mask_chg(SCU_IC_MASK_NONE, SCU_IC_MASK_ALL);
		_case_run(i);
		scu_ic_mask_set(ims);

		if (_results[i].mark == '*') {
			bad++;
		} else {
			ok++;
		}

		_entry_print(i);
		_screen_flush();
	}

	MEMORY_WRITE(32, CPU(DVCR), dvcr & ~1UL);
	MEMORY_WRITE(16, CPU(VCRDIV), vcrdiv);
	MEMORY_WRITE(16, CPU(IPRA), ipra);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const irq_result_t * const r = &_results[i];
		const uint32_t words[REC_WORDS] = {
			r->vector, r->pc - (uint32_t)_cases[i].tail, r->sr, r->sp_drop, r->count
		};

		for (uint32_t w = 0; w < REC_WORDS; w++) {
			sum = _sum_fold(sum, words[w]);
		}
	}

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu  DONE", SUMMARY_ROW, LEFT_COL, (unsigned long)ok,
	    (unsigned long)bad);
	dbgio_printf("\x1b[%u;%uHSUM %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum);
	dbgio_printf("\x1b[%u;%uHPC: +1 = ONE INSTRUCTION LATE", LEGEND_ROW, LEFT_COL);
	_screen_flush();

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
