/**
 *    Name:         main.c
 *    Description:  The SH-2 division unit's overflow probe (#519): which divisions set OVF, and what DVDNTH, DVDNTL
 *                  and DVDNT hold after each, for a photo of the console's screen against the native emulator's frame,
 *                  and the same over the SCI.
 *    Version:      0.1.0
 *    Created:      07-12-2026
 *    Modified:     07-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the SH7604 hardware manual says a quotient outside signed 32 bits overflows, and so does a division of two
 *    negative numbers whose quotient is the maximum value with a negative remainder (10.3.3, p. 293). With OVFIE at 0
 *    DVDNTL then holds the maximum value to the plus side and the minimum to the minus side; DVDNTH, and DVDNTL with
 *    OVFIE at 1, hold the operation results until an overflow is detected (table 10.2, p. 294), values
 *    the manual doesn't give. Before #519 the native didn't flag the quotients from -2^31-1 down to -2^32 (2^32 / -1
 *    among them, slScrScale's scale of -1 in spec/sgl/scroll.md), nor the manual's two negatives. This disc says, on
 *    the console, whether those are flagged and what the result registers hold.
 *
 *    Each row is one division with the interrupts masked (SR's I3-I0 at 15, so OVFIE's interrupt isn't taken), DVCR
 *    cleared before it: its number, the mark, a label, OVF, then DVDNTH, DVDNTL and DVDNT as read after it. Judged
 *    (' ' as expected, '*' not): OVF of every row, the quotient and the remainder (truncated toward zero) of the rows
 *    that don't overflow, in the registers 10.3.1 and 10.3.2 name, and DVDNTL of the rows that overflow with OVFIE at
 *    0. Open, shown and not judged: DVDNTH and DVDNT of a row that overflows, DVDNTL with OVFIE at 1 (rows 14 and 15),
 *    and the quotient register a division doesn't name (DVDNT after 64/32, DVDNTL after 32/32). The back screen
 *    is green when every judged value is as expected, red when one is not. The control, sh2_divu_control, expects the
 *    native's rule before #519 (rows 04-07 and 14 not flagged) and must come out red.
 */

#include <janus.h>

#include <stdio.h>

// The DIVU's registers (SH7604 hardware manual, table 10.1, p. 289), 32-bit accesses only (note 1).
#define DIVU_DVSR		CPU(DVSR)
#define DIVU_DVDNT		CPU(DVDNT)
#define DIVU_DVCR		CPU(DVCR)
#define DIVU_DVDNTH		CPU(DVDNTH)
#define DIVU_DVDNTL		CPU(DVDNTL)
// DVCR's bits (10.2.3, p. 290).
#define DVCR_OVF		0x00000001UL
#define DVCR_OVFIE		0x00000002UL
// DVDNTL on an overflow with OVFIE at 0 (10.3.3, p. 293; table 10.2, p. 294).
#define DVDNTL_PLUS		0x7FFFFFFFUL
#define DVDNTL_MINUS		0x80000000UL
// The mask that takes no interrupt but NMI (SR's I3-I0, 2.1.3), so OVFIE's isn't taken.
#define MASK_ALL		15

// The screen: 352 x 224 (HORZ_NORMAL_B), 44 columns of 8 pixels and 28 rows, sh2_write_error's layout.
#define LEFT_COL		1
#define TITLE_ROW		1
#define HEADER_ROW		2
#define FIRST_ROW		3
#define LEGEND_ROW		19
#define SUMMARY_ROW		26
#define SUM_ROW			27

// The back screen says the verdict, as sh2_write_error's: expected.json checks rows 25 and 28, which hold no text.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The checksum's rotation, sh2_write_error's: each word is XORed into the sum rotated left by 5.
#define SUM_ROTATE		5

// The control (CMakeLists.txt): the same disc expecting the native's rule before #519, so its screen must come out red.
#ifndef SH2_DIVU_CONTROL
#define SH2_DIVU_CONTROL	0
#endif
#if SH2_DIVU_CONTROL
#define OVF_519			0UL
#define TITLE			"SH7604 DIVU OVERFLOW #519 V1.0 CONTROL"
#else
#define OVF_519			DVCR_OVF
#define TITLE			"SH7604 DIVU OVERFLOW #519 V1.0"
#endif

// What a row checks: OVF always, the registers as its kind says.
typedef enum {
	JUDGE_FITS,		// no overflow: the quotient (DVDNTL, or DVDNT for 32/32) and the remainder (DVDNTH)
	JUDGE_DVDNTL,		// overflow with OVFIE at 0: DVDNTL is the side's value
	JUDGE_OVF		// overflow with OVFIE at 1: OVF only
} judge_t;

typedef struct {
	uint8_t id;
	const char *label;
	bool wide;		// 64/32 (DVDNTH:DVDNTL), else 32/32 (DVDNT)
	uint32_t high;
	uint32_t low;
	uint32_t divisor;
	uint32_t dvcr;		// DVCR before the division: 0, or OVFIE
	uint32_t ovf;		// the OVF expected
	judge_t judge;
	uint32_t dvdntl;	// JUDGE_DVDNTL's value
} divu_case_t;

