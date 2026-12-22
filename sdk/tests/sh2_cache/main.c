/**
 *    Name:         main.c
 *    Description:  The SH-2 cache test disc (#237, #242, #243, #946): in each case the slave reads X through its cache,
 *                  the master changes X, and the slave reads it again after the case's step (none, a line purge, the
 *                  cache-through partition, clearing CE three ways, cpu_cache_disable, setting CE,
 *                  libyaul's area purge, Janus's area purge, both purges by a cache-through address); then the
 *                  slave reads its cache's four ways with cpu_cache_data_way_read (the way read). It writes what
 *                  the slave read to VDP2 VRAM, which sdk/tests/sh2_cache.py reads, and shows each case against
 *                  what the console must give, for a console with no link (#1-#3).
 *    Version:      0.5.0
 *    Created:      27-11-2026
 *    Modified:     21-12-2026 (0.5.0: the purges with a cache-through address, #946); 29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The cases and why each gives what it gives are in sh2_cache_test.h. The control (CMakeLists.txt,
 *    SH2_CACHE_CONTROL): the master's change writes the old value again, so every case that must give the new value
 *    gives the old one, and its screen must come out red; and the way read loads one line fewer, so it fails too.
 */

#include <janus.h>
#include <gamemath/uint32.h>
#include <stdbool.h>
#include <stdint.h>

#include "sh2_cache_test.h"

_Static_assert(SH2_CACHE_LINE_BYTES == CPU_CACHE_LINE_SIZE, "sh2_cache_test.h's line is not the SH-2's");
_Static_assert(SH2_CACHE_WAY_STRIDE == CPU_CACHE_WAY_SIZE, "lines a way's size apart share an entry");
_Static_assert(SH2_CACHE_TAG_SHIFT == CPU_CACHE_TAG_SHIFT, "sh2_cache_test.h's tag is not Janus's");
_Static_assert(SH2_CACHE_TAG_MASK == CPU_CACHE_TAG_MASK, "sh2_cache_test.h's tag is not Janus's");

#ifndef SH2_CACHE_CONTROL
#define SH2_CACHE_CONTROL	0
#endif
#if SH2_CACHE_CONTROL
#define CHANGED_VALUE		SH2_CACHE_OLD
#define WAY_LINES_LOADED	(SH2_CACHE_WAY_LINES - 1)
#define VERSION			"sh2_cache 0.5.0 (#946) CONTROL"
#else
#define CHANGED_VALUE		SH2_CACHE_NEW
#define WAY_LINES_LOADED	SH2_CACHE_WAY_LINES
#define VERSION			"sh2_cache 0.5.0 (#946)"
#endif

// X's two lines (sh2_cache_test.h): the area's line, then X's. volatile so that every read in the program is a
// load; aligned on a line and two lines long, so nothing else of the program shares either line.
static volatile uint32_t _lines[SH2_CACHE_LINES * SH2_CACHE_LINE_WORDS] __aligned(SH2_CACHE_LINE_BYTES);

#define X			(&_lines[SH2_CACHE_X_WORD])
#define AREA			((void *)((uintptr_t)&_lines[0] + SH2_CACHE_AREA_OFFSET))
// An address through the cache-through partition, A31-A29 = 001 (SH7604 hardware manual p.216).
#define THROUGH(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

// The handshake, in the uncached section: the slave tells the master it read X once and then twice, the master
// tells the slave it changed X.
#define STEP_IDLE		0
#define STEP_FIRST_READ		1
#define STEP_CHANGED		2
#define STEP_SECOND_READ	3

static volatile uint32_t _case __uncached;
static volatile uint32_t _slave_step __uncached;
static volatile uint32_t _master_step __uncached;
static volatile uint32_t _first __uncached;
static volatile uint32_t _second __uncached;
static volatile uint32_t _slave_ccr __uncached;
static volatile uint32_t _off_ccr __uncached;

