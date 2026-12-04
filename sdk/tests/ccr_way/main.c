/**
 *    Name:         main.c
 *    Description:  The CCR way select test disc (#422): eight probe routines in assembly write a tag of their own into
 *                  each way of one entry of the cache address array, select one way, write CCR's W1-W0 with another
 *                  and read the entry after the case's step; each runs at its cached address and through the
 *                  cache-through partition. It writes what each read gave to VDP2 VRAM, which sdk/tests/ccr_way.py
 *                  reads, and shows the way each one saw, for a console with no link (#1-#3).
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The cases and what is known of each are in ccr_way_test.h. Only the two controls (READBACK and NOPS: the new way)
 *    are judged; the rest are what the disc measures, shown and recorded.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "ccr_way_test.h"

_Static_assert(CCR_WAY_TAG_SHIFT == CPU_CACHE_TAG_SHIFT, "ccr_way_test.h's tag is not Janus's");
_Static_assert(CCR_WAY_TAG_MASK == CPU_CACHE_TAG_MASK, "ccr_way_test.h's tag is not Janus's");
_Static_assert(CCR_WAY_LINE_BYTES == CPU_CACHE_LINE_SIZE, "ccr_way_test.h's line is not the SH-2's");
_Static_assert(CCR_WAY_W_SHIFT == CPU_CACHE_CCR_W_SHIFT, "ccr_way_test.h's W1-W0 is not Janus's");
_Static_assert((CCR_WAY_TAG_BASE & ~(CCR_WAY_TAG_MASK << CCR_WAY_TAG_SHIFT)) == 0, "the tag base is not a tag");

#define VERSION			"ccr_way 0.1.0 (#422)"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)

// The CCR bits the probes keep from the master's CCR: CE, ID, OD and TW; W1-W0 and CP dropped (CCR, SH7604 hardware
// manual 8.2.1, p.214).
#define CCR_KEEP		((uint8_t)~(CPU_CACHE_CCR_W_MASK | CPU_CACHE_CCR_CP))

// The probe routines (ccr_way_test.h). uint32_t probe(uint32_t entry, volatile uint8_t *ccr, uint32_t tag_valid,
// uint32_t ccr_base): r4 the entry's address in the address array, r5 CCR's address, r6 CCR_WAY_TAG_BASE | V, r7
// the master's CCR with W1-W0 and CP cleared. It returns the entry as the read after the case's step gave it.
// pad: 0 the write of W1-W0 at 4n, 1 at 4n+2. step: 0 gap NOPs, 1 CCR read back. Registers r0-r3 are the caller's
// to lose (the SH ABI). The ways are filled and cleared in loops: the loop count CCR_WAY_WAYS and the shifts of W1-W0
// (three shll2, CCR_WAY_W_SHIFT) and of the tag (shll8 and shll2, CCR_WAY_TAG_SHIFT) are checked below.
__asm__ (
	".macro	CCR_PROBE name, pad, step, gap\n"
	"	.text\n"
	"	.p2align 5\n"
	"	.global	\\name\n"
	"\\name:\n"
	"	mov	#0, r3\n"
	"1:	mov	r3, r0\n"			/* the fill: way r3 selected, read back */
	"	shll2	r0\n"
	"	shll2	r0\n"
	"	shll2	r0\n"
	"	or	r7, r0\n"
	"	mov.b	r0, @r5\n"
	"	mov.b	@r5, r0\n"
	"	mov	r3, r0\n"			/* its tag: (way + 1) << 10, the base, V, the entry */
	"	add	#1, r0\n"
	"	shll8	r0\n"
	"	shll2	r0\n"
	"	or	r6, r0\n"
	"	or	r4, r0\n"
	"	mov	#0, r1\n"
	"	mov.l	r1, @r0\n"
	"	add	#1, r3\n"
	"	mov	r3, r0\n"
	"	cmp/eq	#" STRINGIFY(CCR_WAY_WAYS) ", r0\n"
	"	bf	1b\n"
	"	mov	r7, r0\n"			/* the way before, read back */
	"	or	#(" STRINGIFY(CCR_WAY_PREV) " << " STRINGIFY(CCR_WAY_W_SHIFT) "), r0\n"
	"	mov.b	r0, @r5\n"
	"	mov.b	@r5, r0\n"
	"	mov	r7, r0\n"
	"	or	#(" STRINGIFY(CCR_WAY_NEW) " << " STRINGIFY(CCR_WAY_W_SHIFT) "), r0\n"
	"	mov	r0, r2\n"
	"	.p2alignw 2, 0x0009\n"
	"	.if \\pad\n"
	"	nop\n"
	"	.endif\n"
	"	mov.b	r2, @r5\n"			/* the write measured */
	"	.if \\step\n"
	"	mov.b	@r5, r0\n"
	"	.else\n"
	"	.rept	\\gap\n"
	"	nop\n"
	"	.endr\n"
	"	.endif\n"
	"	mov.l	@r4, r2\n"			/* the read measured */
	"	mov	#0, r3\n"
	"2:	mov	r3, r0\n"			/* the clear: each way's entry written invalid */
	"	shll2	r0\n"
	"	shll2	r0\n"
	"	shll2	r0\n"
	"	or	r7, r0\n"
	"	mov.b	r0, @r5\n"
	"	mov.b	@r5, r0\n"
	"	mov	#0, r1\n"
	"	mov.l	r1, @r4\n"
	"	add	#1, r3\n"
	"	mov	r3, r0\n"
	"	cmp/eq	#" STRINGIFY(CCR_WAY_WAYS) ", r0\n"
	"	bf	2b\n"
	"	mov.b	r7, @r5\n"			/* way 0 again, read back */
	"	mov.b	@r5, r0\n"
	"	rts\n"
	"	mov	r2, r0\n"
	"	.global	\\name\\()_end\n"
	"\\name\\()_end:\n"
	".endm\n"
	"CCR_PROBE _ccr_way_next_4n, 0, 0, 0\n"
	"CCR_PROBE _ccr_way_next_4n2, 1, 0, 0\n"
	"CCR_PROBE _ccr_way_nop1_4n, 0, 0, 1\n"
	"CCR_PROBE _ccr_way_nop1_4n2, 1, 0, 1\n"
	"CCR_PROBE _ccr_way_nop2_4n, 0, 0, 2\n"
	"CCR_PROBE _ccr_way_nop2_4n2, 1, 0, 2\n"
	"CCR_PROBE _ccr_way_readback, 0, 1, 0\n"
	"CCR_PROBE _ccr_way_nops, 0, 0, " STRINGIFY(CCR_WAY_NOP_COUNT) "\n"
);