typedef struct {
	uint32_t dvcr;
	uint32_t dvdnth;
	uint32_t dvdntl;
	uint32_t dvdnt;
	char mark;
} divu_result_t;

// The rows. The fitting ones first, as controls of the harness: a console that differs there differs everywhere.
static const divu_case_t _cases[] = {
	// 2^31 / -1 = -2^31, the minus side's last quotient that fits
	{  1, "2^31/-1",  true,  0x00000000UL, 0x80000000UL, 0xFFFFFFFFUL, 0, 0, JUDGE_FITS, 0 },
	// -1000000007 / 7 = -142857143, remainder -6
	{  2, "-1E9-7/7", true,  0xFFFFFFFFUL, 0xC46535F9UL, 0x00000007UL, 0, 0, JUDGE_FITS, 0 },
	// -(2^32-2) / -2 = 2^31-1, two negatives, the maximum quotient with no remainder
	{  3, "NN MAX",   true,  0xFFFFFFFFUL, 0x00000002UL, 0xFFFFFFFEUL, 0, 0, JUDGE_FITS, 0 },
	// #519's range, -2^31-1 down to -2^32: 2^32 / -1, then (2^31+1) / -1, (2^32+6) / -2 and 2^33 / -2
	{  4, "2^32/-1",  true,  0x00000001UL, 0x00000000UL, 0xFFFFFFFFUL, 0, OVF_519, JUDGE_DVDNTL, DVDNTL_MINUS },
	{  5, "-2^31-1",  true,  0x00000000UL, 0x80000001UL, 0xFFFFFFFFUL, 0, OVF_519, JUDGE_DVDNTL, DVDNTL_MINUS },
	{  6, "-2^31-3",  true,  0x00000001UL, 0x00000006UL, 0xFFFFFFFEUL, 0, OVF_519, JUDGE_DVDNTL, DVDNTL_MINUS },
	{  7, "-2^32",    true,  0x00000002UL, 0x00000000UL, 0xFFFFFFFEUL, 0, OVF_519, JUDGE_DVDNTL, DVDNTL_MINUS },
	// Past it, flagged before #519 as well: (2^33+2) / -2 = -2^32-1, then 2^31 / 1 to the plus side
	{  8, "-2^32-1",  true,  0x00000002UL, 0x00000002UL, 0xFFFFFFFEUL, 0, DVCR_OVF, JUDGE_DVDNTL, DVDNTL_MINUS },
	{  9, "2^31/1",   true,  0x00000000UL, 0x80000000UL, 0x00000001UL, 0, DVCR_OVF, JUDGE_DVDNTL, DVDNTL_PLUS },
	// 10.3.3's two negatives: -(2^32-1) / -2 = 2^31-1, remainder -1
	{ 10, "NN MAX R", true,  0xFFFFFFFFUL, 0x00000001UL, 0xFFFFFFFEUL, 0, DVCR_OVF, JUDGE_DVDNTL, DVDNTL_PLUS },
	// -2^63 / -1 = 2^63
	{ 11, "-2^63/-1", true,  0x80000000UL, 0x00000000UL, 0xFFFFFFFFUL, 0, DVCR_OVF, JUDGE_DVDNTL, DVDNTL_PLUS },
	// 32/32: H'80000000 / -1 = 2^31, and H'80000000 / 1, which fits
	{ 12, "32 MIN/-1", false, 0, 0x80000000UL, 0xFFFFFFFFUL, 0, DVCR_OVF, JUDGE_DVDNTL, DVDNTL_PLUS },
	{ 13, "32 MIN/1", false, 0, 0x80000000UL, 0x00000001UL, 0, 0, JUDGE_FITS, 0 },
	// Rows 04 and 10 with OVFIE at 1: DVDNTL is open
	{ 14, "2^32/-1 I", true,  0x00000001UL, 0x00000000UL, 0xFFFFFFFFUL, DVCR_OVFIE, OVF_519, JUDGE_OVF, 0 },
	{ 15, "NN MAX I", true,  0xFFFFFFFFUL, 0x00000001UL, 0xFFFFFFFEUL, DVCR_OVFIE, DVCR_OVF, JUDGE_OVF, 0 }
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

static divu_result_t _results[CASE_COUNT];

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

// The dividend as a signed 64-bit number: a 32/32 row's is DVDNT's, sign-extended.
static int64_t
_dividend(const divu_case_t *c)
{
	if (!c->wide) {
		return (int64_t)(int32_t)c->low;
	}

	return (int64_t)(((uint64_t)c->high << 32) | c->low);
}

static char
_judge(const divu_case_t *c, const divu_result_t *r)
{
	if ((r->dvcr & DVCR_OVF) != c->ovf) {
		return '*';
	}

	switch (c->judge) {
	case JUDGE_FITS: {
		// The arithmetic's quotient and remainder, truncated toward zero as C's (10.3.1: signed): a row only
		// fits when they are in 32 bits, so the 64-bit division is defined.
		const int64_t dividend = _dividend(c);
		const int64_t divisor = (int64_t)(int32_t)c->divisor;
		const uint32_t q = (uint32_t)(dividend / divisor);
		const uint32_t rem = (uint32_t)(dividend % divisor);

		// The quotient goes to DVDNTL in a 64/32 division, to DVDNT in a 32/32 one, the remainder to DVDNTH in
		// both (10.3.1 and 10.3.2, pp. 292-293); the other quotient register isn't stated: shown, not judged.
		const uint32_t quotient = c->wide ? r->dvdntl : r->dvdnt;

		return ((quotient == q) && (r->dvdnth == rem)) ? ' ' : '*';
	}
	case JUDGE_DVDNTL:
		return (r->dvdntl == c->dvdntl) ? ' ' : '*';
	default:
		return ' ';
	}
}

static void
_run(uint32_t i)
{
	const divu_case_t * const c = &_cases[i];
	divu_result_t * const r = &_results[i];
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	MEMORY_WRITE(32, DIVU_DVCR, c->dvcr);
	MEMORY_WRITE(32, DIVU_DVSR, c->divisor);
	if (c->wide) {
		MEMORY_WRITE(32, DIVU_DVDNTH, c->high);
		// Writing DVDNTL starts the 64/32 division (10.3.1); the next DIVU access waits for its end (10.4.1).
		MEMORY_WRITE(32, DIVU_DVDNTL, c->low);
	} else {
		// Writing DVDNT starts the 32/32 division (10.3.2).
		MEMORY_WRITE(32, DIVU_DVDNT, c->low);
	}

	r->dvcr = MEMORY_READ(32, DIVU_DVCR);
	r->dvdnth = MEMORY_READ(32, DIVU_DVDNTH);
	r->dvdntl = MEMORY_READ(32, DIVU_DVDNTL);
	r->dvdnt = MEMORY_READ(32, DIVU_DVDNT);

	// OVF is cleared before the mask comes down: with OVFIE at 1 its interrupt would be taken (10.2.3).
	MEMORY_WRITE(32, DIVU_DVCR, 0);
	cpu_intc_mask_set(mask);

	r->mark = _judge(c, r);
}

static void
_row_print(uint32_t i)
{
	const divu_case_t * const c = &_cases[i];
	const divu_result_t * const r = &_results[i];

	dbgio_printf("\x1b[%u;%uH%02u%c%-9s %lu %08lX %08lX %08lX", (unsigned int)(FIRST_ROW + i), LEFT_COL,
	    (unsigned int)c->id, r->mark, c->label, (unsigned long)(r->dvcr & DVCR_OVF), (unsigned long)r->dvdnth,
	    (unsigned long)r->dvdntl, (unsigned long)r->dvdnt);
	(void)printf("dv %02u %s %08lX:%08lX/%08lX dvcr=%08lX dvdnth=%08lX dvdntl=%08lX dvdnt=%08lX mark=%c\n",
	    (unsigned int)c->id, c->label, (unsigned long)c->high, (unsigned long)c->low, (unsigned long)c->divisor,
	    (unsigned long)r->dvcr, (unsigned long)r->dvdnth, (unsigned long)r->dvdntl, (unsigned long)r->dvdnt,
	    r->mark);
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

	dbgio_printf("\x1b[%u;%uH" TITLE, TITLE_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN ROW       O DVDNTH   DVDNTL   DVDNT", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHO = DVCR'S OVF. NN = TWO NEGATIVES,", LEGEND_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHMAX = QUOTIENT 7FFFFFFF, R = REMAINDER,", LEGEND_ROW + 1, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHI = OVFIE 1. 32 = 32/32, ELSE 64/32.", LEGEND_ROW + 2, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHROWS 04-07 AND 14: #519'S RANGE.", LEGEND_ROW + 3, LEFT_COL);
	_screen_flush();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		// A console that hangs shows the row it hung on.
		dbgio_printf("\x1b[%u;%uH%02u>", (unsigned int)(FIRST_ROW + i), LEFT_COL, (unsigned int)_cases[i].id);
		_screen_flush();

		_run(i);

		if (_results[i].mark == '*') {
			bad++;
		} else {
			ok++;
		}

		_row_print(i);
		_screen_flush();
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const divu_result_t * const r = &_results[i];

		sum = _sum_fold(sum, r->dvcr);
		sum = _sum_fold(sum, r->dvdnth);
		sum = _sum_fold(sum, r->dvdntl);
		sum = _sum_fold(sum, r->dvdnt);
	}

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu  DONE", SUMMARY_ROW, LEFT_COL, (unsigned long)ok,
	    (unsigned long)bad);
	dbgio_printf("\x1b[%u;%uHSUM %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum);
	(void)printf("dv done ok=%lu bad=%lu sum=%08lX\n", (unsigned long)ok, (unsigned long)bad, (unsigned long)sum);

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
