/**
 *    Name:         main.c
 *    Description:  The cartridge read probe (#29), second version: with a RAM cartridge in the slot (a SAROO is a 4 MB
 *                  one by default), lays the cartridge's TLSF heap out as perf_meter_times_console's and reads it the
 *                  way tlsf_pool_walk does, each block's size word twice with the walker between, and reads the
 *                  heap's last word right after a read far away in the cartridge. Under each of three settings of
 *                  the SCU's ASR0, with the CD idle and with the slave reading the disc, it counts the reads that
 *                  came back wrong and those that gave the previous read's data. The same reads of a copy in low
 *                  work RAM are the control (their answer is known: none wrong), and a self-check with a wrong
 *                  answer planted must catch every read.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Why: perf_meter_times_console stopped on a console with a SAROO (folder "R-29 perfmeter 83546f0", 08-12-2026)
 *    in tlsf.c's "!block_is_last(block)": the walk read the heap's last size word (227FFFFCH) twice and got first a
 *    size, then 2, the word's right value. The SAROO serves the cartridge from SDRAM through an 8-byte line and, on a
 *    miss, pulls the A-bus WAIT low and keeps the previous read's data on the bus meanwhile (tpunix/SAROO
 *    FPGA/cachebus.v); 83546f08's ASR0 had CS0's external wait off. Version 0.1.0 (folder "A-29 cartreads
 *    0212134", 08-12-2026) read the whole cartridge word after word under the same three settings and found no read
 *    wrong in five reps: each of its misses was the next line of an open SDRAM row, with the drive idle. The crash's
 *    reads were not that: a jump of 4 MB to the last line, right below the area the SAROO's MCU shares
 *    (22800000H, its doc/), at a moment the MCU may have been busy. This version makes those reads.
 *
 *    Each rep takes the six conditions (three settings, CD idle or reading) in an order turned by one, so each takes
 *    every position once in six reps (CLAUDE.md's measurement method), and the screen gives each rep's count, to
 *    read the sign rep by rep.
 */

#include <janus.h>
#include <mm/dram_cart_heap.h>
#include <mm/lwram.h>
#include <mm/mm_stats.h>
#include <scu/map.h>
#include <stdbool.h>
#include <stdint.h>

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
// AT() takes numbers only: a computed row goes through the escape's own format.
#define ROW_AT			"\x1b[%lu;1H"
#define VERSION			"cart_reads 0.2.0 (#29)"

// The cartridge's ID byte, at the top of CS1: dram-cart/map.h's ID, a header private to libjanus, so its offset is
// repeated here.
#define CART_ID			0x00FFFFFFUL

// The three ASR0 settings, CS0 in bits 31-16 and CS1 in bits 15-0 (SCU User's Manual p.13, Figure 1.20; CS0's
// external wait is bit 28, item 4).
// 83546f08's dram_cart_init: libyaul's value, CS0's external wait off.
#define ASR0_WAIT_OFF		0x23301FF0UL
// dram-cart.c's DRAM_CART_ASR0 since #29: the same with CS0's external wait on.
#define ASR0_WAIT_ON		0x33301FF0UL
// The SAROO's own firmware's (tpunix/SAROO Firm_Saturn/crt0.S and game_load.c): both waits on, 8 waits a cycle.
#define ASR0_SAROO		0x38803880UL
#define SETTINGS		3

// Each setting with the CD idle and with the slave reading the disc.
#define CD_STATES		2
#define CONDITIONS		(SETTINGS * CD_STATES)
// Six reps: each condition takes each of the six positions once.
#define REPS			6

// What perf_meter_times_console takes from the cartridge (perf_meter_test.h's TEST_CART): the heap is laid out as
// it was when the console stopped, a used block, a free one to the end, and TLSF's last block.
#define CART_TEST_BYTES		54321UL
// The blocks the walk may meet: perf_meter's heap has two and the last block.
#define BLOCKS_MAX		4
// TLSF keeps a block's size in the word before the pointer it gives, with its two flags in bits 0 and 1
// (tlsf.c's block_header_t, block_size and block_is_last): the last block's size is 0.
#define TLSF_SIZE_WORD_OFFSET	4UL
#define TLSF_FLAGS		0x3UL
// A free block's first 8 bytes after its pointer are TLSF's next_free and prev_free (block_header_t): the far reads
// start after them.
#define TLSF_FREE_LINKS_BYTES	8UL
// The last block's first word, before its size word, is TLSF's prev_phys_block: the far reads end before it.
#define TLSF_LAST_PREV_BYTES	4UL