// The shifts the routine spells out as instructions.
_Static_assert(CCR_WAY_W_SHIFT == 3 * 2, "the routine shifts W1-W0 with three shll2");
_Static_assert(CCR_WAY_TAG_SHIFT == 8 + 2, "the routine shifts the tag with shll8 and shll2");

typedef uint32_t (*probe_t)(uint32_t entry, volatile uint8_t *ccr, uint32_t tag_valid, uint32_t ccr_base);

#define PROBE_DECLARE(n)							\
	extern uint32_t n(uint32_t, volatile uint8_t *, uint32_t, uint32_t);	\
	extern const uint8_t n##_end[]

PROBE_DECLARE(ccr_way_next_4n);
PROBE_DECLARE(ccr_way_next_4n2);
PROBE_DECLARE(ccr_way_nop1_4n);
PROBE_DECLARE(ccr_way_nop1_4n2);
PROBE_DECLARE(ccr_way_nop2_4n);
PROBE_DECLARE(ccr_way_nop2_4n2);
PROBE_DECLARE(ccr_way_readback);
PROBE_DECLARE(ccr_way_nops);

static const probe_t _probes[CCR_WAY_CASES] = {
	[CCR_WAY_NEXT_4N] = ccr_way_next_4n,
	[CCR_WAY_NEXT_4N2] = ccr_way_next_4n2,
	[CCR_WAY_NOP1_4N] = ccr_way_nop1_4n,
	[CCR_WAY_NOP1_4N2] = ccr_way_nop1_4n2,
	[CCR_WAY_NOP2_4N] = ccr_way_nop2_4n,
	[CCR_WAY_NOP2_4N2] = ccr_way_nop2_4n2,
	[CCR_WAY_READBACK] = ccr_way_readback,
	[CCR_WAY_NOPS] = ccr_way_nops
};

