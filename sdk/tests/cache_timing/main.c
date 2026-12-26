/**
 *    Name:         main.c
 *    Description:  The cache timing disc (#227): measures what a load or a store that hits the master SH-2's cache
 *                  costs with 0 to 3 NOPs after it, and a load from the data array; writes the ticks to VDP2 VRAM
 *                  for sdk/tests/cache_timing.py and shows the figures on the screen for a console. bus_timing's
 *                  method and timing code (#117), its cases cut down to the cache's.
 *                  0.3.0 as cheviman/saturn-chevoz#163 asks (see the header), with #75's flag loop.
 *    Version:      0.3.0
 *    Created:      29-11-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "cache_timing_test.h"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
#define VERSION			"cache_timing 0.3.0"

// The first row of the cases on the page, and the last row's message.
#define FIRST_ROW		5
#define DONE_ROW		27

// The FRT at phi/8: one tick per 8 CPU cycles (cache_timing_test.h's formula).
#define FRT_CYCLES_PER_TICK	8

// The FRT's overflow interrupt counts the wraps cpu_perf uses; nothing else is let in (bus_timing's mask 14).
#define CT_MASK			14

// The last word of a 128 KB VDP2 VRAM bank: the back color's plane base.
#define CT_BACK_COLOR_OFF	(128 * 1024 - 2)

// ---------- The kernels ----------

void ct_kernel_load_g0(uint32_t iterations, volatile void *addr);
void ct_kernel_load_g1(uint32_t iterations, volatile void *addr);
void ct_kernel_load_g2(uint32_t iterations, volatile void *addr);
void ct_kernel_load_g3(uint32_t iterations, volatile void *addr);
void ct_kernel_store_g0(uint32_t iterations, volatile void *addr);
void ct_kernel_store_g1(uint32_t iterations, volatile void *addr);
void ct_kernel_store_g2(uint32_t iterations, volatile void *addr);
void ct_kernel_store_g3(uint32_t iterations, volatile void *addr);

void ct_flag_loop_0(uint32_t rounds, volatile void *flag);
void ct_flag_loop_4(uint32_t rounds, volatile void *flag);
void ct_flag_loop_8(uint32_t rounds, volatile void *flag);
void ct_flag_loop_12(uint32_t rounds, volatile void *flag);

static void (* const _loops[CT_LOOPS])(uint32_t, volatile void *) = {
	ct_flag_loop_0, ct_flag_loop_4, ct_flag_loop_8, ct_flag_loop_12
};

static void (* const _kernels[CT_KERNELS])(uint32_t, volatile void *) = {
	[CT_K_LOAD_G0] = ct_kernel_load_g0,
	[CT_K_LOAD_G1] = ct_kernel_load_g1,
	[CT_K_LOAD_G2] = ct_kernel_load_g2,
	[CT_K_LOAD_G3] = ct_kernel_load_g3,
	[CT_K_STORE_G0] = ct_kernel_store_g0,
	[CT_K_STORE_G1] = ct_kernel_store_g1,
	[CT_K_STORE_G2] = ct_kernel_store_g2,
	[CT_K_STORE_G3] = ct_kernel_store_g3,
};

// The states of a kernel's iteration that are not its accesses: the frame and the gaps' NOPs.
static int32_t
_kernel_overhead(uint8_t kernel)
{
	return CT_FRAME_STATES + CT_ACCESSES * (kernel % CT_GAPS) * CT_NOP_STATES;
}

// ---------- The cases ----------

struct ct_case {
	const char *name;
	uint8_t area;
	uint8_t kernel;
};

#define X(name, area, kernel)	{ #name, area, kernel },
static const struct ct_case _cases[CT_CASE_COUNT] = {
	CT_CASES(X)
};
#undef X

// ---------- Storage ----------

// The cached area: a line, aligned so every access is the same line.
static uint32_t _buffer[CPU_CACHE_LINE_SIZE / sizeof(uint32_t)] __aligned(CPU_CACHE_LINE_SIZE);

static uint32_t _ticks[CT_CASE_COUNT][CT_RUNS];
static uint32_t _long[CT_LONG_CASES][2];
static uint32_t _loop[CT_LOOPS][2];
static volatile uint32_t _flag __aligned(CPU_CACHE_LINE_SIZE);
static uint32_t _ccr;

static volatile void *
_area_addr(uint8_t area)
{
	if (area == CT_AREA_DATA_ARRAY) {
		return (volatile void *)CT_ADDR_DATA_ARRAY;
	}
	return (volatile void *)_buffer;
}

// ---------- Timing ----------

// One timed run, as bus_timing's: the FRT at phi/8 from 0, the CPU mask keeps only the FRT's overflow, the SCU's
// mask blocks its interrupts.
static uint32_t
_timed(void (*kernel)(uint32_t, volatile void *), volatile void *addr, uint32_t iterations)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(CT_MASK);
	cpu_frt_count_set(0);

	cpu_perf_t perf;
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	kernel(iterations, addr);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
}

// One case's pair as 0.2.0 ran it, the cold N and then 2N with nothing between. Every case's runs before any warm
// run: the console's figures are of that sequence, and runs of other cases' warm kernels between moved CACHED_S3's
// cold N on the native by 9 ticks (#163). The cached line is read before, so the kernel's accesses are hits.
static void
_measure(uint8_t kernel, uint8_t area, volatile uint32_t ticks[CT_RUNS])
{
	(void)*(volatile uint32_t *)_buffer;
	ticks[CT_RUN_COLD] = _timed(_kernels[kernel], _area_addr(area), CT_ITERATIONS);
	ticks[CT_RUN_DOUBLE] = _timed(_kernels[kernel], _area_addr(area), 2 * CT_ITERATIONS);
}

// The same case after a short run of its kernel has left its lines in the cache: N and N again.
static void
_measure_warm(uint8_t kernel, uint8_t area, volatile uint32_t ticks[CT_RUNS])
{
	_kernels[kernel](CT_WARM_ITERATIONS, _area_addr(area));
	(void)*(volatile uint32_t *)_buffer;
	ticks[CT_RUN_WARM] = _timed(_kernels[kernel], _area_addr(area), CT_ITERATIONS);
	ticks[CT_RUN_AGAIN] = _timed(_kernels[kernel], _area_addr(area), CT_ITERATIONS);
}

static void
_measure_long(void)
{
	for (uint32_t j = 0; j < CT_LONG_CASES; j++) {
		const struct ct_case * const c = &_cases[CT_LONG_FIRST + j];

		_kernels[c->kernel](CT_WARM_ITERATIONS, _area_addr(c->area));
		(void)*(volatile uint32_t *)_buffer;
		_long[j][0] = _timed(_kernels[c->kernel], _area_addr(c->area), CT_LONG_ITERATIONS);
		_long[j][1] = _timed(_kernels[c->kernel], _area_addr(c->area), 2 * CT_LONG_ITERATIONS);
	}

	for (uint32_t o = 0; o < CT_LOOPS; o++) {
		_loops[o](CT_WARM_ITERATIONS, &_flag);
		(void)_flag;
		_loop[o][0] = _timed(_loops[o], &_flag, CT_ROUNDS);
		_loop[o][1] = _timed(_loops[o], &_flag, 2 * CT_ROUNDS);
	}
}

// ---------- Figures ----------

// Cycles per access times 100 by the header's formula, in int64_t to avoid overflow.
static int32_t
_per_access_x100(uint8_t kernel, uint32_t n, uint32_t n2)
{
	const int64_t per_iter_x100 = ((int64_t)n2 - n) * FRT_CYCLES_PER_TICK * 100 / CT_ITERATIONS;

	return (int32_t)((per_iter_x100 - (int64_t)_kernel_overhead(kernel) * 100) / CT_ACCESSES);
}

// Prints v (hundredths of a cycle) with two decimals in 7 columns.
static void
_print_x100(int32_t v)
{
	if (v < 0) {
		dbgio_printf("%4ld.%02ld", (long)(v / 100), (long)(-(v % 100)));
		return;
	}
	dbgio_printf("%4ld.%02ld", (long)(v / 100), (long)(v % 100));
}

static void
_record(void)
{
	volatile uint32_t *record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, CT_RECORD_OFFSET);

	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		for (uint32_t r = 0; r < CT_RUNS; r++) {
			record[CT_W_TICKS + CT_RUNS * k + r] = _ticks[k][r];
		}
	}
	for (uint32_t j = 0; j < CT_LONG_CASES; j++) {
		record[CT_W_LONG + 2 * j] = _long[j][0];
		record[CT_W_LONG + 2 * j + 1] = _long[j][1];
	}
	for (uint32_t o = 0; o < CT_LOOPS; o++) {
		record[CT_W_LOOP + 2 * o] = _loop[o][0];
		record[CT_W_LOOP + 2 * o + 1] = _loop[o][1];
	}
	record[CT_W_CCR] = _ccr;
	record[CT_W_DONE] = CT_DONE;
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// One page: each case's cycles an access from its first N and its 2N, and its four tick counts.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION "  CCR %02lx pad %lu", (unsigned long)_ccr, (unsigned long)CT_PADDING);
	dbgio_printf(AT(3, 1) "case      cyc.  cold    N   2N    N");

	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		const uint32_t * const t = _ticks[k];

		dbgio_printf(ROW_AT "%-9s", (unsigned long)(FIRST_ROW + k), _cases[k].name);
		_print_x100(_per_access_x100(_cases[k].kernel, t[CT_RUN_COLD], t[CT_RUN_DOUBLE]));
		dbgio_printf("%5lu%5lu%5lu%5lu", (unsigned long)t[CT_RUN_COLD], (unsigned long)t[CT_RUN_WARM],
		    (unsigned long)t[CT_RUN_DOUBLE], (unsigned long)t[CT_RUN_AGAIN]);
	}

	uint32_t row = FIRST_ROW + CT_CASE_COUNT + 1;
	dbgio_printf(ROW_AT "N=1024   cyc.     N    2N", (unsigned long)row++);
	for (uint32_t j = 0; j < CT_LONG_CASES; j++) {
		const struct ct_case * const c = &_cases[CT_LONG_FIRST + j];
		const int64_t iter_x100 = ((int64_t)_long[j][1] - _long[j][0]) * FRT_CYCLES_PER_TICK * 100 /
		    CT_LONG_ITERATIONS;

		dbgio_printf(ROW_AT "%-9s", (unsigned long)row++, c->name);
		_print_x100((int32_t)((iter_x100 - (int64_t)_kernel_overhead(c->kernel) * 100) / CT_ACCESSES));
		dbgio_printf(" %5lu %5lu", (unsigned long)_long[j][0], (unsigned long)_long[j][1]);
	}

	row++;
	dbgio_printf(ROW_AT "flag loop cycles a round", (unsigned long)row++);
	for (uint32_t o = 0; o < CT_LOOPS; o++) {
		dbgio_printf(ROW_AT "at +%-2lu  ", (unsigned long)row++, (unsigned long)(4 * o));
		_print_x100((int32_t)(((int64_t)_loop[o][1] - _loop[o][0]) * FRT_CYCLES_PER_TICK * 100 / CT_ROUNDS));
		dbgio_printf(" %5lu %5lu", (unsigned long)_loop[o][0], (unsigned long)_loop[o][1]);
	}
	dbgio_printf(ROW_AT "complete!", (unsigned long)DONE_ROW);
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_ccr = *(volatile uint8_t *)CT_CCR;
	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		_measure(_cases[k].kernel, _cases[k].area, _ticks[k]);
	}
	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		_measure_warm(_cases[k].kernel, _cases[k].area, _ticks[k]);
	}
	_measure_long();
	_record();

	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		printf("cache_timing: %s %lu %lu %lu %lu\n", _cases[k].name, (unsigned long)_ticks[k][0],
		    (unsigned long)_ticks[k][1], (unsigned long)_ticks[k][2], (unsigned long)_ticks[k][3]);
	}
	for (uint32_t j = 0; j < CT_LONG_CASES; j++) {
		printf("cache_timing: %s N1024 %lu %lu\n", _cases[CT_LONG_FIRST + j].name, (unsigned long)_long[j][0],
		    (unsigned long)_long[j][1]);
	}
	for (uint32_t o = 0; o < CT_LOOPS; o++) {
		printf("cache_timing: flag +%lu %lu %lu\n", (unsigned long)(4 * o), (unsigned long)_loop[o][0],
		    (unsigned long)_loop[o][1]);
	}

	_page();
	_screen_show();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, CT_BACK_COLOR_OFF), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