static const uint32_t _wants[SH2_CACHE_CASES] = {
	[SH2_CACHE_NONE] = SH2_CACHE_NONE_WANTS,
	[SH2_CACHE_LINE] = SH2_CACHE_LINE_WANTS,
	[SH2_CACHE_THROUGH] = SH2_CACHE_THROUGH_WANTS,
	[SH2_CACHE_OFF_NEXT] = SH2_CACHE_OFF_NEXT_WANTS,
	[SH2_CACHE_OFF_NOPS] = SH2_CACHE_OFF_NOPS_WANTS,
	[SH2_CACHE_OFF_READ] = SH2_CACHE_OFF_READ_WANTS,
	[SH2_CACHE_OFF] = SH2_CACHE_OFF_WANTS,
	[SH2_CACHE_ON_NEXT] = SH2_CACHE_ON_NEXT_WANTS,
	[SH2_CACHE_AREA_OLD] = SH2_CACHE_AREA_OLD_WANTS,
	[SH2_CACHE_AREA_PURGE] = SH2_CACHE_AREA_PURGE_WANTS,
	[SH2_CACHE_LINE_THROUGH] = SH2_CACHE_LINE_THROUGH_WANTS,
	[SH2_CACHE_AREA_THROUGH] = SH2_CACHE_AREA_THROUGH_WANTS
};

static const char * const _names[SH2_CACHE_CASES] = {
	[SH2_CACHE_NONE] = "none",
	[SH2_CACHE_LINE] = "line purge",
	[SH2_CACHE_THROUGH] = "through",
	[SH2_CACHE_OFF_NEXT] = "off next",
	[SH2_CACHE_OFF_NOPS] = "off nops",
	[SH2_CACHE_OFF_READ] = "off read",
	[SH2_CACHE_OFF] = "cache off",
	[SH2_CACHE_ON_NEXT] = "on next",
	[SH2_CACHE_AREA_OLD] = "area old",
	[SH2_CACHE_AREA_PURGE] = "area purge",
	[SH2_CACHE_LINE_THROUGH] = "line thru",
	[SH2_CACHE_AREA_THROUGH] = "area thru"
};

static uint32_t _record_first[SH2_CACHE_CASES];
static uint32_t _record_second[SH2_CACHE_CASES];

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + SH2_CACHE_RECORD_OFFSET))

// libyaul's cpu_cache_area_purge as it was before #237, kept as the control: its count is the length rounded up
// to lines (2^4 = 16 bytes), from the line that holds the area's start, so an area that doesn't start on a line
// misses its last line. Uncached, as Janus's was until 21-12-2026 (#931), so that running it loads no lines into the cache.
static void __uncached_function
_area_purge_old(void *address, uint32_t len)
{
	const uint32_t cache_line_count = uint32_pow2_round(len, 4) / CPU_CACHE_LINE_SIZE;

	volatile uint32_t *purge_address =
	    (volatile uint32_t *)(CPU_CACHE_PURGE | ((uintptr_t)address & ~(CPU_CACHE_LINE_SIZE - 1)));

	for (uint32_t line = 0; line < cache_line_count; line++) {
		*purge_address = 0x00000000;

		purge_address += CPU_CACHE_LINE_SIZE / sizeof(uint32_t);
	}
}

// The CCR cases (#242), in assembly so that nothing the compiler schedules sits between CCR's write and X's read:
// the write of CCR with CE cleared (off), then X's read on the next instruction, after SH2_CACHE_NOP_COUNT NOPs,
// or after a read-back of CCR. Each leaves CE cleared; the caller sets it again. _on_next writes CCR with CE set (on)
// and reads X on the next instruction.
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)

static inline uint32_t __always_inline
_off_next(volatile uint8_t *ccr, uint8_t off, volatile uint32_t *x)
{
	uint32_t v;

	__asm__ volatile (
		"mov.b	%[off], @%[ccr]\n\t"
		"mov.l	@%[x], %[v]"
		: [v] "=&r" (v)
		: [off] "r" (off), [ccr] "r" (ccr), [x] "r" (x)
		: "memory");
	return v;
}

