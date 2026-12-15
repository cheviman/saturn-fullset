/**
 *    Name:         main.c
 *    Description:  The test program of #793: the master stops the slave while the slave holds one of the two locks
 *                  Janus takes with TAS.B, then the master takes it. The callback disc (#793's callback-list.c lock)
 *                  has the slave hold the lock while it scans the list for a free slot, and the atomic disc has the
 *                  slave hold it while the generic __atomic_store copies the object a byte at a time. Three stops:
 *                  the SSHOFF command (Janus sends SSHOFF, then SSHON; the slave comes back waiting for a notify),
 *                  the clock change (the boot ROM's routine stops the slave, Janus starts it again), and the control,
 *                  smpc_smc_sshoff_call alone, the stop as every path was before #793 with no lock given back, which
 *                  makes the take wait forever, so "done" never prints on a right run. sdk/tests/slave_stop_locks.py
 *                  reads what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

//ok, 15-12-2026
/* The discs (CMakeLists.txt) */
#define TEST_DISC_CALLBACK (1) /* the slave holds callback-list.c's lock */
#define TEST_DISC_ATOMIC   (2) /* the slave holds atomic.c's lock */

#ifndef TEST_DISC
#error "TEST_DISC is not set: CMakeLists.txt gives each disc one"
#endif

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
/* The longest line a disc prints */
#define LINE_SIZE (128)
/* The master's polls of the slave's flags before it gives up: far more than the slave takes to answer (as
 * sdk/tests/isr_race's WAIT_POLLS) */
#define WAIT_POLLS (0x00400000UL)
/* Callback disc: _spin turns after _slave_started before the stop, so the slave is past the take (a few instructions
 * into the add) and in its scan */
#define HOLD_DELAY (2000UL)

/* The callback disc. The add holds the lock while it reads every slot up to the free one, the last, through its
 * cache-through address: LIST_SLOTS reads, meant to last far longer than HOLD_DELAY and the SMPC command that stops
 * the slave. Whether the stop came inside the hold, the disc checks (inside) rather than counts on */
#define LIST_SLOTS (32768UL)

/* The atomic disc. The generic copy, a byte at a time, holds the lock BIG_BYTES bytes long; inside is checked the
 * same way */
#define BIG_BYTES (65536UL)
/* Every byte the slave stores; nonzero, so a byte still 0 was not stored yet */
#define PATTERN   (0xA5)

typedef struct big {
	uint8_t bytes[BIG_BYTES];
} big_t;

typedef struct stop_case {
	const char *name;
	void (*stop)(void);
} stop_case_t;

/* Shared between the master and the slave: uncached, as sdk/tests/isr_race's dual disc's, so neither cache keeps a
 * stale value */
static volatile uint32_t _slave_started __uncached;
static volatile uint32_t _slave_done __uncached;

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

/* The case's stop. sshoff and clock are Janus's paths, which give the locks back (#793): cpu_dual_comm_mode_set sends
 * SSHOFF and SSHON (the slave comes back waiting for a notify); the 352 family needs the other clock, and the boot
 * ROM's clock change routine stops the slave, which Janus starts again. control is SSHOFF alone, as every stop was
 * before #793: no lock given back, so its take waits for good, and it runs last */
static void
_stop_sshoff(void)
{
	cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_POLLING);
}

static void
_stop_clock(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_240);
}

static void
_stop_control(void)
{
	smpc_smc_sshoff_call();
}

static const stop_case_t _stop_cases[] = {
	{ "sshoff",  _stop_sshoff },
	{ "clock",   _stop_clock },
	{ "control", _stop_control }
};

#define STOP_CASE_COUNT (sizeof(_stop_cases) / sizeof(_stop_cases[0]))

#if TEST_DISC == TEST_DISC_CALLBACK
static callback_t _slots[LIST_SLOTS];
static callback_list_t _list;
static callback_handler_t _free_handler;

/* The master's wait between the slave's start and the stop */
static void
_spin(uint32_t turns)
{
	for (volatile uint32_t n = turns; n != 0; n--) {
	}
}