// The walk's reps in a condition: each reads every size word twice, as tlsf_pool_walk's loop guard and block_next
// do with the walker between.
#define WALK_ITERATIONS		100000UL
// The far reads in a condition: a word somewhere in the free block, then the heap's last size word twice. The
// step between them is a prime number of words, so the far words go round every SDRAM row and bank.
#define FAR_PAIRS		131072UL
#define FAR_STEP_WORDS		4099UL
// The far words' pattern: a different word at each address, bit 31 set so none is the last size word's (2).
#define PATTERN_MULTIPLIER	0x9E3779B1UL
#define PATTERN_MARK		0x80000000UL

// The slave reads these sectors of this disc over and over while the CD is reading: the program's own, from the
// data track's first FAD (cd_block_sectors_read() asserts FAD 150 or more).
#define CD_FAD			150UL
#define CD_SECTORS		32UL
#define CD_BYTES		(CD_SECTORS * CDFS_SECTOR_SIZE)
// How long the master waits for the slave's first sectors and for its last read to end, in fields: a drive's
// seek is under a second, and a SAROO reads about 7 times a 2x drive (#34's console run).
#define CD_WAIT_FIELDS		300UL

// The control: the same reads in low work RAM, whose reads are known to come back as written. The heap's words
// keep their offsets from the cartridge's start; the last one goes to the buffer's end.
#define CONTROL_BYTES		0x40000UL
// The self-check: the control's reads against a wrong answer, so that every read must be counted wrong.
#define SELF_CHECK_ITERATIONS	100UL
#define SELF_CHECK_PAIRS	100UL
#define SELF_CHECK_FLIP		0x1UL

// A count on the rep table: 4 digits, so a row fits the screen's 40 columns (9999 means that many or more).
#define REP_CELL_MAX		9999UL

#define ROW_SELF_CHECK		5
#define ROW_TABLE		6
#define ROW_REPS		(ROW_TABLE + 2)
#define ROW_TOTALS		(ROW_REPS + REPS)
#define ROW_READS		(ROW_TOTALS + CONDITIONS + 3)
#define ROW_CD			(ROW_READS + 1)
#define ROW_FIRST		(ROW_CD + 1)
#define ROW_STATUS		27

typedef struct layout {
	uint32_t words;
	volatile uint32_t *word[BLOCKS_MAX + 1];
	uint32_t expected[BLOCKS_MAX + 1];
	volatile uint32_t *far;
	uint32_t far_words;
} layout_t;

typedef struct tally {
	uint32_t walk_reads;
	uint32_t far_reads;
	uint32_t guard;
	uint32_t again;
	uint32_t far;
	uint32_t stale;
} tally_t;

typedef struct first_wrong {
	bool found;
	uint32_t condition;
	const char *kind;
	uintptr_t address;
	uint32_t expected;
	uint32_t got;
	uint32_t previous;
} first_wrong_t;

static const uint32_t _settings[SETTINGS] = { ASR0_WAIT_OFF, ASR0_WAIT_ON, ASR0_SAROO };
static const char * const _setting_names[SETTINGS] = { "off", "on", "SAROO" };

static tally_t _totals[CONDITIONS];
static tally_t _control[CD_STATES];
static uint32_t _rep_wrong[REPS][CONDITIONS + CD_STATES];
static first_wrong_t _first;
static uint32_t _condition;

static uint32_t _cd_sectors_state[CD_STATES];

static volatile uint32_t _cd_run __uncached;
static volatile uint32_t _cd_done __uncached;
static volatile uint32_t _cd_sectors __uncached;
static volatile int32_t _cd_error __uncached;
static void *_cd_buffer;

// What perf_meter's walker does between the two reads: a call that writes high work RAM.
static volatile uint32_t _walker_sum;
static volatile uint32_t _walker_count;

static mm_stats_walk_entry_t _blocks[BLOCKS_MAX];
static uint32_t _block_count;

static uint32_t
_wrong(const tally_t *t)
{
	return t->guard + t->again + t->far;
}