static inline uint32_t __always_inline
_off_nops(volatile uint8_t *ccr, uint8_t off, volatile uint32_t *x)
{
	uint32_t v;

	__asm__ volatile (
		"mov.b	%[off], @%[ccr]\n\t"
		".rept	" STRINGIFY(SH2_CACHE_NOP_COUNT) "\n\t"
		"nop\n\t"
		".endr\n\t"
		"mov.l	@%[x], %[v]"
		: [v] "=&r" (v)
		: [off] "r" (off), [ccr] "r" (ccr), [x] "r" (x)
		: "memory");
	return v;
}

static inline uint32_t __always_inline
_off_read(volatile uint8_t *ccr, uint8_t off, volatile uint32_t *x, uint32_t *back)
{
	uint32_t v;
	uint32_t b;

	__asm__ volatile (
		"mov.b	%[off], @%[ccr]\n\t"
		"mov.b	@%[ccr], %[b]\n\t"
		"mov.l	@%[x], %[v]"
		: [v] "=&r" (v), [b] "=&r" (b)
		: [off] "r" (off), [ccr] "r" (ccr), [x] "r" (x)
		: "memory");
	*back = b;
	return v;
}

static inline uint32_t __always_inline
_on_next(volatile uint8_t *ccr, uint8_t on, volatile uint32_t *x)
{
	uint32_t v;

	__asm__ volatile (
		"mov.b	%[on], @%[ccr]\n\t"
		"mov.l	@%[x], %[v]"
		: [v] "=&r" (v)
		: [on] "r" (on), [ccr] "r" (ccr), [x] "r" (x)
		: "memory");
	return v;
}

// The way read's lines (sh2_cache_test.h): four functions in the cached area, each aligned on a way's size, so
// their lines share entry 0 and their tags differ. Calling one fetches its first instruction, which loads its line.
// The empty asm keeps the call from being dropped; noclone and no_icf keep four functions at four addresses.
#define WAY_LINE_FUNCTION(n)							\
	static void __attribute__ ((__noinline__, __noclone__, __no_icf__,	\
	    __aligned__(SH2_CACHE_WAY_STRIDE)))					\
	_way_line_##n(void)							\
	{									\
		__asm__ volatile ("");						\
	}

WAY_LINE_FUNCTION(0)
WAY_LINE_FUNCTION(1)
WAY_LINE_FUNCTION(2)
WAY_LINE_FUNCTION(3)

static void (* const _way_lines[SH2_CACHE_WAY_LINES])(void) = {
	_way_line_0, _way_line_1, _way_line_2, _way_line_3
};

// What the way read leaves, in the uncached section: the master reads it after the slave's job.
static cpu_cache_data_way_t _way_array __uncached;
static volatile uint32_t _way_read[SH2_CACHE_WAYS] __uncached;
static volatile uint32_t _way_next[SH2_CACHE_WAYS] __uncached;

// The probe: W1/W0 written and entry 0 of the address array read on the next instruction, with no read-back.
static inline uint32_t __always_inline
_way_next_read(volatile uint8_t *ccr, uint8_t select, volatile uint32_t *entry)
{
	uint32_t v;

	__asm__ volatile (
		"mov.b	%[select], @%[ccr]\n\t"
		"mov.l	@%[entry], %[v]"
		: [v] "=&r" (v)
		: [select] "r" (select), [ccr] "r" (ccr), [entry] "r" (entry)
		: "memory");
	return v;
}

// The slave's way read, uncached, so that none of its own fetches loads a line: from the purge to the last read the
// only lines it loads are the four functions' (its stack writes don't load lines: the cache is write-through and a
// write miss writes nothing to it, 8.4.2, p.219; its literals are read from its own cache-through copy). The way to
// read is (i + 1) % SH2_CACHE_WAYS, computed, not read from a table: a table would be a cached read too.
static void __uncached_function
_ways(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	volatile uint8_t * const ccr = &cpu_ioregs->ccr;
	volatile uint32_t * const entry0 = (volatile uint32_t *)CPU_CACHE_ADDRESS_RW;
	volatile uint32_t * const array0 = THROUGH(&_way_array.data[0]);

	cpu_cache_purge();

	_way_line_0();
	_way_line_1();
	_way_line_2();
#if WAY_LINES_LOADED == SH2_CACHE_WAY_LINES
	_way_line_3();
#endif

	for (uint32_t i = 0; i < SH2_CACHE_WAYS; i++) {
		const uint8_t way = (uint8_t)((i + 1) % SH2_CACHE_WAYS);

		cpu_cache_data_way_read(way, &_way_array);
		_way_read[way] = *array0;
	}

	for (uint32_t i = 0; i < SH2_CACHE_WAYS; i++) {
		const uint8_t way = (uint8_t)((i + 1) % SH2_CACHE_WAYS);
		const uint8_t select = (uint8_t)((*ccr & (uint8_t)~CPU_CACHE_CCR_W_MASK) |
		    ((uint8_t)(way << CPU_CACHE_CCR_W_SHIFT) & CPU_CACHE_CCR_W_MASK));

		_way_next[way] = _way_next_read(ccr, select, entry0);
	}
}

