/**
 *    Name:         main.c
 *    Description:  The cache timing disc (#227): measures what a load or a store that hits the master SH-2's cache
 *                  costs with 0 to 3 NOPs after it, and a load from the data array; writes the ticks to VDP2 VRAM
 *                  for sdk/tests/cache_timing.py and shows the figures on the screen for a console. bus_timing's
 *                  method and timing code (#117), its cases cut down to the cache's.
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     02-12-2026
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
#define VERSION			"cache_timing 0.2.0 (#227)"

// The first row of the cases on the page, and the last row's message.
#define FIRST_ROW		4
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

static uint32_t _ticks[CT_CASE_COUNT][2];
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
_timed(uint8_t kernel, volatile void *addr, uint32_t iterations)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(CT_MASK);
	cpu_frt_count_set(0);

	cpu_perf_t perf;
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	_kernels[kernel](iterations, addr);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
}

// N and 2N iterations; the difference cancels the call and the counter's own cycles. The cached line is read once
// first, so the kernel's accesses are hits.
static void
_measure_pair(uint8_t kernel, uint8_t area, volatile uint32_t ticks[2])
{
	(void)*(volatile uint32_t *)_buffer;

	ticks[0] = _timed(kernel, _area_addr(area), CT_ITERATIONS);
	ticks[1] = _timed(kernel, _area_addr(area), 2 * CT_ITERATIONS);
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
		record[CT_W_TICKS + 2 * k] = _ticks[k][0];
		record[CT_W_TICKS + 2 * k + 1] = _ticks[k][1];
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

// One page: each case's cycles an access, and its two tick counts, which are what the console's figure is.
static void
_page(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles an access, master alone, CCR %02lx", (unsigned long)_ccr);
	dbgio_printf(AT(3, 1) "padding %lu bytes", (unsigned long)CT_PADDING);

	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		dbgio_printf(ROW_AT "%-10s", (unsigned long)(FIRST_ROW + k), _cases[k].name);
		_print_x100(_per_access_x100(_cases[k].kernel, _ticks[k][0], _ticks[k][1]));
		dbgio_printf("  %6lu %6lu", (unsigned long)_ticks[k][0], (unsigned long)_ticks[k][1]);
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
		_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
	}
	_record();

	for (uint32_t k = 0; k < CT_CASE_COUNT; k++) {
		printf("cache_timing: %s %lu %lu\n", _cases[k].name, (unsigned long)_ticks[k][0],
		    (unsigned long)_ticks[k][1]);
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
