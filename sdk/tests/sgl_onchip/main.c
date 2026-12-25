/**
 *    Name:         main.c
 *    Description:  The master's on-chip modules' vector numbers and levels under libsgl (#536), read at the points of
 *                  spec/sgl/records/onchip.txt and printed at the end in its words, and the FRT's clock at each (#1055)
 *                  with a second of frames timed by it. sdk/tests/sgl_onchip.py compares them
 *    Version:      0.2.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026 (0.2.0: the FRT's clock, #1055)
 *    Author:       Sebastian Toyos
 *
 *    With TEST_OWN 1 the program writes values of its own right before slInitSystem, the record's. The values are kept
 *    and printed at the end: the log takes the SCI's interrupt, which has its number in VCRB and its level in IPRB. The
 *    levels below are the record's: IPRB 0400 gives the FRT level 4, and none of the modules asks for an interrupt.
 */

#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <janus.h>

#include <sgl.h>

#define TEST_TV_320X224		0x0000
#define TEST_FRAMES		8
#define TEST_FRAMES_LATER	60
#define TEST_COPY_BYTES		64
#define TEST_FRAMES_TIMED	60

/* The registers in the record's order (SH7604 hardware manual 5.3, pp. 88-94). */
#define TEST_REGISTERS		12

typedef struct {
	uint32_t value[TEST_REGISTERS];
} registers_t;

static const char * const _names[TEST_REGISTERS] = {
	"VCRA", "VCRB", "VCRC", "VCRD", "VCRWDT", "VCRDIV", "VCRDMA0", "VCRDMA1", "IPRA", "IPRB", "TIER", "VBR"
};

typedef enum {
	POINT_BEFORE,
	POINT_OWN,
	POINT_INIT,
	POINT_FRAMES,
	POINT_DMA,
	POINT_SLAVE_FUNC,
	POINT_LATER,
	POINT_COUNT
} point_t;

static const char * const _points[POINT_COUNT] = {
	"before", "the program's own values, read back", "right after slInitSystem", "after the 8 frames",
	"after slDMACopy, slDMAWait and slSynch", "the master after slSlaveFunc", "the master 60 frames later"
};

static registers_t _read[POINT_COUNT];
static uint8_t _clock_div[POINT_COUNT];
static registers_t _slave_read __section(".uncached");
static uint32_t _from[TEST_COPY_BYTES / sizeof(uint32_t)];
static uint32_t _to[TEST_COPY_BYTES / sizeof(uint32_t)];

static void
registers_read(registers_t *to)
{
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	uint32_t vbr;

	__asm__ volatile ("stc vbr, %0\n" : "=r" (vbr));

	*to = (registers_t){ .value = {
		regs->vcra, regs->vcrb, regs->vcrc, regs->vcrd, regs->vcrwdt, regs->vcrdiv, regs->vcrdma0, regs->vcrdma1,
		regs->ipra, regs->iprb, regs->tier, vbr
	} };
}

static void
point_read(point_t point)
{
	registers_read(&_read[point]);
	_clock_div[point] = cpu_frt_clock_div_get();
}

static void
slave_function(void *work __unused)
{
	registers_read(&_slave_read);
}

/* How long a second of slSynch takes, by the two services a program times itself with, both on the FRT. After every
 * point: the count's overflow interrupt takes its vector number. */
static void
frames_time(void)
{
	struct timespec from, to;
	cpu_perf_t perf;

	cpu_perf_init();
	cpu_perf_clear(&perf);
	slSynch();
	cpu_perf_start(&perf);
	(void)clock_gettime(CLOCK_MONOTONIC, &from);
	for (uint32_t i = 0; i < TEST_FRAMES_TIMED; i++) {
		slSynch();
	}
	(void)clock_gettime(CLOCK_MONOTONIC, &to);
	cpu_perf_stop(&perf);

	const int32_t us = ((int32_t)(to.tv_sec - from.tv_sec) * 1000000) + ((int32_t)(to.tv_nsec - from.tv_nsec) / 1000);

	printf("time: %u slSynch, %lu us by cpu_perf, %ld by clock_gettime\n", TEST_FRAMES_TIMED,
	    (unsigned long)cpu_perf_ticks_us(cpu_perf_ticks_get(&perf), perf.clock_div, cpu_perf_clock_get()), (long)us);
}

int
main(void)
{
	point_read(POINT_BEFORE);

#if TEST_OWN
	volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	regs->vcra = 0x4142;
	regs->vcrb = 0x4344;
	regs->vcrc = 0x4546;
	regs->vcrd = 0x4700;
	regs->vcrwdt = 0x4849;
	regs->vcrdiv = 0x4A;
	regs->vcrdma0 = 0x4B;
	regs->vcrdma1 = 0x4C;
	regs->ipra = 0x1230;
	regs->iprb = 0x0400;
	point_read(POINT_OWN);
#endif

	slInitSystem(TEST_TV_320X224, NULL, 1);
	point_read(POINT_INIT);

	for (uint32_t i = 0; i < TEST_FRAMES; i++) {
		slSynch();
	}
	point_read(POINT_FRAMES);

	slDMACopy(_from, _to, sizeof(_to));
	slDMAWait();
	slSynch();
	point_read(POINT_DMA);

	slSlaveFunc(slave_function, NULL);
	slSynch();
	point_read(POINT_SLAVE_FUNC);

	for (uint32_t i = 0; i < TEST_FRAMES_LATER; i++) {
		slSynch();
	}
	point_read(POINT_LATER);

	printf("start\nbefore:");
	for (uint32_t i = 0; i < TEST_REGISTERS; i++) {
		printf(" %s %04lX", _names[i], (unsigned long)_read[POINT_BEFORE].value[i]);
	}
	printf("\n");
	for (uint32_t point = TEST_OWN ? POINT_OWN : POINT_INIT; point < POINT_COUNT; point++) {
		printf("%s:", _points[point]);
		for (uint32_t i = 0; i < TEST_REGISTERS; i++) {
			const uint32_t value = _read[point].value[i];

			if (value == _read[POINT_BEFORE].value[i]) {
				printf(" %s =", _names[i]);
			} else {
				printf(" %s %04lX", _names[i], (unsigned long)value);
			}
		}
		printf("\n");
	}
	printf("slave:");
	for (uint32_t i = 0; i < TEST_REGISTERS; i++) {
		printf(" %04lX", (unsigned long)_slave_read.value[i]);
	}
	printf("\nclock:");
	for (uint32_t point = 0; point < POINT_COUNT; point++) {
		if (TEST_OWN || (point != POINT_OWN)) {
			printf(" %u", _clock_div[point]);
		}
	}
	printf("\n");
	frames_time();
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