static void
_slave_entry(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const uint32_t c = _case;

	if (c == SH2_CACHE_WAY_JOB) {
		_ways();
		_slave_step = STEP_SECOND_READ;
		return;
	}

	if (c == 0) {
		_slave_ccr = cpu_ioregs->ccr;
	}

	// The whole cache purged first, so the first read loads X's line from memory whatever an earlier case left in
	// it (the cache-off cases leave their line there, and the purging cases a line with the new value).
	cpu_cache_purge();

	volatile uint8_t * const ccr = &cpu_ioregs->ccr;

	if (c == SH2_CACHE_ON_NEXT) {
		cpu_cache_disable();

		const uint8_t on = *ccr | CPU_CACHE_CCR_CE;

		_first = _on_next(ccr, on, X);
	} else {
		_first = *X;
	}
	_slave_step = STEP_FIRST_READ;

	while (_master_step != STEP_CHANGED) {
	}

	const uint8_t off = *ccr & (uint8_t)~CPU_CACHE_CCR_CE;
	uint32_t back;

	switch (c) {
	case SH2_CACHE_LINE:
		cpu_cache_line_purge((void *)X);
		_second = *X;
		break;
	case SH2_CACHE_THROUGH:
		_second = *THROUGH(X);
		break;
	case SH2_CACHE_OFF_NEXT:
		_second = _off_next(ccr, off, X);
		cpu_cache_enable();
		break;
	case SH2_CACHE_OFF_NOPS:
		_second = _off_nops(ccr, off, X);
		cpu_cache_enable();
		break;
	case SH2_CACHE_OFF_READ:
		_second = _off_read(ccr, off, X, &back);
		_off_ccr = back;
		cpu_cache_enable();
		break;
	case SH2_CACHE_OFF:
		cpu_cache_disable();
		_second = *X;
		cpu_cache_enable();
		break;
	case SH2_CACHE_AREA_OLD:
		_area_purge_old(AREA, SH2_CACHE_AREA_LEN);
		_second = *X;
		break;
	case SH2_CACHE_AREA_PURGE:
		cpu_cache_area_purge(AREA, SH2_CACHE_AREA_LEN);
		_second = *X;
		break;
	case SH2_CACHE_LINE_THROUGH:
		cpu_cache_line_purge((void *)THROUGH(X));
		_second = *X;
		break;
	case SH2_CACHE_AREA_THROUGH:
		cpu_cache_area_purge((void *)THROUGH(AREA), SH2_CACHE_AREA_LEN);
		_second = *X;
		break;
	default:	// SH2_CACHE_NONE, and SH2_CACHE_ON_NEXT after its first read
		_second = *X;
		break;
	}

	_slave_step = STEP_SECOND_READ;
}

// NONE's old value and AREA_OLD's need the cache to have held X's line; the record shows it did when NONE's second
// read was old and THROUGH's new (sh2_cache_test.h).
static bool
_cache_held(void)
{
	return (_record_second[SH2_CACHE_NONE] == SH2_CACHE_OLD) &&
	    (_record_second[SH2_CACHE_THROUGH] == SH2_CACHE_NEW);
}