static const uint8_t * const _ends[CCR_WAY_CASES] = {
	[CCR_WAY_NEXT_4N] = ccr_way_next_4n_end,
	[CCR_WAY_NEXT_4N2] = ccr_way_next_4n2_end,
	[CCR_WAY_NOP1_4N] = ccr_way_nop1_4n_end,
	[CCR_WAY_NOP1_4N2] = ccr_way_nop1_4n2_end,
	[CCR_WAY_NOP2_4N] = ccr_way_nop2_4n_end,
	[CCR_WAY_NOP2_4N2] = ccr_way_nop2_4n2_end,
	[CCR_WAY_READBACK] = ccr_way_readback_end,
	[CCR_WAY_NOPS] = ccr_way_nops_end
};

static const char * const _names[CCR_WAY_CASES] = {
	[CCR_WAY_NEXT_4N] = "next  4n",
	[CCR_WAY_NEXT_4N2] = "next  4n+2",
	[CCR_WAY_NOP1_4N] = "1 nop 4n",
	[CCR_WAY_NOP1_4N2] = "1 nop 4n+2",
	[CCR_WAY_NOP2_4N] = "2 nop 4n",
	[CCR_WAY_NOP2_4N2] = "2 nop 4n+2",
	[CCR_WAY_READBACK] = "readback",
	[CCR_WAY_NOPS] = "16 nops"
};

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, CCR_WAY_RECORD_OFFSET))
#define THROUGH(p)		((uintptr_t)(p) | CPU_CACHE_THROUGH)

static uint32_t _reads[CCR_WAY_CASES][CCR_WAY_RUNS];
static uint32_t _ccr;
static uint32_t _size;

// The way an entry came from: its tag less the base, less one; CCR_WAY_WAYS when it is invalid or no probe's tag.
static uint32_t
_way_of(uint32_t entry)
{
	if ((entry & CCR_WAY_VALID) == 0) {
		return CCR_WAY_WAYS;
	}
	const uint32_t tag = (entry >> CCR_WAY_TAG_SHIFT) & CCR_WAY_TAG_MASK;
	const uint32_t base = CCR_WAY_TAG_BASE >> CCR_WAY_TAG_SHIFT;

	if (tag <= base || tag > base + CCR_WAY_WAYS) {
		return CCR_WAY_WAYS;
	}
	return tag - base - 1;
}

static char
_way_char(uint32_t entry)
{
	const uint32_t w = _way_of(entry);

	return (w == CCR_WAY_WAYS) ? '?' : (char)('0' + w);
}

static bool
_is_control(uint32_t c)
{
	return (c == CCR_WAY_READBACK) || (c == CCR_WAY_NOPS);
}

// ' ' a control that gave the new way, or a measured case; '*' a control that did not.
static char
_judge(uint32_t c, uint32_t r)
{
	if (!_is_control(c)) {
		return ' ';
	}
	return (_way_of(_reads[c][r]) == CCR_WAY_NEW) ? ' ' : '*';
}

#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define FIRST_CASE_ROW		7
#define CCR_ROW			(FIRST_CASE_ROW + CCR_WAY_CASES + 1)
#define SIZE_ROW		(CCR_ROW + 1)

