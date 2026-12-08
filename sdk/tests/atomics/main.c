/**
 *    Name:         main.c
 *    Description:  C11's atomics on Janus (#497): what each of libjanus's __atomic and __sync functions gives, an
 *                  atomic_fetch_add raced against an interrupt of the same CPU, and one raced against the other CPU,
 *                  printed through stdout (the master's SCI), which atomics.py checks. ATOMICS_CONTROL builds the
 *                  two races with an __atomic_fetch_add_4 that protects nothing.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The cases' wanted values are C11's (7.17.7) for the operation, worked out by hand at each case. The races
 *    need no reference value: every add is counted by the side that made it, so the counter must end at the sum,
 *    and a read-modify-write that the other side broke into loses an add.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

// The adds each side of a race makes. A plain read, add and write is three instructions, of the ten or so that a
// loop of calls takes: an interrupt every FRT_INTERVAL ticks (FRT_INTERVAL x 8 cycles, CPU_FRT_CLOCK_DIV_8) lands
// in that window often enough, over these adds, that the control loses some (atomics.py --control plain).
#define RACE_ADDS		200000UL
#define FRT_INTERVAL		50

// The master's polls of the slave's flags before it gives up, as tests/cpu_dual_entry's: far more than the slave
// takes to answer.
#define WAIT_POLLS		0x00400000UL

#ifndef ATOMICS_CONTROL
// One case: its name, what the operation gave and what C11 says it gives. The values reach _case's uint64_t by the
// call's own conversion: a cast of a call's result is a -Wbad-function-cast warning, which -Werror stops.
#define CASE(name, got, want)	_case(name, got, want)

static unsigned int _cases;

static void
_case(const char *name, uint64_t got, uint64_t want)
{
	printf("case %s 0x%08lx%08lx 0x%08lx%08lx\n", name,
	    (unsigned long)(got >> 32), (unsigned long)(got & 0xFFFFFFFFUL),
	    (unsigned long)(want >> 32), (unsigned long)(want & 0xFFFFFFFFUL));
	_cases++;
}

// The functions of one size, from a value whose add carries out of the size: one that worked on a wider object
// gives a value the size can't hold. The wanted values are the size's own arithmetic, done here by hand.
#define SIZE_CASES(T, tag, init, add, add_sum, mask, and_res, or_res, xor_res, nand_res, other)                \
	do {                                                                                                   \
		static _Atomic T a;                                                                            \
		atomic_store(&a, (T)(init));                                                                   \
		CASE(tag " load", atomic_load(&a), (init));                                                    \
		CASE(tag " fetch_add", atomic_fetch_add(&a, (T)(add)), (init));                                \
		CASE(tag " fetch_add's sum", atomic_load(&a), (add_sum));                                      \
		CASE(tag " fetch_sub", atomic_fetch_sub(&a, (T)(add)), (add_sum));                             \
		CASE(tag " fetch_sub's difference", atomic_load(&a), (init));                                  \
		CASE(tag " fetch_and", atomic_fetch_and(&a, (T)(mask)), (init));                               \
		CASE(tag " fetch_and's result", atomic_load(&a), (and_res));                                   \
		atomic_store(&a, (T)(init));                                                                   \
		CASE(tag " fetch_or", atomic_fetch_or(&a, (T)(mask)), (init));                                 \
		CASE(tag " fetch_or's result", atomic_load(&a), (or_res));                                     \
		atomic_store(&a, (T)(init));                                                                   \
		CASE(tag " fetch_xor", atomic_fetch_xor(&a, (T)(mask)), (init));                               \
		CASE(tag " fetch_xor's result", atomic_load(&a), (xor_res));                                   \
		atomic_store(&a, (T)(init));                                                                   \
		CASE(tag " fetch_nand", __atomic_fetch_nand(&a, (T)(mask), __ATOMIC_SEQ_CST), (init));         \
		CASE(tag " fetch_nand's result", atomic_load(&a), (nand_res));                                 \
		atomic_store(&a, (T)(init));                                                                   \
		CASE(tag " exchange", atomic_exchange(&a, (T)(other)), (init));                                \
		CASE(tag " exchange's value", atomic_load(&a), (other));                                       \
		T expected = (T)(other);                                                                       \
		CASE(tag " compare_exchange equal", atomic_compare_exchange_strong(&a, &expected, (T)(init)),  \
		    true);                                                                                     \
		CASE(tag " compare_exchange equal's value", atomic_load(&a), (init));                          \
		expected = (T)(other);                                                                         \
		CASE(tag " compare_exchange unequal", atomic_compare_exchange_strong(&a, &expected,            \
		    (T)(add)), false);                                                                         \
		CASE(tag " compare_exchange unequal's expected", expected, (init));                            \
		CASE(tag " compare_exchange unequal's value", atomic_load(&a), (init));                        \
	} while (false)

// A structure no size of GCC's own fits (12 bytes): the generic functions.
struct triple {
	uint32_t x[3];
};

static void
_values(void)
{
	SIZE_CASES(uint8_t, "1", 0xFE, 3, 0x01, 0x0F, 0x0E, 0xFF, 0xF1, 0xF1, 0x5A);
	SIZE_CASES(uint16_t, "2", 0xFFFE, 3, 0x0001, 0x0F0F, 0x0F0E, 0xFFFF, 0xF0F1, 0xF0F1, 0x5AA5);
	SIZE_CASES(uint32_t, "4", 0xFFFFFFFEUL, 3, 0x00000001UL, 0x0F0F0F0FUL, 0x0F0F0F0EUL, 0xFFFFFFFFUL,
	    0xF0F0F0F1UL, 0xF0F0F0F1UL, 0x5AA55AA5UL);
	// The 8-byte add carries from the low word into the high one.
	SIZE_CASES(uint64_t, "8", 0x00000000FFFFFFFEULL, 3, 0x0000000100000001ULL, 0x0F0F0F0F0F0F0F0FULL,
	    0x000000000F0F0F0EULL, 0x0F0F0F0FFFFFFFFFULL, 0x0F0F0F0FF0F0F0F1ULL, 0xFFFFFFFFF0F0F0F1ULL,
	    0x5AA55AA55AA55AA5ULL);

	static _Atomic struct triple t;
	const struct triple one = { { 1, 2, 3 } };
	const struct triple two = { { 4, 5, 6 } };

	atomic_store(&t, one);
	struct triple got = atomic_load(&t);
	CASE("12 load", memcmp(&got, &one, sizeof(got)) == 0, true);
	got = atomic_exchange(&t, two);
	CASE("12 exchange", memcmp(&got, &one, sizeof(got)) == 0, true);
	got = atomic_load(&t);
	CASE("12 exchange's value", memcmp(&got, &two, sizeof(got)) == 0, true);
	struct triple expected = one;
	CASE("12 compare_exchange unequal", atomic_compare_exchange_strong(&t, &expected, one), false);
	CASE("12 compare_exchange unequal's expected", memcmp(&expected, &two, sizeof(expected)) == 0, true);
	CASE("12 compare_exchange equal", atomic_compare_exchange_strong(&t, &expected, one), true);
	got = atomic_load(&t);
	CASE("12 compare_exchange equal's value", memcmp(&got, &one, sizeof(got)) == 0, true);

	// atomic_flag: clear, then set, then set again, then cleared (7.17.8).
	static atomic_flag flag = ATOMIC_FLAG_INIT;
	CASE("flag test_and_set clear", atomic_flag_test_and_set(&flag), false);
	CASE("flag test_and_set set", atomic_flag_test_and_set(&flag), true);
	atomic_flag_clear(&flag);
	CASE("flag test_and_set cleared", atomic_flag_test_and_set(&flag), false);

	// GCC's __sync builtins, which reach the same functions.
	static uint32_t s = 10;
	CASE("sync fetch_and_add", __sync_fetch_and_add(&s, 5), 10);
	CASE("sync add_and_fetch", __sync_add_and_fetch(&s, 5), 20);
	CASE("sync val_compare_and_swap", __sync_val_compare_and_swap(&s, 20, 7), 20);
	CASE("sync bool_compare_and_swap", __sync_bool_compare_and_swap(&s, 20, 9), false);
	CASE("sync lock_test_and_set", __sync_lock_test_and_set(&s, 1), 7);
	__sync_lock_release(&s);
	CASE("sync lock_release", s, 0);

	// Every read-modify-write takes a lock: lock-free for no size (atomic.c).
	static _Atomic uint64_t wide;
	CASE("8 is_lock_free", atomic_is_lock_free(&wide), false);

	printf("cases %u\n", _cases);
}
#else
// The control: an __atomic_fetch_add_4 that is a plain read, add and write, with nothing to keep an interrupt or the
// other CPU out, which the program's definition puts in place of libjanus's. Only the races are built: the cases call
// atomic.c's other functions, whose file holds libjanus's __atomic_fetch_add_4 too. __used, as atomic.c's.
__used unsigned int
__atomic_fetch_add_4(volatile void *p, unsigned int v, int order __unused)
{
	volatile unsigned int * const object = p;
	const unsigned int old = *object;

	*object = old + v;

	return old;
}
#endif /* !ATOMICS_CONTROL */