static void __noinline
_walker(uint32_t size_word)
{
	_walker_sum += size_word & ~TLSF_FLAGS;
	_walker_count++;
}

// A wrong read is stale when it is the previous read's word, or its upper half is the previous read's lower half:
// the A-bus is 16 bits wide, and a SAROO late on the first half gives the bus's last half-word.
static bool
_stale(uint32_t got, uint32_t previous)
{
	return (got == previous) || ((got >> 16) == (previous & 0xFFFFUL));
}

static void
_note(const char *kind, volatile uint32_t *address, uint32_t expected, uint32_t got, uint32_t previous)
{
	if (_first.found) {
		return;
	}

	_first.found = true;
	_first.condition = _condition;
	_first.kind = kind;
	_first.address = (uintptr_t)address;
	_first.expected = expected;
	_first.got = got;
	_first.previous = previous;
}

// tlsf_pool_walk's reads: each size word by the loop's guard, then by block_next after the walker.
static void
_walk(const layout_t *l, uint32_t iterations, tally_t *t, bool note)
{
	uint32_t previous = 0;

	for (uint32_t i = 0; i < iterations; i++) {
		for (uint32_t k = 0; k < l->words; k++) {
			volatile uint32_t * const w = l->word[k];
			const uint32_t guard = *w;

			_walker(guard);

			const uint32_t again = *w;

			t->walk_reads += 2;
			if (guard != l->expected[k]) {
				t->guard++;
				if (_stale(guard, previous)) {
					t->stale++;
				}
				if (note) {
					_note("guard", w, l->expected[k], guard, previous);
				}
			}
			if (again != l->expected[k]) {
				t->again++;
				if (_stale(again, guard)) {
					t->stale++;
				}
				if (note) {
					_note("again", w, l->expected[k], again, guard);
				}
			}

			previous = again;
		}
	}
}

// A word far away in the free block, then the last size word twice.
static void
_far(const layout_t *l, uint32_t pairs, tally_t *t, bool note)
{
	volatile uint32_t * const last = l->word[l->words - 1];
	const uint32_t expected = l->expected[l->words - 1];

	for (uint32_t p = 0; p < pairs; p++) {
		const uint32_t far = l->far[(p * FAR_STEP_WORDS) % l->far_words];
		const uint32_t first = *last;
		const uint32_t second = *last;

		t->far_reads += 2;
		if (first != expected) {
			t->far++;
			if (_stale(first, far)) {
				t->stale++;
			}
			if (note) {
				_note("far 1st", last, expected, first, far);
			}
		}
		if (second != expected) {
			t->far++;
			if (_stale(second, first)) {
				t->stale++;
			}
			if (note) {
				_note("far 2nd", last, expected, second, first);
			}
		}
	}
}

static void
_pattern_fill(volatile uint32_t *far, uint32_t words)
{
	for (uint32_t i = 0; i < words; i++) {
		far[i] = (i * PATTERN_MULTIPLIER) | PATTERN_MARK;
	}
}

static void
_block_collect(const mm_stats_walk_entry_t *entry)
{
	if ((entry->pool_type == MM_STATS_TYPE_DRAM_CART) && (_block_count < BLOCKS_MAX)) {
		_blocks[_block_count] = *entry;
		_block_count++;
	}
}

