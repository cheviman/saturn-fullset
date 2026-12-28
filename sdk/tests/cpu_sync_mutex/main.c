/**
 *    Name:         main.c
 *    Description:  The locks of cpu/sync.h with indexes the compiler knows and doesn't (#1121): which bytes of the lock
 *                  array each call really takes, and both SH-2s taking one lock by cpu_sync_mutex() to add to one
 *                  counter. The lines it sends on the SCI, judged by cpu_sync_mutex.py:
 *                  "cpu_sync_mutex probe <name> true <takes> <again> taken <indexes>" and
 *                  "cpu_sync_mutex race counter <n> turns <master> <slave> refused <master> <slave>".
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// The lock array: 256 bytes from 0x0B00 of work RAM-H (cpu/sync.h)
#define LOCKS		256
#define LOCK_ARRAY	0x00000B00

// The indexes the probes take, each probe's its own
#define LOCK_CONSTANT	7
#define LOCK_VARIABLE	20
#define LOCK_LOOP	40
#define LOCK_FIRST	60
#define LOCK_SECOND	70
#define LOCK_SPIN	80
#define LOOP_LOCKS	4

/* The race's lock. Read as an address, as the header did before #1121, it is byte 3 of the boot ROM: the low byte of
 * the reset's PC, zero, which tas.b always "takes" and a write never changes */
#define LOCK_RACE	3
#define RACE_TURNS	20000
// Cycles of work under the lock, between the counter's read and its write, and after it is given back
#define HELD_SPINS	16
#define FREE_SPINS	16
// Refused takes in one turn after which a CPU gives up: far more than the other holds the lock
#define GIVE_UP		100000
#define WAIT_POLLS	0x00400000

static volatile uint32_t _counter __uncached;
static volatile uint32_t _slave_started __uncached;
static volatile uint32_t _slave_done __uncached;
static volatile uint32_t _slave_turns __uncached;
static volatile uint32_t _slave_refused __uncached;

// Where the indexes come from, so that no probe knows its own
static volatile uint8_t _index;
static volatile uint32_t _sink;

static __noinline __attribute__ ((__noipa__)) void
_use(uint32_t value)
{
	_sink += value;
}

static __noinline __attribute__ ((__noipa__)) uint32_t
_probe_constant(cpu_sync_lock_t b __unused)
{
	return cpu_sync_mutex(LOCK_CONSTANT);
}

static __noinline __attribute__ ((__noipa__)) uint32_t
_probe_variable(cpu_sync_lock_t b)
{
	return cpu_sync_mutex(b);
}

static __noinline __attribute__ ((__noipa__)) uint32_t
_probe_loop(cpu_sync_lock_t b)
{
	uint32_t taken = 0;

	for (uint32_t i = 0; i < LOOP_LOCKS; i++) {
		taken += cpu_sync_mutex(b + i);
		_use(taken);
	}

	return taken;
}

static __noinline __attribute__ ((__noipa__)) uint32_t
_probe_two(cpu_sync_lock_t b)
{
	const uint32_t first = cpu_sync_mutex(b);
	const uint32_t second = cpu_sync_mutex(b + (LOCK_SECOND - LOCK_FIRST));

	return first + second;
}

// Only on locks that are free: a taken one is never given back, so there is no "again"
static __noinline __attribute__ ((__noipa__)) uint32_t
_probe_spin(cpu_sync_lock_t b)
{
	for (uint32_t i = 0; i < LOOP_LOCKS; i++) {
		cpu_sync_spinlock(b + i);
		_use(i);
	}

	return LOOP_LOCKS;
}

static void
_probe(const char *name, uint32_t (*probe)(cpu_sync_lock_t), uint8_t index, bool again)
{
	for (uint32_t i = 0; i < LOCKS; i++) {
		cpu_sync_mutex_clear(i);
	}

	_index = index;

	const uint32_t first = probe(_index);
	const uint32_t second = again ? probe(_index) : 0;

	(void)printf("cpu_sync_mutex probe %s true %lu %lu taken", name, (unsigned long)first, (unsigned long)second);

	for (uint32_t i = 0; i < LOCKS; i++) {
		if (MEMORY_READ(8, HWRAM_UNCACHED(LOCK_ARRAY + i)) != 0) {
			(void)printf(" %lu", (unsigned long)i);
		}
	}

	(void)printf("\n");
}

static void
_spin(uint32_t spins)
{
	for (volatile uint32_t i = spins; i != 0; i--) {
	}
}

/* One CPU's turns: the lock, the counter read and written apart, the lock back. Returns the turns done, fewer than
 * RACE_TURNS if the lock was never given */
static __noinline __attribute__ ((__noipa__)) uint32_t
_turns(cpu_sync_lock_t b, uint32_t *refused)
{
	uint32_t turn;

	for (turn = 0; turn < RACE_TURNS; turn++) {
		uint32_t tries = 0;

		while (!cpu_sync_mutex(b)) {
			(*refused)++;

			if (++tries == GIVE_UP) {
				return turn;
			}
		}

		const uint32_t counter = _counter;

		_spin(HELD_SPINS);
		_counter = counter + 1;

		cpu_sync_mutex_clear(b);
		_spin(FREE_SPINS);
	}

	return turn;
}

static void
_slave_entry(void)
{
	uint32_t refused = 0;

	_slave_started = 1;
	_slave_turns = _turns(_index, &refused);
	_slave_refused = refused;
	_slave_done = 1;
}

static void
_race(void)
{
	uint32_t refused = 0;
	uint32_t polls = 0;

	cpu_sync_mutex_clear(LOCK_RACE);
	_index = LOCK_RACE;

	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	while ((_slave_started == 0) && (polls < WAIT_POLLS)) {
		polls++;
	}

	const uint32_t turns = _turns(_index, &refused);

	polls = 0;

	while ((_slave_done == 0) && (polls < WAIT_POLLS)) {
		polls++;
	}

	(void)printf("cpu_sync_mutex race counter %lu turns %lu %lu refused %lu %lu\n", (unsigned long)_counter,
	    (unsigned long)turns, (unsigned long)_slave_turns, (unsigned long)refused, (unsigned long)_slave_refused);
}

int
main(void)
{
	_probe("constant", _probe_constant, 0, true);
	_probe("variable", _probe_variable, LOCK_VARIABLE, true);
	_probe("loop", _probe_loop, LOCK_LOOP, true);
	_probe("two", _probe_two, LOCK_FIRST, true);
	_probe("spin", _probe_spin, LOCK_SPIN, false);
	_race();
	(void)printf("cpu_sync_mutex done\n");

	for (;;) {
	}
}

void
user_init(void)
{
}