static void
_taken_handler(void *work)
{
	(void)work;
}

static void
_slave_handler(void *work)
{
	(void)work;
}

static void
_master_handler(void *work)
{
	(void)work;
}

static void
_slave_entry(void)
{
	_slave_started = 1;

	(void)callback_list_shared_callback_add(&_list, _slave_handler, NULL);

	_slave_done = 1;
}

static void
_stop_case(const stop_case_t *c)
{
	char line[LINE_SIZE];

	callback_list_init(&_list, _slots, LIST_SLOTS);

	for (uint32_t i = 0; i < LIST_SLOTS - 1; i++) {
		callback_shared_set(&_slots[i], _taken_handler, NULL);
	}

	_slave_started = 0;
	_slave_done = 0;

	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	uint32_t polls = 0;

	for (; polls < WAIT_POLLS; polls++) {
		if (_slave_started == 1) {
			break;
		}
	}

	_spin(HOLD_DELAY);

	c->stop();

	/* Inside the hold: the slave had started its add, never finished it, and never stored the last slot, which it
	 * would have taken at the hold's end */
	const volatile callback_t * const last = (const volatile callback_t *)(CPU_CACHE_THROUGH |
	    (uintptr_t)&_slots[LIST_SLOTS - 1]);
	const uint32_t inside = (_slave_started == 1) && (_slave_done == 0) && (last->handler == _free_handler);

	snprintf(line, sizeof(line), "stop %s inside=%lu polls=%lu\n", c->name, (unsigned long)inside,
	    (unsigned long)polls);
	_print(line);

	const callback_id_t id = callback_list_shared_callback_add(&_list, _master_handler, NULL);

	snprintf(line, sizeof(line), "taken %s id=%ld\n", c->name, (long)id);
	_print(line);
}
#elif TEST_DISC == TEST_DISC_ATOMIC
static big_t _big;
static big_t _src;
static big_t _copy;

static void
_slave_entry(void)
{
	_slave_started = 1;

	__atomic_store(&_big, &_src, __ATOMIC_SEQ_CST);

	_slave_done = 1;
}

static void
_stop_case(const stop_case_t *c)
{
	char line[LINE_SIZE];

	volatile uint8_t * const b = (volatile uint8_t *)(CPU_CACHE_THROUGH | (uintptr_t)_big.bytes);

	for (uint32_t i = 0; i < BIG_BYTES; i++) {
		b[i] = 0;
	}

	_slave_started = 0;
	_slave_done = 0;

	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	uint32_t polls = 0;

	for (; polls < WAIT_POLLS; polls++) {
		if (b[0] == PATTERN) {
			break;
		}
	}

	c->stop();

	/* Inside the hold: the copy had stored its first byte, so the slave had the lock, and not its last one */
	const uint32_t inside = (b[0] == PATTERN) && (_slave_done == 0) && (b[BIG_BYTES - 1] == 0);

	snprintf(line, sizeof(line), "stop %s inside=%lu polls=%lu\n", c->name, (unsigned long)inside,
	    (unsigned long)polls);
	_print(line);

	__atomic_load(&_big, &_copy, __ATOMIC_SEQ_CST);

	snprintf(line, sizeof(line), "taken %s first=%u last=%u\n", c->name, (unsigned)_copy.bytes[0],
	    (unsigned)_copy.bytes[BIG_BYTES - 1]);
	_print(line);
}
#else
#error "TEST_DISC is not one of the discs"
#endif

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

#if TEST_DISC == TEST_DISC_CALLBACK
	callback_t probe;

	callback_init(&probe);
	_free_handler = probe.handler;
#elif TEST_DISC == TEST_DISC_ATOMIC
	for (uint32_t i = 0; i < BIG_BYTES; i++) {
		_src.bytes[i] = PATTERN;
	}
#endif

	for (uint32_t i = 0; i < STOP_CASE_COUNT; i++) {
		_stop_case(&_stop_cases[i]);
	}

	_print("done\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp2_tvmd_display_set();
}