static void
_cd_entry(void)
{
	while (_cd_run != 0) {
		const int ret = cd_block_sectors_read(CD_FAD, _cd_buffer, CD_BYTES);

		if (ret != 0) {
			_cd_error = ret;
			break;
		}
		_cd_sectors += CD_SECTORS;
	}

	_cd_done = 1;
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_stop(void)
{
	_screen_show();
	while (true) {
	}
}

static bool
_fields_wait(volatile uint32_t *value, uint32_t until_not)
{
	for (uint32_t f = 0; f < CD_WAIT_FIELDS; f++) {
		if (*value != until_not) {
			return true;
		}
		vdp2_sync();
		vdp2_sync_wait();
	}

	return (*value != until_not);
}

static void
_cd_start(void)
{
	_cd_done = 0;
	_cd_sectors = 0;
	_cd_run = 1;
	cpu_dual_slave_notify();

	if (!_fields_wait(&_cd_sectors, 0)) {
		dbgio_printf(ROW_AT "the slave read no sector (error %ld)   ", (unsigned long)ROW_STATUS,
		    (long)_cd_error);
		_stop();
	}
}

static uint32_t
_cd_stop(void)
{
	_cd_run = 0;
	if (!_fields_wait(&_cd_done, 0)) {
		dbgio_printf(ROW_AT "the slave's read didn't end           ", (unsigned long)ROW_STATUS);
		_stop();
	}

	return _cd_sectors;
}

static void
_condition_name(uint32_t c, char *out)
{
	const char *setting = _setting_names[c % SETTINGS];
	const char *cd = ((c / SETTINGS) == 0) ? "" : " CD";
	uint32_t n = 0;

	while (*setting != '\0') {
		out[n++] = *setting++;
	}
	while (*cd != '\0') {
		out[n++] = *cd++;
	}
	out[n] = '\0';
}

static unsigned long
_cell(uint32_t n)
{
	return (n > REP_CELL_MAX) ? REP_CELL_MAX : n;
}

static void
_table_show(uint32_t reps_done)
{
	char name[16];

	dbgio_printf(AT(6, 1) "  --- CD idle ---  --- CD read ---");
	dbgio_printf(AT(7, 1) "rp  off   on  SAR  off   on  SAR  ctl");
	for (uint32_t rep = 0; rep < reps_done; rep++) {
		const uint32_t * const r = _rep_wrong[rep];

		dbgio_printf(ROW_AT "%2lu %4lu %4lu %4lu %4lu %4lu %4lu %4lu", (unsigned long)(ROW_REPS + rep),
		    (unsigned long)(rep + 1), _cell(r[0]), _cell(r[1]), _cell(r[2]), _cell(r[3]), _cell(r[4]), _cell(r[5]),
		    _cell(r[CONDITIONS] + r[CONDITIONS + 1]));
	}

	dbgio_printf(ROW_AT "ASR0      guard  again    far  stale", (unsigned long)ROW_TOTALS);
	for (uint32_t c = 0; c < CONDITIONS; c++) {
		_condition_name(c, name);
		dbgio_printf(ROW_AT "%-8s %6lu %6lu %6lu %6lu", (unsigned long)(ROW_TOTALS + 1 + c), name,
		    (unsigned long)_totals[c].guard, (unsigned long)_totals[c].again, (unsigned long)_totals[c].far,
		    (unsigned long)_totals[c].stale);
	}
	for (uint32_t s = 0; s < CD_STATES; s++) {
		dbgio_printf(ROW_AT "%-8s %6lu %6lu %6lu %6lu", (unsigned long)(ROW_TOTALS + 1 + CONDITIONS + s),
		    (s == 0) ? "ctl" : "ctl CD", (unsigned long)_control[s].guard, (unsigned long)_control[s].again,
		    (unsigned long)_control[s].far, (unsigned long)_control[s].stale);
	}

	dbgio_printf(ROW_AT "reads each: walk %lu, far %lu", (unsigned long)ROW_READS,
	    (unsigned long)_totals[0].walk_reads, (unsigned long)_totals[0].far_reads);
	dbgio_printf(ROW_AT "CD sectors: reading %lu, idle %lu", (unsigned long)ROW_CD,
	    (unsigned long)_cd_sectors_state[1], (unsigned long)_cd_sectors_state[0]);

	if (_first.found) {
		_condition_name(_first.condition, name);
		dbgio_printf(ROW_AT "1st: %s %s at %08lX", (unsigned long)ROW_FIRST, name, _first.kind,
		    (unsigned long)_first.address);
		dbgio_printf(ROW_AT "want %08lX got %08lX was %08lX", (unsigned long)(ROW_FIRST + 1),
		    (unsigned long)_first.expected, (unsigned long)_first.got, (unsigned long)_first.previous);
	}
}

// The cartridge's heap, laid out as perf_meter's, and the words its walk reads: the library's ASR0 (wait on) reads
// them three times, and they must agree and be TLSF's.
static bool
_cart_layout(layout_t *l, uintptr_t base, size_t size)
{
	if (dram_cart_malloc(CART_TEST_BYTES) == NULL) {
		dbgio_printf(AT(3, 1) "dram_cart_malloc gave NULL");
		return false;
	}

	_block_count = 0;
	mm_stats_walk(_block_collect, NULL);

	if (_block_count == 0) {
		dbgio_printf(AT(3, 1) "the cartridge's heap has no block");
		return false;
	}

	l->words = _block_count + 1;
	for (uint32_t k = 0; k < _block_count; k++) {
		l->word[k] = (volatile uint32_t *)(_blocks[k].address - TLSF_SIZE_WORD_OFFSET);
	}
	const mm_stats_walk_entry_t * const last = &_blocks[_block_count - 1];
	l->word[_block_count] = (volatile uint32_t *)(last->address + last->size);

	for (uint32_t k = 0; k < l->words; k++) {
		const uint32_t a = *l->word[k];
		const uint32_t b = *l->word[k];
		const uint32_t c = *l->word[k];
		const uint32_t size_expected = (k < _block_count) ? _blocks[k].size : 0;

		if ((a != b) || (b != c) || ((a & ~TLSF_FLAGS) != size_expected)) {
			dbgio_printf(AT(3, 1) "word %lu at %08lX: %08lX %08lX %08lX", (unsigned long)k,
			    (unsigned long)(uintptr_t)l->word[k], (unsigned long)a, (unsigned long)b, (unsigned long)c);
			return false;
		}
		l->expected[k] = a;
	}

	// The last size word must be the cartridge's last word, as the crash's was.
	if ((uintptr_t)l->word[l->words - 1] != (base + size - sizeof(uint32_t))) {
		dbgio_printf(AT(3, 1) "last size word at %08lX", (unsigned long)(uintptr_t)l->word[l->words - 1]);
		return false;
	}

	// The far words: the free block's bytes, after its links and before the last block.
	const uintptr_t far_start = last->address + TLSF_FREE_LINKS_BYTES;
	const uintptr_t far_end = (uintptr_t)l->word[l->words - 1] - TLSF_LAST_PREV_BYTES;

	if (last->used || (far_end <= far_start)) {
		dbgio_printf(AT(3, 1) "the heap's last block isn't free");
		return false;
	}
	l->far = (volatile uint32_t *)far_start;
	l->far_words = (far_end - far_start) / sizeof(uint32_t);
	_pattern_fill(l->far, l->far_words);

	return true;
}

// The control: the same words at the same offsets from a low work RAM buffer's start, the last at its end.
static void
_control_layout(layout_t *control, const layout_t *cart, uintptr_t cart_base, uintptr_t buffer)
{
	control->words = cart->words;
	for (uint32_t k = 0; k + 1 < cart->words; k++) {
		control->word[k] = (volatile uint32_t *)(buffer + ((uintptr_t)cart->word[k] - cart_base));
	}
	control->word[cart->words - 1] = (volatile uint32_t *)(buffer + CONTROL_BYTES - sizeof(uint32_t));

	const uintptr_t far_start = (uintptr_t)control->word[cart->words - 2] + sizeof(uint32_t) +
	    TLSF_FREE_LINKS_BYTES;
	const uintptr_t far_end = (uintptr_t)control->word[cart->words - 1] - TLSF_LAST_PREV_BYTES;

	control->far = (volatile uint32_t *)far_start;
	control->far_words = (far_end - far_start) / sizeof(uint32_t);
	_pattern_fill(control->far, control->far_words);

	for (uint32_t k = 0; k < cart->words; k++) {
		control->expected[k] = cart->expected[k];
		*control->word[k] = cart->expected[k];
	}
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf(CLEAR AT(1, 1) VERSION);

	dram_cart_init();
	const size_t size = dram_cart_size_get();
	void * const area = dram_cart_area_get();
	const uintptr_t base = (uintptr_t)area;
	// The ID byte as the cartridge answers it, whatever dram_cart_init made of it.
	const uint8_t id = MEMORY_READ(8, CS1(CART_ID));

	dbgio_printf(AT(2, 1) "ID %02lX, %lu bytes at %08lX", (unsigned long)id, (unsigned long)size,
	    (unsigned long)base);

	if (size == 0) {
		dbgio_printf(AT(4, 1) "no RAM cartridge: nothing to read");
		_stop();
	}

	static layout_t cart;
	static layout_t control;

	if (!_cart_layout(&cart, base, size)) {
		_stop();
	}

	void * const control_buffer = lwram_malloc(CONTROL_BYTES);
	_cd_buffer = lwram_malloc(CD_BYTES);

	if ((control_buffer == NULL) || (_cd_buffer == NULL)) {
		dbgio_printf(AT(4, 1) "no low work RAM for the control");
		_stop();
	}

	_control_layout(&control, &cart, base, CPU_CACHE_THROUGH | (uintptr_t)control_buffer);

	dbgio_printf(AT(3, 1) "words");
	for (uint32_t k = 0; k < cart.words; k++) {
		dbgio_printf(" %08lX", (unsigned long)(uintptr_t)cart.word[k]);
	}
	dbgio_printf(AT(4, 1) "are  ");
	for (uint32_t k = 0; k < cart.words; k++) {
		dbgio_printf(" %08lX", (unsigned long)cart.expected[k]);
	}

	// The self-check: the control's words against a wrong answer; every read must be counted.
	tally_t check = { 0 };
	layout_t wrong = control;

	for (uint32_t k = 0; k < wrong.words; k++) {
		wrong.expected[k] ^= SELF_CHECK_FLIP;
	}
	_walk(&wrong, SELF_CHECK_ITERATIONS, &check, false);
	_far(&wrong, SELF_CHECK_PAIRS, &check, false);

	const uint32_t check_reads = check.walk_reads + check.far_reads;
	const uint32_t check_found = _wrong(&check);

	dbgio_printf(ROW_AT "self-check: %lu of %lu reads caught", (unsigned long)ROW_SELF_CHECK,
	    (unsigned long)check_found, (unsigned long)check_reads);
	if (check_found != check_reads) {
		dbgio_printf(ROW_AT "SELF-CHECK FAILED", (unsigned long)ROW_STATUS);
		_stop();
	}

	if (cd_block_init() != 0) {
		dbgio_printf(ROW_AT "cd_block_init failed", (unsigned long)ROW_STATUS);
		_stop();
	}
	cpu_dual_slave_set(_cd_entry);

	for (uint32_t rep = 0; rep < REPS; rep++) {
		for (uint32_t k = 0; k < CONDITIONS; k++) {
			const uint32_t c = (rep + k) % CONDITIONS;
			const uint32_t cd = c / SETTINGS;
			char name[16];

			_condition_name(c, name);
			dbgio_printf(ROW_AT "rep %lu of %lu: %-8s          ", (unsigned long)ROW_STATUS,
			    (unsigned long)(rep + 1), (unsigned long)REPS, name);
			_screen_show();

			if (cd != 0) {
				_cd_start();
			}

			tally_t t = { 0 };

			_condition = c;
			MEMORY_WRITE(32, SCU(ASR0), _settings[c % SETTINGS]);
			_walk(&cart, WALK_ITERATIONS, &t, true);
			_far(&cart, FAR_PAIRS, &t, true);
			MEMORY_WRITE(32, SCU(ASR0), ASR0_WAIT_ON);

			if (cd != 0) {
				_cd_sectors_state[cd] += _cd_stop();
			}

			_rep_wrong[rep][c] = _wrong(&t);
			_totals[c].walk_reads += t.walk_reads;
			_totals[c].far_reads += t.far_reads;
			_totals[c].guard += t.guard;
			_totals[c].again += t.again;
			_totals[c].far += t.far;
			_totals[c].stale += t.stale;
		}

		for (uint32_t cd = 0; cd < CD_STATES; cd++) {
			if (cd != 0) {
				_cd_start();
			}

			tally_t t = { 0 };

			_walk(&control, WALK_ITERATIONS, &t, false);
			_far(&control, FAR_PAIRS, &t, false);

			if (cd != 0) {
				_cd_sectors_state[cd] += _cd_stop();
			}

			_rep_wrong[rep][CONDITIONS + cd] = _wrong(&t);
			_control[cd].walk_reads += t.walk_reads;
			_control[cd].far_reads += t.far_reads;
			_control[cd].guard += t.guard;
			_control[cd].again += t.again;
			_control[cd].far += t.far;
			_control[cd].stale += t.stale;
		}

		_table_show(rep + 1);
		_screen_show();
	}

	dbgio_printf(ROW_AT "complete                          ", (unsigned long)ROW_STATUS);
	_screen_show();

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