// The race against an interrupt: the master's loop and the FRT's compare match A handler add to the same counter.
static _Atomic uint32_t _irq_counter;
static volatile uint32_t _irq_adds;

static void
_frt_oca(void)
{
	// The match doesn't clear the FRT: put it back to 0 for the next one, FRT_INTERVAL ticks on.
	cpu_frt_count_set(0);
	atomic_fetch_add(&_irq_counter, 1);
	_irq_adds++;
}

static void
_race_interrupt(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_oca_set(FRT_INTERVAL, _frt_oca);
	cpu_frt_count_set(0);

	for (uint32_t i = 0; i < RACE_ADDS; i++) {
		atomic_fetch_add(&_irq_counter, 1);
	}

	cpu_frt_oca_clear();

	printf("irq %lu %lu %lu\n", (unsigned long)RACE_ADDS, (unsigned long)_irq_adds,
	    (unsigned long)atomic_load(&_irq_counter));
}

// The race against the other CPU: both add to a counter in the cache-through partition (atomic.c: an object both
// CPUs use is one they reach uncached), and only the slave writes its progress, which the master reads before and
// after its own adds to show the two ran at the same time.
static _Atomic uint32_t _cpu_counter __uncached;
static volatile uint32_t _slave_progress __uncached;
static volatile uint32_t _slave_started __uncached;
static volatile uint32_t _slave_done __uncached;

