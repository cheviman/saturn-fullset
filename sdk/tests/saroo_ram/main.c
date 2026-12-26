/**
 *    Name:         main.c
 *    Description:  The disc that asks a console with a SAROO about its 8 MB of RAM beside the RAM cartridge's 4 (#1062,
 *                  saroo.h): each longword holds a value made from its address, then its inverse, with the drive idle
 *                  and with the slave reading the disc and the cartridge; the cartridge's 4 MB and the SAROO's own area
 *                  stay as they were; the pattern is read again after some minutes; what a read and a write take beside
 *                  the 4 MB's; and the heap with both. Before all that the control: the same checker over the cartridge
 *                  a program already knows, which must find nothing, and then the one wrong word put there. One screen
 *                  holds every answer, for a photo, with its verdict and its back colour: green PASS, red FAIL, grey
 *                  NOT THERE (no SAROO: nothing is written where its RAM would be). README.md has the run sheet.
 *
 *                  KNOWN=1 is the disc for a PC: the upper half of the RAM cartridge stands for the 8 MB and the lower
 *                  one for the 4, so that every step runs on an emulator without a SAROO. PLANT=1 puts a wrong word in
 *                  what that disc tests, after the control: it must end in FAIL and name it. saroo_ram.py runs them.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>
#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <scu/map.h>

#include "../console_probes/probe.h"

#ifndef KNOWN
#define KNOWN			0
#endif
#ifndef PLANT
#define PLANT			0
#endif

#define VERSION			"saroo_ram 0.1.0 (#1062)"

#define BACK_ABSENT		RGB1555(1, 5, 5, 5)

// The value at an address: the address times an odd number (2^32 over the golden ratio), so no two addresses share
// one, and the number's inverse modulo 2^32 gives the address back: a wrong word says whose it is. Addresses are
// longwords', so a value ends in bits 00, and inverted in 11.
#define PATTERN_MULTIPLIER	0x9E3779B1UL
#define PATTERN_INVERSE		0x0E8B2F51UL
#define PATTERN_END_BITS	0x3UL
#define FLIP_NONE		0x00000000UL
#define FLIP_ALL		0xFFFFFFFFUL
#define LONG_BYTES		4UL
#define KB			1024UL
#define MB			(1024UL * KB)

// CS0's first 16 MB, uncached: whose word a wrong value may be. The SAROO's own area is the first 4
// (FPGA/SSMaster.v at the tag v0.9): its firmware's, and only read here.
#define OWN_FIRST		0x22000000UL
#define OWN_BYTES		(4 * MB)
#define CS0_END			0x23000000UL
// A word each KB and a word: the sample falls in every 4 KB of the area at a different column.
#define OWN_STEP		(KB + LONG_BYTES)
#define OWN_WORDS		(OWN_BYTES / OWN_STEP)
// The sample is looked at this many times first, a second apart: a word that changes by itself is left out.
#define OWN_LOOKS		3
#define FIELDS_A_SECOND		60

// What the slave does meanwhile: this disc's first sectors, from the data track's first FAD, and a piece of the
// RAM cartridge, over and over.
#define CD_FAD			150UL
#define CD_BYTES		(32UL * CDFS_SECTOR_SIZE)
#define SLAVE_PIECE		(32 * KB)
#define SLAVE_WAIT_FIELDS	600UL

#if KNOWN
#define CD_ROUNDS		1
#define HOLD_SECONDS		5
#else
#define CD_ROUNDS		4
#define HOLD_SECONDS		180
#endif

// A timed piece: 4,096 longwords fit the FRT's 16 bits (probe.h) up to 128 cycles each. Each round times the two
// memories in both orders.
#define COST_BYTES		(16 * KB)
#define COST_UNROLL		8
#define COST_ROUNDS		4
#define COST_READS		(COST_ROUNDS * 2 * (COST_BYTES / LONG_BYTES))
#define ALL_MASKED		15

// More than the 4 MB cartridge has, less than the SAROO's 8 MB; and one every RAM cartridge has.
#define HEAP_BLOCK_MORE		(6 * MB)
#define HEAP_BLOCK_LESS		(512 * KB)

typedef struct range {
	uint32_t first;
	uint32_t bytes;
} range_t;

typedef struct wrong {
	const char *where;
	uint32_t address;
	uint32_t want;
	uint32_t got;
	uint32_t again;
} wrong_t;

static wrong_t _first;
static uint32_t _wrongs;

static uint32_t _own[OWN_WORDS];
static bool _own_moves[OWN_WORDS];

static volatile uint32_t _slave_run __uncached;
static volatile uint32_t _slave_done __uncached;
static volatile uint32_t _slave_reads __uncached;
static volatile uint32_t _slave_cd_bad __uncached;
static volatile int32_t _slave_cd_error __uncached;
static volatile uint32_t _slave_wrong __uncached;
static range_t _slave_range __uncached;
static uint32_t _cd_sum __uncached;
static uint32_t *_cd_buffer;

static uint32_t
_read(uint32_t address)
{
	return *(volatile uint32_t *)address;
}

static uint32_t
_value(uint32_t address)
{
	return address * PATTERN_MULTIPLIER;
}

// The address a value of the pattern belongs to, inverted or not, or 0 for one that isn't of CS0's 16 MB.
static uint32_t
_owner(uint32_t value)
{
	const uint32_t end = value & PATTERN_END_BITS;
	const uint32_t address = ((end == PATTERN_END_BITS) ? ~value : value) * PATTERN_INVERSE;

	return (((end == 0) || (end == PATTERN_END_BITS)) && (address >= OWN_FIRST) && (address < CS0_END)) ? address : 0;
}

static void
_note(const char *where, uint32_t address, uint32_t want, uint32_t got)
{
	if (_first.where == NULL) {
		_first = (wrong_t){ where, address, want, got, _read(address) };
	}
}

static void
_fill(const range_t *range, uint32_t flip)
{
	uint32_t value = _value(range->first);

	for (uint32_t at = range->first; at != (range->first + range->bytes); at += LONG_BYTES) {
		*(volatile uint32_t *)at = value ^ flip;
		value += LONG_BYTES * PATTERN_MULTIPLIER;
	}
}

static uint32_t
_check(const range_t *range, uint32_t flip, const char *where)
{
	uint32_t value = _value(range->first);
	uint32_t wrong = 0;

	for (uint32_t at = range->first; at != (range->first + range->bytes); at += LONG_BYTES) {
		const uint32_t got = _read(at);

		if (got != (value ^ flip)) {
			wrong++;
			_note(where, at, value ^ flip, got);
		}
		value += LONG_BYTES * PATTERN_MULTIPLIER;
	}
	_wrongs += wrong;

	return wrong;
}

static void
_fields(uint32_t count)
{
	for (uint32_t f = 0; f < count; f++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

// Another address's word in the middle of a range, as a mirror would leave it. Returns where.
static uint32_t
_plant(const range_t *range, uint32_t flip)
{
	const uint32_t at = range->first + (range->bytes / 2);

	*(volatile uint32_t *)at = _value(range->first) ^ flip;

	return at;
}

// The control: the cartridge a program knows holds both patterns, and the checker finds the wrong word put there, alone
// and with its owner.
static bool
_control(const range_t *known)
{
	uint32_t wrong = 0;

	_fill(known, FLIP_ALL);
	wrong += _check(known, FLIP_ALL, "control ~A");
	_fill(known, FLIP_NONE);
	wrong += _check(known, FLIP_NONE, "control A");
	probe_line("control, known %lu KB: wrong %lu", (unsigned long)(known->bytes / KB), (unsigned long)wrong);

	const wrong_t was = _first;
	const uint32_t wrongs = _wrongs;

	_first = (wrong_t){ NULL, 0, 0, 0, 0 };

	const uint32_t at = _plant(known, FLIP_NONE);
	const uint32_t found = _check(known, FLIP_NONE, "planted");
	const bool caught = (found == 1) && (_first.address == at) && (_owner(_first.got) == known->first);

	probe_line("a wrong word put at %08lX: %s", (unsigned long)at, caught ? "found" : "MISSED");
	*(volatile uint32_t *)at = _value(at);
	_first = was;
	_wrongs = wrongs;

	return caught && (wrong == 0);
}

static void
_own_sample(void)
{
	for (uint32_t i = 0; i < OWN_WORDS; i++) {
		_own[i] = _read(OWN_FIRST + (i * OWN_STEP));
		_own_moves[i] = false;
	}
	for (uint32_t look = 1; look < OWN_LOOKS; look++) {
		_fields(FIELDS_A_SECOND);
		for (uint32_t i = 0; i < OWN_WORDS; i++) {
			_own_moves[i] = _own_moves[i] || (_read(OWN_FIRST + (i * OWN_STEP)) != _own[i]);
		}
	}
}

// The sample again. A changed word counts as wrong with the drive idle; while the disc is read the SAROO's firmware
// may write its own area, and what counts is a word of ours: the pattern of an address a whole number of 4 MB away.
static void
_own_look(const char *where, bool idle)
{
	uint32_t changed = 0;
	uint32_t ours = 0;
	uint32_t moves = 0;

	for (uint32_t i = 0; i < OWN_WORDS; i++) {
		const uint32_t at = OWN_FIRST + (i * OWN_STEP);
		const uint32_t got = _read(at);

		moves += _own_moves[i] ? 1 : 0;
		if (_own_moves[i] || (got == _own[i])) {
			continue;
		}

		const uint32_t owner = _owner(got);
		const bool mirror = (owner != 0) && (((owner - at) % OWN_BYTES) == 0);

		changed++;
		ours += mirror ? 1 : 0;
		if (idle || mirror) {
			_wrongs++;
			_note(where, at, _own[i], got);
		}
	}
	probe_line(" own: changed %lu ours %lu moving %lu", (unsigned long)changed, (unsigned long)ours,
	    (unsigned long)moves);
}

static uint32_t
_cd_buffer_sum(void)
{
	const volatile uint32_t * const words = (const volatile uint32_t *)((uint32_t)_cd_buffer | CPU_CACHE_THROUGH);
	uint32_t sum = 0;

	for (uint32_t i = 0; i < (CD_BYTES / LONG_BYTES); i++) {
		sum = (sum << 1) + (sum >> 31) + words[i];
	}

	return sum;
}

static void
_slave_entry(void)
{
	uint32_t piece = 0;

	while (_slave_run != 0) {
		const int error = cd_block_sectors_read(CD_FAD, _cd_buffer, CD_BYTES);

		if (error != 0) {
			_slave_cd_error = error;
			break;
		}
		if (_cd_buffer_sum() != _cd_sum) {
			_slave_cd_bad++;
		}
		for (uint32_t i = 0; i < SLAVE_PIECE; i += LONG_BYTES) {
			const uint32_t at = _slave_range.first + piece + i;

			if (_read(at) != _value(at)) {
				_slave_wrong++;
			}
		}
		piece = (piece + SLAVE_PIECE) % _slave_range.bytes;
		_slave_reads++;
	}
	_slave_done = 1;
}

// Fields until the word isn't 0, no more than SLAVE_WAIT_FIELDS.
static bool
_slave_wait(volatile uint32_t *word)
{
	for (uint32_t f = 0; (f < SLAVE_WAIT_FIELDS) && (*word == 0); f++) {
		_fields(1);
	}

	return *word != 0;
}

static uint32_t __noinline
_read_time(uint32_t first)
{
	const volatile uint32_t *at = (const volatile uint32_t *)first;
	const volatile uint32_t * const end = (const volatile uint32_t *)(first + COST_BYTES);

	cpu_frt_count_set(0);
	for (; at != end; at += COST_UNROLL) {
		(void)at[0];
		(void)at[1];
		(void)at[2];
		(void)at[3];
		(void)at[4];
		(void)at[5];
		(void)at[6];
		(void)at[7];
	}

	return (uint32_t)cpu_frt_count_get() * PROBE_TICK_CYCLES;
}

static uint32_t __noinline
_write_time(uint32_t first)
{
	volatile uint32_t *at = (volatile uint32_t *)first;
	volatile uint32_t * const end = (volatile uint32_t *)(first + COST_BYTES);

	cpu_frt_count_set(0);
	for (; at != end; at += COST_UNROLL) {
		at[0] = FLIP_ALL;
		at[1] = FLIP_ALL;
		at[2] = FLIP_ALL;
		at[3] = FLIP_ALL;
		at[4] = FLIP_ALL;
		at[5] = FLIP_ALL;
		at[6] = FLIP_ALL;
		at[7] = FLIP_ALL;
	}

	return (uint32_t)cpu_frt_count_get() * PROBE_TICK_CYCLES;
}

// Cycles a longword in each memory, hundredths. A figure to read, not a part of the verdict.
static void
_cost(const char *what, uint32_t (*time)(uint32_t), const range_t *known, const range_t *more)
{
	const uint8_t mask = cpu_intc_mask_get();
	uint32_t known_cycles = 0;
	uint32_t more_cycles = 0;

	cpu_intc_mask_set(ALL_MASKED);
	cpu_frt_init(PROBE_FRT_DIV);
	(void)time(known->first);
	for (uint32_t round = 0; round < COST_ROUNDS; round++) {
		known_cycles += time(known->first);
		more_cycles += time(more->first);
		more_cycles += time(more->first);
		known_cycles += time(known->first);
	}
	cpu_intc_mask_set(mask);

	const uint32_t known_hundredths = (known_cycles * 100UL) / COST_READS;
	const uint32_t more_hundredths = (more_cycles * 100UL) / COST_READS;

	probe_line("%s a long: 4M %lu.%02lu 8M %lu.%02lu", what, (unsigned long)(known_hundredths / 100),
	    (unsigned long)(known_hundredths % 100), (unsigned long)(more_hundredths / 100),
	    (unsigned long)(more_hundredths % 100));
}

static void
_more_test(const range_t *known, const range_t *more)
{
	_own_sample();

	_fill(more, FLIP_NONE);
#if PLANT
	(void)_plant(more, FLIP_NONE);
#endif
	const uint32_t value = _check(more, FLIP_NONE, "8M A");

	_fill(more, FLIP_ALL);

	const uint32_t inverse = _check(more, FLIP_ALL, "8M ~A");

	probe_line("8M idle: wrong %lu inverse %lu", (unsigned long)value, (unsigned long)inverse);
	probe_line(" the 4M after it: wrong %lu", (unsigned long)_check(known, FLIP_NONE, "4M after"));
	_own_look("own after", true);

	_cost("write", _write_time, known, more);
	_cost("read ", _read_time, known, more);
	_fill(&(range_t){ known->first, COST_BYTES }, FLIP_NONE);

	_slave_range = *known;
	_slave_run = 1;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	const bool reading = _slave_wait(&_slave_reads);
	uint32_t wrong = 0;

	for (uint32_t round = 0; round < CD_ROUNDS; round++) {
		_fill(more, FLIP_ALL);
		wrong += _check(more, FLIP_ALL, "8M ~A, CD");
		_fill(more, FLIP_NONE);
		wrong += _check(more, FLIP_NONE, "8M A, CD");
	}
	probe_line("8M, the CD reading: wrong %lu", (unsigned long)wrong);
	probe_line("held %u s, the CD reading...", (unsigned int)HOLD_SECONDS);
	probe_show();
	_fields(HOLD_SECONDS * FIELDS_A_SECOND);
	probe_line(" wrong %lu", (unsigned long)_check(more, FLIP_NONE, "8M held"));

	_slave_run = 0;

	const bool ended = _slave_wait(&_slave_done);

	probe_line(" the 4M after it: wrong %lu", (unsigned long)_check(known, FLIP_NONE, "4M after CD"));
	_own_look("own after CD", false);
	probe_line("slave: %lu reads, 4M wrong %lu", (unsigned long)_slave_reads, (unsigned long)_slave_wrong);
	probe_line(" CD: other data %lu, error %ld%s", (unsigned long)_slave_cd_bad, (long)_slave_cd_error,
	    (reading && ended) ? "" : ", STUCK");
	_wrongs += _slave_wrong + _slave_cd_bad + ((_slave_cd_error != 0) ? 1 : 0) + ((reading && ended) ? 0 : 1);
}

// The heap when the program asks for the SAROO's RAM: a block larger than any RAM cartridge only beside one, and the
// cartridge's own blocks as always.
static bool
_heap(bool saroo, bool cartridge)
{
	const bool added = dram_cart_heap_saroo_add();
	uint32_t * const more = dram_cart_malloc(HEAP_BLOCK_MORE);
	bool ok = (added == saroo) && ((more != NULL) == saroo);

	if (more != NULL) {
		const range_t block = { (uint32_t)more | CPU_CACHE_THROUGH, HEAP_BLOCK_MORE };

		_fill(&block, FLIP_NONE);
		ok = ok && (_check(&block, FLIP_NONE, "heap") == 0);
		dram_cart_free(more);
	}

	void * const less = dram_cart_malloc(HEAP_BLOCK_LESS);

	ok = ok && ((less != NULL) == (cartridge || saroo));
	dram_cart_free(less);
	probe_line("heap: SAROO's %s, 6 MB block %s: %s", added ? "in" : "no", (more != NULL) ? "yes" : "no",
	    ok ? "ok" : "BAD");

	return ok;
}

static void __noreturn
_end(const char *verdict, uint16_t color)
{
	probe_line("%s", verdict);
	vdp2_scrn_back_color_set(PROBE_BACK_VRAM, (rgb1555_t){ .raw = color });
	probe_show();
	puts("probe: done");

	for (;;) {
		_fields(1);
	}
}

void
user_init(void)
{
	probe_video_init();
}

void
main(void)
{
	probe_begin(VERSION);

	dram_cart_init();

	const bool saroo = saroo_detect();
	void * const cartridge_area = dram_cart_area_get();
	const range_t cartridge = { (uint32_t)cartridge_area, dram_cart_size_get() };
	range_t known = cartridge;
	range_t more = { SAROO_RAM_ADDR, SAROO_RAM_SIZE };

	probe_line("SAROO ID %04X %s, control %04X", MEMORY_READ(16, SAROO_ID_ADDR), saroo ? "yes" : "no",
	    MEMORY_READ(16, SAROO_CTRL_ADDR));
	probe_line("RAM cartridge: %lu KB at %08lX", (unsigned long)(cartridge.bytes / KB), (unsigned long)cartridge.first);

	_cd_buffer = lwram_malloc(CD_BYTES);

	const int cd_error = cd_block_sectors_read(CD_FAD, _cd_buffer, CD_BYTES);

	_cd_sum = _cd_buffer_sum();
	if (cd_error != 0) {
		probe_line("the disc doesn't read: %d", cd_error);
		_wrongs++;
	}
	probe_show();

	// The library's answer, and nothing but it touches the 8 MB before this.
	const bool found = saroo_ram_init();
	void * const area = saroo_ram_area_get();
	const bool answers = (found == saroo) && (saroo_ram_size_get() == (found ? SAROO_RAM_SIZE : 0)) &&
	    (area == (found ? (void *)SAROO_RAM_ADDR : NULL));

	probe_line("saroo_ram: %s, %lu KB at %08lX", found ? "there" : "not there",
	    (unsigned long)(saroo_ram_size_get() / KB), (unsigned long)(uint32_t)area);
	probe_show();

	bool ok = answers;

#if KNOWN
	known.bytes /= 2;
	more = (range_t){ known.first + known.bytes, known.bytes };
	probe_line("KNOWN: 8M is the cartridge's upper half");
#endif

	if (cartridge.bytes != 0) {
		ok = _control(&known) && ok;
	} else {
		probe_line("control: no RAM cartridge to do it on");
	}
	probe_show();

	const bool test = (cartridge.bytes != 0) && (saroo || (KNOWN != 0));

	// With the SAROO's ID the test runs though the library's look failed: it says at which address.
	if (test) {
		_more_test(&known, &more);
	}
	ok = _heap(found, cartridge.bytes != 0) && ok;
	ok = ok && (_wrongs == 0);

	if (_first.where != NULL) {
		probe_line("1st: %s at %08lX", _first.where, (unsigned long)_first.address);
		probe_line(" want %08lX got %08lX", (unsigned long)_first.want, (unsigned long)_first.got);
		probe_line(" then %08lX, it is %08lX's", (unsigned long)_first.again, (unsigned long)_owner(_first.got));
	}
	if (!ok) {
		_end("FAIL", PROBE_BACK_BAD.raw);
	}
	if (!saroo && !test) {
		_end("NOT THERE: no SAROO in the slot", BACK_ABSENT.raw);
	}
	_end(test ? "PASS" : "FAIL: set the SAROO to a RAM cartridge", test ? PROBE_BACK_DONE.raw : PROBE_BACK_BAD.raw);
}
