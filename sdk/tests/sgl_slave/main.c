/**
 *    Name:         main.c
 *    Description:  slSlaveFunc's test (#561): the functions run on the slave with their argument, in the order given,
 *                  the call returning before a long one ends and slSynch after it; the lines go out over the SCI and
 *                  sdk/tests/sgl_slave.py checks them against spec/sgl/system.md's slSlaveFunc
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What the functions write goes through the cache-through partition (cpu/cache.h's CPU_CACHE_THROUGH): neither
 *    SH-2's cache sees the other's writes (SH7604 hardware manual 8.5.3, p. 227), and system.md's runs wrote what they
 *    read in uncached memory too. Which CPU runs a function is BCR1's bit 15 (cpu_dual_executor_get), as system.md's
 *    runs read it.
 *
 *    SGL_SLAVE_CONTROL calls each function on the master instead of through slSlaveFunc: the executor's line and the
 *    long function's must fail, the order's pass.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

/* system.md's runs: the argument 1234H; three calls with 1, 2 and 3; a loop of 200000 turns. */
#define SLAVE_ARG		0x1234
#define ORDER_CALLS		3
#define LONG_TURNS		200000

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits; sgl_system's main.c names it so too, as libsgl's
 * headers leave SGL's mode macros out). */
#define TEST_TV_320X224		0x0000
#define UNCACHED(p)		((volatile __typeof__(*(p)) *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

static uint32_t _executor;
static uint32_t _arg;
static uint32_t _order[ORDER_CALLS];
static uint32_t _order_count;
static uint32_t _long_done;

#ifdef SGL_SLAVE_CONTROL
#define SLAVE_CALL(function, work)	(function)(work)
#else
#define SLAVE_CALL(function, work)	slSlaveFunc((function), (work))
#endif

static void
_where(void *work)
{
	const cpu_which_t which = cpu_dual_executor_get();

	*UNCACHED(&_executor) = (uint32_t)which;
	*UNCACHED(&_arg) = (uint32_t)(uintptr_t)work;
}

static void
_append(void *work)
{
	const uint32_t k = *UNCACHED(&_order_count);

	if (k < ORDER_CALLS) {
		UNCACHED(_order)[k] = (uint32_t)(uintptr_t)work;
	}
	*UNCACHED(&_order_count) = k + 1;
}

static void
_long(void *work __unused)
{
	volatile uint32_t turns = 0;

	while (turns < LONG_TURNS) {
		turns++;
	}
	*UNCACHED(&_long_done) = 1;
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);

	SLAVE_CALL(_where, (void *)(uintptr_t)SLAVE_ARG);
	slSynch();
	const cpu_which_t master = cpu_dual_executor_get();

	printf("where master=%lu function=%lu arg=%lx\n", (unsigned long)master,
	    (unsigned long)*UNCACHED(&_executor), (unsigned long)*UNCACHED(&_arg));

	for (uint32_t k = 1; k <= ORDER_CALLS; k++) {
		SLAVE_CALL(_append, (void *)(uintptr_t)k);
	}
	slSynch();
	printf("order count=%lu %lu %lu %lu\n", (unsigned long)*UNCACHED(&_order_count),
	    (unsigned long)UNCACHED(_order)[0], (unsigned long)UNCACHED(_order)[1], (unsigned long)UNCACHED(_order)[2]);

	SLAVE_CALL(_long, NULL);
	const uint32_t at_return = *UNCACHED(&_long_done);
	slSynch();
	printf("long at_return=%lu after_synch=%lu\n", (unsigned long)at_return, (unsigned long)*UNCACHED(&_long_done));

	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