static void
_slave_entry(void)
{
	_slave_started = 1;

	for (uint32_t i = 0; i < RACE_ADDS; i++) {
		atomic_fetch_add(&_cpu_counter, 1);
		_slave_progress = i + 1;
	}

	_slave_done = 1;
}

static void
_race_cpus(void)
{
	uint32_t poll = 0;

	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	while ((_slave_started == 0) && (poll < WAIT_POLLS)) {
		poll++;
	}

	const uint32_t progress_before = _slave_progress;

	for (uint32_t i = 0; i < RACE_ADDS; i++) {
		atomic_fetch_add(&_cpu_counter, 1);
	}

	const uint32_t progress_after = _slave_progress;

	poll = 0;
	while ((_slave_done == 0) && (poll < WAIT_POLLS)) {
		poll++;
	}

	printf("cpus %lu %lu %lu %lu %lu\n", (unsigned long)RACE_ADDS, (unsigned long)_slave_progress,
	    (unsigned long)atomic_load(&_cpu_counter), (unsigned long)progress_before,
	    (unsigned long)progress_after);
}

int
main(void)
{
#ifndef ATOMICS_CONTROL
	_values();
#endif /* !ATOMICS_CONTROL */
	_race_interrupt();
	_race_cpus();

	printf("atomics: done\n");

	return 0;
}