// The line whose tag a way's entry 0 holds, valid, read through Janus's cpu_cache_data_line_t (#310);
// SH2_CACHE_WAY_NONE when it holds none of them.
static uint32_t
_way_line_of(uint32_t word)
{
	union {
		uint32_t word;
		cpu_cache_data_line_t line;
	} entry = { .word = word };

	if (!entry.line.valid) {
		return SH2_CACHE_WAY_NONE;
	}
	for (uint32_t n = 0; n < SH2_CACHE_WAY_LINES; n++) {
		if (entry.line.tag == CPU_CACHE_TAG_ADDRESS((uintptr_t)_way_lines[n])) {
			return n;
		}
	}
	return SH2_CACHE_WAY_NONE;
}

// The way read: ' ' when every way holds the line the replacement order gives it, '*' when one doesn't, '?' when no
// way holds any line (an emulator with no address array).
static char
_ways_judge(void)
{
	bool any = false;
	bool all = true;

	for (uint32_t w = 0; w < SH2_CACHE_WAYS; w++) {
		const uint32_t n = _way_line_of(_way_read[w]);

		if (n != SH2_CACHE_WAY_NONE) {
			any = true;
		}
		if (n != (SH2_CACHE_WAY_LAST - w)) {
			all = false;
		}
	}
	if (!any) {
		return '?';
	}
	return all ? ' ' : '*';
}

static char
_line_char(uint32_t n)
{
	return (n == SH2_CACHE_WAY_NONE) ? '-' : (char)('0' + n);
}

static bool
_needs_cache(uint32_t c)
{
	return (_wants[c] == SH2_CACHE_OLD);
}

// ' ' as the console must give, '*' not, '?' open: a case that needs the cache when the record doesn't show it
// held the line (the emulators, #116).
static char
_judge(uint32_t c, bool held)
{
	if (_record_first[c] != SH2_CACHE_OLD) {
		return '*';
	}
	if (_needs_cache(c) && !held) {
		return '?';
	}
	return (_record_second[c] == _wants[c]) ? ' ' : '*';
}

// The screen, for a console: the console's cursor escape, ESC [ row ; col H, as in the hello sample. AT() takes
// literal numbers only: a computed row goes through %u.
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define PAGE_FIELDS		480	// 8 s at 60 Hz: the page is shown again, so a photo can be taken at any time
#define FIRST_CASE_ROW		6
#define CCR_ROW			(FIRST_CASE_ROW + SH2_CACHE_CASES)
#define HELD_ROW		(CCR_ROW + 1)
#define SUMMARY_ROW		(HELD_ROW + 2)
#define WAY_ROW			(SUMMARY_ROW + 1)

// The back screen says the verdict: green when every case is as the console must give, red when one is not,
// yellow when none is wrong and some are open.
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define COLOR_OPEN		RGB1555(1, 16, 16, 0)
#define COLOR_RUNNING		RGB1555(1, 0, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

static const char *
_want_name(uint32_t c)
{
	return (_wants[c] == SH2_CACHE_OLD) ? "old" : "new";
}