// The back screen: green when both controls gave the new way in both runs and the routines fit; red otherwise.
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define COLOR_RUNNING		RGB1555(1, 0, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

static void
_page(void)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "W1-W0 %u selected, %u written,", CCR_WAY_PREV, CCR_WAY_NEW);
	dbgio_printf(AT(3, 1) "the address array read after the step:");
	dbgio_printf(AT(4, 1) "the way its tag came from (%u before,", CCR_WAY_PREV);
	dbgio_printf(AT(5, 1) "%u new); readback, 16 nops: controls", CCR_WAY_NEW);
	dbgio_printf(AT(6, 1) "step  write cached     through");
	for (uint32_t c = 0; c < CCR_WAY_CASES; c++) {
		dbgio_printf("\x1b[%lu;1H%-10s  %c%c %08lX %c%c %08lX", (unsigned long)(FIRST_CASE_ROW + c), _names[c],
		    _way_char(_reads[c][CCR_WAY_CACHED]), _judge(c, CCR_WAY_CACHED),
		    (unsigned long)_reads[c][CCR_WAY_CACHED],
		    _way_char(_reads[c][CCR_WAY_THROUGH]), _judge(c, CCR_WAY_THROUGH),
		    (unsigned long)_reads[c][CCR_WAY_THROUGH]);
	}
	dbgio_printf("\x1b[%u;1Hmaster CCR %02lX (CE is bit 0)", CCR_ROW, (unsigned long)(_ccr & 0xFFUL));
	dbgio_printf("\x1b[%u;1Hlongest probe %lu bytes (under %lu)", SIZE_ROW, (unsigned long)_size,
	    (unsigned long)(CCR_WAY_ENTRY_SKIP * CCR_WAY_LINE_BYTES));
	dbgio_printf(AT(27, 1) "complete! page 1 of 1");
}

void
main(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	volatile uint8_t * const ccr = &cpu_ioregs->ccr;

	_ccr = *ccr;
	const uint32_t base = _ccr & CCR_KEEP;

	_size = 0;
	for (uint32_t c = 0; c < CCR_WAY_CASES; c++) {
		const uint32_t size = (uint32_t)((uintptr_t)_ends[c] - (uintptr_t)_probes[c]);

		if (size > _size) {
			_size = size;
		}
	}

	// No interrupt between the fill and the clear: a handler's fetches could replace a way of the entry.
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	for (uint32_t c = 0; c < CCR_WAY_CASES; c++) {
		const uintptr_t at = (uintptr_t)_probes[c];
		const uint32_t entry = (((at / CCR_WAY_LINE_BYTES) + CCR_WAY_ENTRY_SKIP) % CCR_WAY_ENTRIES);
		const uint32_t address = CPU_CACHE_ADDRESS_RW | (entry << CCR_WAY_ENTRY_SHIFT);
		const probe_t cached = _probes[c];
		const probe_t through = (probe_t)THROUGH(at);

		// The cached run twice: the first loads the routine's lines, so the second's fetches are cache hits.
		(void)cached(address, ccr, CCR_WAY_TAG_BASE | CCR_WAY_VALID, base);
		_reads[c][CCR_WAY_CACHED] = cached(address, ccr, CCR_WAY_TAG_BASE | CCR_WAY_VALID, base);
		_reads[c][CCR_WAY_THROUGH] = through(address, ccr, CCR_WAY_TAG_BASE | CCR_WAY_VALID, base);
	}
	cpu_intc_mask_set(mask);

	bool pass = (_size < CCR_WAY_ENTRY_SKIP * CCR_WAY_LINE_BYTES);

	for (uint32_t c = 0; c < CCR_WAY_CASES; c++) {
		for (uint32_t r = 0; r < CCR_WAY_RUNS; r++) {
			RECORD[CCR_WAY_W_READ + CCR_WAY_RUNS * c + r] = _reads[c][r];
			if (_judge(c, r) == '*') {
				pass = false;
			}
		}
	}
	RECORD[CCR_WAY_W_CCR] = _ccr;
	RECORD[CCR_WAY_W_SIZE] = _size;
	RECORD[CCR_WAY_W_DONE] = CCR_WAY_DONE;

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, pass ? COLOR_PASS : COLOR_FAIL);

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
