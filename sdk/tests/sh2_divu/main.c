/**
 *    Name:         main.c
 *    Description:  The SH-2 division unit's overflow probe (#519): which divisions set OVF, and what DVDNTH, DVDNTL
 *                  and DVDNT hold after each, for a photo of the console's screen against the native emulator's frame,
 *                  and the same over the SCI.
 *    Version:      0.2.0
 *    Created:      07-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: the SH7604 hardware manual says a quotient outside signed 32 bits overflows, and so does a division of two
 *    negative numbers whose quotient is the maximum value with a negative remainder (10.3.3, p. 293), and leaves
 *    DVDNTH, and DVDNTL with OVFIE at 1, with whatever the division had reached before the overflow was found (table
 *    10.2, p. 294), values it doesn't give. V1.0 of this disc asked the console. Its answer (US console + SAROO,
 *    08-12-2026, folder `B-519 divu 904837a`, SUM 571865D6) is what every row now expects: 2^31 / -1 overflows in
 *    64/32, two negatives with the maximum quotient and a remainder don't, H'80000000 / -1 in 32/32 doesn't and wraps,
 *    and an overflow leaves three division steps' result in DVDNTH (and in DVDNTL with OVFIE at 1). The native's
 *    rule for them is emu/src/sh2/sh2.cpp's _divide; the values below are the console's, not the rule's.
 *
 *    Each row is one division with the interrupts masked (SR's I3-I0 at 15, so OVFIE's interrupt isn't taken), DVCR
 *    written before it: its number, the mark, a label, OVF, then DVDNTH, DVDNTL and DVDNT as read after it. Judged
 *    (' ' as expected, '*' not): DVCR, DVDNTH, DVDNTL and DVDNT of every row. The back screen is green when every
 *    row is as expected, red when one is not; the SUM of the four registers of every row is the console's when the
 *    native gives every value. The control, sh2_divu_control, expects what the native gave before this change
 *    (0b95bcd4's divider, SUM 025B1EED) and must come out red.
 *
 *    sh2_divu_edges (SH2_DIVU_EDGES): fifteen divisions V1.0 didn't run, judged against the native's rule, which the
 *    console then confirmed (08-12-2026, folder `C-519 divuedges 5096235`: green, SUM 95983909). Rows 16-18 are the
 *    one case where the rule and a quotient-range test (Mednafen's) disagree, a negative 64/32 dividend of exactly
 *    -2^31 times a positive divisor; the others try the three steps after an overflow with negative dividends, a
 *    divisor of 0 and the divisor H'80000000. Its control, sh2_divu_edges_control, expects the quotient-range test
 *    and must come out red.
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

// The control (CMakeLists.txt): the same disc expecting what the native gave before #519's console run, so on the
// native that follows the console its screen must come out red.
#ifndef SH2_DIVU_CONTROL
#define SH2_DIVU_CONTROL	0
#endif
// sh2_divu_edges (CMakeLists.txt): the next console disc, the cases V1.0 didn't run, with its own table.
#ifndef SH2_DIVU_EDGES
#define SH2_DIVU_EDGES		0
#endif
#if SH2_DIVU_EDGES
#define TITLE_DISC		"SH7604 DIVU EDGES #519 V1.0"
#define LEGEND_LAST		"EXPECTED: THE CONSOLE OF 08-12-2026."
#else
#define TITLE_DISC		"SH7604 DIVU OVERFLOW #519 V1.1"
#define LEGEND_LAST		"EXPECTED: THE CONSOLE OF 08-12-2026."
#endif
#if SH2_DIVU_CONTROL
#define TITLE			TITLE_DISC " CONTROL"
#else
#define TITLE			TITLE_DISC
#endif

// What a row expects to read: DVCR (OVF and the OVFIE written), DVDNTH, DVDNTL and DVDNT.
typedef struct {
	uint32_t dvcr;
	uint32_t dvdnth;
	uint32_t dvdntl;
	uint32_t dvdnt;
} divu_read_t;

typedef struct {
	uint8_t id;
	const char *label;
	bool wide;		// 64/32 (DVDNTH:DVDNTL), else 32/32 (DVDNT)
	uint32_t high;
	uint32_t low;
	uint32_t divisor;
	uint32_t dvcr;		// DVCR before the division: 0, or OVFIE
	divu_read_t expect;	// what the disc expects (sh2_divu: the console's reading, 08-12-2026)
	divu_read_t control;	// what the control expects (sh2_divu: the native's before it, 0b95bcd4's divider)
} divu_case_t;

typedef struct {
	divu_read_t read;
	char mark;
} divu_result_t;

#if !SH2_DIVU_EDGES
// The rows, V1.0's, in V1.0's order: the console's run gave the SUM of exactly these.
static const divu_case_t _cases[] = {
	// 2^31 / -1 = -2^31: fits in signed 32 bits, but overflows on the console
	{  1, "2^31/-1",  true,  0x00000000UL, 0x80000000UL, 0xFFFFFFFFUL, 0,
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x80000000UL, 0x80000000UL },
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	// -1000000007 / 7 = -142857143, remainder -6
	{  2, "-1E9-7/7", true,  0xFFFFFFFFUL, 0xC46535F9UL, 0x00000007UL, 0,
	    { 0, 0xFFFFFFFAUL, 0xF77C2C49UL, 0xF77C2C49UL },
	    { 0, 0xFFFFFFFAUL, 0xF77C2C49UL, 0xF77C2C49UL } },
	// -(2^32-2) / -2 = 2^31-1, two negatives, the maximum quotient with no remainder
	{  3, "NN MAX",   true,  0xFFFFFFFFUL, 0x00000002UL, 0xFFFFFFFEUL, 0,
	    { 0, 0x00000000UL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { 0, 0x00000000UL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	// -2^31-1 down to -2^32: 2^32 / -1, then (2^31+1) / -1, (2^32+6) / -2 and 2^33 / -2
	{  4, "2^32/-1",  true,  0x00000001UL, 0x00000000UL, 0xFFFFFFFFUL, 0,
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	{  5, "-2^31-1",  true,  0x00000000UL, 0x80000001UL, 0xFFFFFFFFUL, 0,
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	{  6, "-2^31-3",  true,  0x00000001UL, 0x00000006UL, 0xFFFFFFFEUL, 0,
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	{  7, "-2^32",    true,  0x00000002UL, 0x00000000UL, 0xFFFFFFFEUL, 0,
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	// Past it: (2^33+2) / -2 = -2^32-1, then 2^31 / 1 to the plus side
	{  8, "-2^32-1",  true,  0x00000002UL, 0x00000002UL, 0xFFFFFFFEUL, 0,
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x80000000UL, 0x80000000UL } },
	{  9, "2^31/1",   true,  0x00000000UL, 0x80000000UL, 0x00000001UL, 0,
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	// 10.3.3's two negatives: -(2^32-1) / -2 = 2^31-1, remainder -1; no overflow on the console
	{ 10, "NN MAX R", true,  0xFFFFFFFFUL, 0x00000001UL, 0xFFFFFFFEUL, 0,
	    { 0, 0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { DVCR_OVF, 0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	// -2^63 / -1 = 2^63
	{ 11, "-2^63/-1", true,  0x80000000UL, 0x00000000UL, 0xFFFFFFFFUL, 0,
	    { DVCR_OVF, 0x0000000AUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	// 32/32: H'80000000 / -1 = 2^31, which wraps on the console, and H'80000000 / 1, which fits
	{ 12, "32 MIN/-1", false, 0, 0x80000000UL, 0xFFFFFFFFUL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000000UL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	{ 13, "32 MIN/1", false, 0, 0x80000000UL, 0x00000001UL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	// Rows 04 and 10 with OVFIE at 1
	{ 14, "2^32/-1 I", true,  0x00000001UL, 0x00000000UL, 0xFFFFFFFFUL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0xFFFFFFFEUL, 0x00000003UL, 0x00000003UL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000000UL, 0x00000000UL, 0x00000000UL } },
	{ 15, "NN MAX I", true,  0xFFFFFFFFUL, 0x00000001UL, 0xFFFFFFFEUL, DVCR_OVFIE,
	    { DVCR_OVFIE, 0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { DVCR_OVFIE | DVCR_OVF, 0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } }
};
#else
// sh2_divu_edges. What the rows expect was the rule's prediction (emu/src/sh2/sh2.cpp's _divide), and the console
// gave every value of it (08-12-2026, folder `C-519 divuedges 5096235`, SUM 95983909); the control expects a
// quotient-range test (Mednafen's: 64/32 quotients outside -2^31+1..2^31-1 overflow, but for 2^31 with a negative
// divisor and no remainder; 32/32 only by a divisor of 0).
static const divu_case_t _cases[] = {
	// A negative 64/32 dividend of exactly -2^31 times a positive divisor. The rule and the console: it fits, as the
	// 32/32 H'80000000 / 1 did. The control: it overflows.
	{ 16, "-2^31/1",   true,  0xFFFFFFFFUL, 0x80000000UL, 0x00000001UL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0xFFFFFFFEUL, 0x80000000UL, 0x80000000UL } },
	{ 17, "-2^32/2",   true,  0xFFFFFFFFUL, 0x00000000UL, 0x00000002UL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL } },
	{ 18, "-2^33/4 I", true,  0xFFFFFFFEUL, 0x00000000UL, 0x00000004UL, DVCR_OVFIE,
	    { DVCR_OVFIE, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVFIE | DVCR_OVF, 0xFFFFFFF8UL, 0x00000006UL, 0x00000006UL } },
	// The rest agree under both: three steps' result after an overflow with a negative dividend, -2^31-1 / 1
	{ 19, "-2^31-1/1", true,  0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x00000001UL, 0,
	    { DVCR_OVF, 0x00000001UL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0x00000001UL, 0x80000000UL, 0x80000000UL } },
	{ 20, "-2^31-1 I", true,  0xFFFFFFFFUL, 0x7FFFFFFFUL, 0x00000001UL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x00000001UL, 0xFFFFFFFDUL, 0xFFFFFFFDUL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000001UL, 0xFFFFFFFDUL, 0xFFFFFFFDUL } },
	// -2^32 / -2 = 2^31 exact, the console's 32/32 row 12 in 64/32: it wraps
	{ 21, "-2^32/-2",  true,  0xFFFFFFFFUL, 0x00000000UL, 0xFFFFFFFEUL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL } },
	// -(2^32+1) / -2: 2^31 and a remainder, two negatives, OVFIE 1
	{ 22, "NN 2^31 I", true,  0xFFFFFFFEUL, 0xFFFFFFFFUL, 0xFFFFFFFEUL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x00000003UL, 0xFFFFFFFAUL, 0xFFFFFFFAUL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000003UL, 0xFFFFFFFAUL, 0xFFFFFFFAUL } },
	// A divisor of 0 (10.3.3: an overflow), 64/32 and 32/32, OVFIE 0 and 1: the same three steps
	{ 23, "X/0",       true,  0x12345678UL, 0x9ABCDEF0UL, 0x00000000UL, 0,
	    { DVCR_OVF, 0x91A2B3C4UL, 0x7FFFFFFFUL, 0x7FFFFFFFUL },
	    { DVCR_OVF, 0x91A2B3C4UL, 0x7FFFFFFFUL, 0x7FFFFFFFUL } },
	{ 24, "X/0 I",     true,  0x12345678UL, 0x9ABCDEF0UL, 0x00000000UL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x91A2B3C4UL, 0xD5E6F787UL, 0xD5E6F787UL },
	    { DVCR_OVFIE | DVCR_OVF, 0x91A2B3C4UL, 0xD5E6F787UL, 0xD5E6F787UL } },
	{ 25, "32 -X/0",   false, 0, 0x9ABCDEF0UL, 0x00000000UL, 0,
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL },
	    { DVCR_OVF, 0xFFFFFFFCUL, 0x80000000UL, 0x80000000UL } },
	{ 26, "32 X/0 I",  false, 0, 0x12345678UL, 0x00000000UL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x00000000UL, 0x91A2B3C7UL, 0x91A2B3C7UL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000000UL, 0x91A2B3C7UL, 0x91A2B3C7UL } },
	// Two positives that overflow, OVFIE 1: (3 * 2^32 + H'F0000000) / 2
	{ 27, "PP OV I",   true,  0x00000003UL, 0xF0000000UL, 0x00000002UL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x00000003UL, 0x80000007UL, 0x80000007UL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000003UL, 0x80000007UL, 0x80000007UL } },
	// (-2^63+1) / 7, OVFIE 1
	{ 28, "-2^63/7 I", true,  0x80000000UL, 0x00000001UL, 0x00000007UL, DVCR_OVFIE,
	    { DVCR_OVFIE | DVCR_OVF, 0x00000046UL, 0x0000000BUL, 0x0000000BUL },
	    { DVCR_OVFIE | DVCR_OVF, 0x00000046UL, 0x0000000BUL, 0x0000000BUL } },
	// The divisor H'80000000, whose magnitude, 2^31, doesn't fit in it: (2^62-2^31) / -2^31 = -(2^31-1) fits,
	// -2^62 / -2^31 = 2^31 exact wraps
	{ 29, "X/MIN",     true,  0x3FFFFFFFUL, 0x80000000UL, 0x80000000UL, 0,
	    { 0, 0x00000000UL, 0x80000001UL, 0x80000001UL },
	    { 0, 0x00000000UL, 0x80000001UL, 0x80000001UL } },
	{ 30, "-2^62/MIN", true,  0xC0000000UL, 0x00000000UL, 0x80000000UL, 0,
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL },
	    { 0, 0x00000000UL, 0x80000000UL, 0x80000000UL } }
};
#endif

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

static char
_judge(const divu_case_t *c, const divu_result_t *r)
{
#if SH2_DIVU_CONTROL
	const divu_read_t * const e = &c->control;
#else
	const divu_read_t * const e = &c->expect;
#endif

	if ((r->read.dvcr != e->dvcr) || (r->read.dvdnth != e->dvdnth) || (r->read.dvdntl != e->dvdntl) ||
	    (r->read.dvdnt != e->dvdnt)) {
		return '*';
	}

	return ' ';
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

	r->read.dvcr = MEMORY_READ(32, DIVU_DVCR);
	r->read.dvdnth = MEMORY_READ(32, DIVU_DVDNTH);
	r->read.dvdntl = MEMORY_READ(32, DIVU_DVDNTL);
	r->read.dvdnt = MEMORY_READ(32, DIVU_DVDNT);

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
	    (unsigned int)c->id, r->mark, c->label, (unsigned long)(r->read.dvcr & DVCR_OVF),
	    (unsigned long)r->read.dvdnth, (unsigned long)r->read.dvdntl, (unsigned long)r->read.dvdnt);
	(void)printf("dv %02u %s %08lX:%08lX/%08lX dvcr=%08lX dvdnth=%08lX dvdntl=%08lX dvdnt=%08lX mark=%c\n",
	    (unsigned int)c->id, c->label, (unsigned long)c->high, (unsigned long)c->low, (unsigned long)c->divisor,
	    (unsigned long)r->read.dvcr, (unsigned long)r->read.dvdnth, (unsigned long)r->read.dvdntl,
	    (unsigned long)r->read.dvdnt, r->mark);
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
	dbgio_printf("\x1b[%u;%uH" LEGEND_LAST, LEGEND_ROW + 3, LEFT_COL);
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
		const divu_read_t * const r = &_results[i].read;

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