static void
_page(bool held, uint32_t ok, uint32_t bad, uint32_t open)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "the slave reads X, the master changes");
	dbgio_printf(AT(3, 1) "it, the slave reads it again: %08lX", (unsigned long)SH2_CACHE_OLD);
	dbgio_printf(AT(4, 1) "is old, %08lX new", (unsigned long)SH2_CACHE_NEW);
	dbgio_printf(AT(5, 1) " # step       first    second   want");

	for (uint32_t c = 0; c < SH2_CACHE_CASES; c++) {
		dbgio_printf("\x1b[%lu;1H%2lu %-10s %08lX %08lX %s %c", (unsigned long)(FIRST_CASE_ROW + c),
		    (unsigned long)c, _names[c], (unsigned long)_record_first[c], (unsigned long)_record_second[c],
		    _want_name(c), _judge(c, held));
	}

	// One row for both: the page's 28 rows hold the twelve cases and the four ways.
	dbgio_printf("[%u;1Hslave CCR %02lX, off read's read-back %02lX", CCR_ROW, (unsigned long)(_slave_ccr & 0xFFUL),
	    (unsigned long)(_off_ccr & 0xFFUL));
	if (held) {
		dbgio_printf("[%u;1Hthe cache held X's line: yes", HELD_ROW);
	} else {
		dbgio_printf("[%u;1Hthe cache held X's line: no, so", HELD_ROW);
		dbgio_printf("\x1b[%u;1H%u, %u and %u are open (#116)", HELD_ROW + 1, SH2_CACHE_NONE, SH2_CACHE_OFF_NEXT,
		    SH2_CACHE_AREA_OLD);
	}
	dbgio_printf("[%u;1Hok %lu bad %lu open %lu", SUMMARY_ROW, (unsigned long)ok,
	    (unsigned long)bad, (unsigned long)open);
	dbgio_printf("\x1b[%u;1Hway line want next  (way read %c)", WAY_ROW, _ways_judge());
	for (uint32_t w = 0; w < SH2_CACHE_WAYS; w++) {
		dbgio_printf("\x1b[%lu;1H %lu   %c    %lu    %c", (unsigned long)(WAY_ROW + 1 + w), (unsigned long)w,
		    _line_char(_way_line_of(_way_read[w])), (unsigned long)(SH2_CACHE_WAY_LAST - w),
		    _line_char(_way_line_of(_way_next[w])));
	}
	dbgio_printf(AT(27, 1) "complete! page 1 of 1");
}

void
main(void)
{
	_slave_step = STEP_IDLE;
	_master_step = STEP_IDLE;
	cpu_dual_slave_set(_slave_entry);

	for (uint32_t c = 0; c < SH2_CACHE_CASES; c++) {
		*THROUGH(X) = SH2_CACHE_OLD;

		_case = c;
		_slave_step = STEP_IDLE;
		_master_step = STEP_IDLE;
		cpu_dual_slave_notify();

		while (_slave_step != STEP_FIRST_READ) {
		}

		*THROUGH(X) = CHANGED_VALUE;
		_master_step = STEP_CHANGED;

		while (_slave_step != STEP_SECOND_READ) {
		}

		_record_first[c] = _first;
		_record_second[c] = _second;
	}

	_case = SH2_CACHE_WAY_JOB;
	_slave_step = STEP_IDLE;
	cpu_dual_slave_notify();

	while (_slave_step != STEP_SECOND_READ) {
	}

	const bool held = _cache_held();
	uint32_t ok = 0;
	uint32_t bad = 0;
	uint32_t open = 0;

	for (uint32_t c = 0; c < SH2_CACHE_CASES; c++) {
		RECORD[SH2_CACHE_W_FIRST + 2 * c] = _record_first[c];
		RECORD[SH2_CACHE_W_FIRST + 2 * c + 1] = _record_second[c];

		const char mark = _judge(c, held);

		if (mark == '*') {
			bad++;
		} else if (mark == '?') {
			open++;
		} else {
			ok++;
		}
	}
	RECORD[SH2_CACHE_W_SLAVE_CCR] = _slave_ccr;
	RECORD[SH2_CACHE_W_OFF_CCR] = _off_ccr;
	RECORD[SH2_CACHE_W_HELD] = held ? 1 : 0;
	for (uint32_t n = 0; n < SH2_CACHE_WAY_LINES; n++) {
		RECORD[SH2_CACHE_W_WAY_LINE + n] = (uint32_t)(uintptr_t)_way_lines[n];
	}
	for (uint32_t w = 0; w < SH2_CACHE_WAYS; w++) {
		RECORD[SH2_CACHE_W_WAY_READ + w] = _way_read[w];
		RECORD[SH2_CACHE_W_WAY_NEXT + w] = _way_next[w];
	}

	const char ways = _ways_judge();

	if (ways == '*') {
		bad++;
	} else if (ways == '?') {
		open++;
	} else {
		ok++;
	}
	RECORD[SH2_CACHE_W_DONE] = SH2_CACHE_DONE;

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (bad != 0) ? COLOR_FAIL : ((open != 0) ? COLOR_OPEN : COLOR_PASS));

	// The screen comes after every case and the record, as frt_perf's: its text is in bank B1, away from the
	// record in B0.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	while (true) {
		_page(held, ok, bad, open);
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
