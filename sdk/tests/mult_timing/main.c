/**
 *    Name:         main.c
 *    Description:  The multiplier's timing disc (#954): what a MAC.L and a DMULS.L take with 0 to 3 other instructions
 *                  after them, by the FRT, each against the same loop with a NOP in its place. For a console: the table
 *                  is on the screen; the ticks are in VDP2 VRAM and on stdout for sdk/tests/mult_timing.py.
 *                  0.2.0: MULS.W, MULU.W, MUL.L, MAC.W and the reads of MACH (cheviman/saturn-chevoz#326, #327),
 *                  the load-use state (#211) and the division unit's wait (#217).
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "mult_timing_test.h"

#define VERSION			"mult_timing 0.2.0"
#define ROW_AT			"\x1b[%lu;1H"
#define CLEAR			"\x1b[2J"

// The FRT at phi/8, a tick each 8 cycles.
#define CYCLES_PER_TICK		8
#define HUNDREDTHS		100
#define UNITS_TIMED		(MT_ITERATIONS * MT_UNITS)
// Only the FRT's overflow gets in while a kernel runs, and FRC starts at 0 and doesn't get there (bus_timing's mask).
#define RUN_MASK		14
// The last word of VDP2 VRAM's bank B1: the back screen's colour.
#define PAGE_FIELDS		480
#define BACK_COLOR_OFF		(128 * 1024 - 2)

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, 0))

typedef void (*kernel_t)(uint32_t iterations, const int32_t *a, const int32_t *b);

#define KERNELS_DECLARE(name) \
	void name##_0(uint32_t, const int32_t *, const int32_t *); \
	void name##_1(uint32_t, const int32_t *, const int32_t *); \
	void name##_2(uint32_t, const int32_t *, const int32_t *); \
	void name##_3(uint32_t, const int32_t *, const int32_t *); \
	void name##_nop_0(uint32_t, const int32_t *, const int32_t *); \
	void name##_nop_1(uint32_t, const int32_t *, const int32_t *); \
	void name##_nop_2(uint32_t, const int32_t *, const int32_t *); \
	void name##_nop_3(uint32_t, const int32_t *, const int32_t *)

KERNELS_DECLARE(mt_mac);
KERNELS_DECLARE(mt_mac_odd);
KERNELS_DECLARE(mt_mac_sts);
KERNELS_DECLARE(mt_dmuls);
KERNELS_DECLARE(mt_dmuls_sts);
KERNELS_DECLARE(mt_muls);
KERNELS_DECLARE(mt_muls_sts);
KERNELS_DECLARE(mt_mulu_sts);
KERNELS_DECLARE(mt_mull);
KERNELS_DECLARE(mt_mull_sts);
KERNELS_DECLARE(mt_macw);
KERNELS_DECLARE(mt_macw_sts);
KERNELS_DECLARE(mt_mac_sth);
KERNELS_DECLARE(mt_dmuls_sth);

typedef void (*load_use_t)(uint32_t iterations, const int32_t *a);
void mt_lu_use_0(uint32_t, const int32_t *);
void mt_lu_use_2(uint32_t, const int32_t *);
void mt_lu_gap_0(uint32_t, const int32_t *);
void mt_lu_gap_2(uint32_t, const int32_t *);
void mt_lu_none_0(uint32_t, const int32_t *);
void mt_lu_none_2(uint32_t, const int32_t *);

typedef void (*div_t_)(uint32_t iterations, uint32_t divisor, uint32_t dividend);
#define DIVS_DECLARE(name) \
	void name##_0(uint32_t, uint32_t, uint32_t); void name##_1(uint32_t, uint32_t, uint32_t); \
	void name##_2(uint32_t, uint32_t, uint32_t); void name##_3(uint32_t, uint32_t, uint32_t); \
	void name##_ctl_0(uint32_t, uint32_t, uint32_t); void name##_ctl_1(uint32_t, uint32_t, uint32_t); \
	void name##_ctl_2(uint32_t, uint32_t, uint32_t); void name##_ctl_3(uint32_t, uint32_t, uint32_t)
DIVS_DECLARE(mt_div32);
DIVS_DECLARE(mt_div64);
DIVS_DECLARE(mt_divovf);

static const load_use_t _load_uses[MT_LU_KINDS][MT_LU_ALIGNS] = {
	{ mt_lu_use_0, mt_lu_use_2 }, { mt_lu_gap_0, mt_lu_gap_2 }, { mt_lu_none_0, mt_lu_none_2 }
};
#define DIVS(name) \
	{ { name##_0, name##_1, name##_2, name##_3 }, { name##_ctl_0, name##_ctl_1, name##_ctl_2, name##_ctl_3 } }
static const div_t_ _divs[MT_DIV_KINDS][2][MT_DIV_GAPS] = { DIVS(mt_div32), DIVS(mt_div64), DIVS(mt_divovf) };

#define KERNELS(name) \
	{ name##_0, name##_1, name##_2, name##_3 }, { name##_nop_0, name##_nop_1, name##_nop_2, name##_nop_3 }

typedef struct row {
	const char *name;
	kernel_t kernels[MT_GAPS];
	kernel_t controls[MT_GAPS];
} row_t;

static const row_t _rows[MT_ROWS] = {
	[MT_MAC] = { "mac.l", KERNELS(mt_mac) },
	[MT_MAC_ODD] = { "mac.l at 4n+2", KERNELS(mt_mac_odd) },
	[MT_MAC_STS] = { "mac.l, sts", KERNELS(mt_mac_sts) },
	[MT_DMULS] = { "dmuls.l", KERNELS(mt_dmuls) },
	[MT_DMULS_STS] = { "dmuls.l, sts", KERNELS(mt_dmuls_sts) },
	[MT_MULS] = { "muls.w", KERNELS(mt_muls) },
	[MT_MULS_STS] = { "muls.w, sts", KERNELS(mt_muls_sts) },
	[MT_MULU_STS] = { "mulu.w, sts", KERNELS(mt_mulu_sts) },
	[MT_MULL] = { "mul.l", KERNELS(mt_mull) },
	[MT_MULL_STS] = { "mul.l, sts", KERNELS(mt_mull_sts) },
	[MT_MACW] = { "mac.w", KERNELS(mt_macw) },
	[MT_MACW_STS] = { "mac.w, sts", KERNELS(mt_macw_sts) },
	[MT_MAC_STH] = { "mac.l, sts mach", KERNELS(mt_mac_sth) },
	[MT_DMULS_STH] = { "dmuls.l, sts mach", KERNELS(mt_dmuls_sth) }
};

// The operands: 32 significant bits each, of both signs. The manual gives no time by the operand's value.
static const int32_t _a[MT_UNITS] __aligned(16) = {
	0x12345678, -0x23456789, 0x3456789A, -0x456789AB, 0x56789ABC, -0x6789ABCD, 0x789ABCDE, -0x01234567
};
static const int32_t _b[MT_UNITS] __aligned(16) = {
	-0x0FEDCBA9, 0x7EDCBA98, -0x6DCBA987, 0x5CBA9876, 0x4BA98765, -0x3A987654, -0x29876543, 0x18765432
};

// Every kernel takes its count in R4 and two more arguments, which it may not use.
static uint32_t
_timed3(void (*kernel)(uint32_t, uint32_t, uint32_t), uint32_t iterations, uint32_t x, uint32_t y)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	cpu_perf_t perf;

	// The V-blank-in is level 15: only the SCU's own mask keeps it out
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(RUN_MASK);
	cpu_frt_count_set(0);

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	kernel(iterations, x, y);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
}

static uint32_t
_timed(kernel_t kernel, uint32_t iterations)
{
	return _timed3((void (*)(uint32_t, uint32_t, uint32_t))(uintptr_t)kernel, iterations, (uint32_t)_a, (uint32_t)_b);
}

static volatile uint32_t *
_ticks(uint32_t row, uint32_t gap)
{
	return &RECORD[MT_W_TICKS + (((row * MT_GAPS) + gap) * MT_TICKS_WORDS)];
}

// Cycles of all the units as hundredths of a cycle a unit, to the nearest: a tick is 0.05 of a hundredth.
static int32_t
_unit_x100(int32_t cycles)
{
	const int32_t half = (cycles < 0) ? -UNITS_TIMED / 2 : UNITS_TIMED / 2;

	return ((cycles * HUNDREDTHS) + half) / UNITS_TIMED;
}

// What the multiplication takes: the NOP's state back, plus what the loop takes over its control.
static int32_t
_cost_x100(uint32_t row, uint32_t gap)
{
	const volatile uint32_t * const t = _ticks(row, gap);
	const int32_t kernel = (int32_t)(t[MT_T_KERNEL + 1] - t[MT_T_KERNEL]);
	const int32_t control = (int32_t)(t[MT_T_CONTROL + 1] - t[MT_T_CONTROL]);

	return HUNDREDTHS + _unit_x100((kernel - control) * CYCLES_PER_TICK);
}

// The control's own states a unit: its NOP, the gap and the STS, and nothing more if the loop is timed right.
static int32_t
_control_x100(uint32_t row, uint32_t gap)
{
	const volatile uint32_t * const t = _ticks(row, gap);
	const int32_t control = (int32_t)(t[MT_T_CONTROL + 1] - t[MT_T_CONTROL]);
	const int32_t frame = (MT_FRAME_STATES + ((row == MT_MAC_ODD) ? 1 : 0)) * MT_ITERATIONS;

	return _unit_x100((control * CYCLES_PER_TICK) - frame);
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// Cycles a unit, hundredths, of a pair of runs (N and 2N) with `units` units an iteration.
static int32_t
_cycles_x100(const volatile uint32_t *t, uint32_t iterations, uint32_t units, uint32_t frame)
{
	const int32_t cycles = (int32_t)(t[1] - t[0]) * CYCLES_PER_TICK - (int32_t)(frame * iterations);

	return (cycles * HUNDREDTHS + (int32_t)(iterations * units) / 2) / (int32_t)(iterations * units);
}

static void
_print_x100(int32_t value)
{
	const char sign = (value < 0) ? '-' : ' ';

	value = (value < 0) ? -value : value;
	dbgio_printf("%c%2ld.%02ld", sign, (long)(value / HUNDREDTHS), (long)(value % HUNDREDTHS));
}

static void
_measure_extra(void)
{
	static const uint32_t divisor[MT_DIV_KINDS] = { 7, 7, 0 };

	for (uint32_t kind = 0; kind < MT_LU_KINDS; kind++) {
		for (uint32_t align = 0; align < MT_LU_ALIGNS; align++) {
			volatile uint32_t * const t = &RECORD[MT_W_LU + (kind * MT_LU_ALIGNS + align) * 2];
			const load_use_t kernel = _load_uses[kind][align];

			for (uint32_t n = 0; n < 2; n++) {
				t[n] = _timed3((void (*)(uint32_t, uint32_t, uint32_t))(uintptr_t)kernel, (n + 1) * MT_ITERATIONS,
				    (uint32_t)_a, 0);
			}
			printf("mult_timing: load-use %lu %lu %lu %lu\n", (unsigned long)kind, (unsigned long)align,
			    (unsigned long)t[0], (unsigned long)t[1]);
		}
	}

	for (uint32_t kind = 0; kind < MT_DIV_KINDS; kind++) {
		for (uint32_t gap = 0; gap < MT_DIV_GAPS; gap++) {
			volatile uint32_t * const t = &RECORD[MT_W_DIV + (kind * MT_DIV_GAPS + gap) * MT_TICKS_WORDS];

			for (uint32_t n = 0; n < 2; n++) {
				t[MT_T_KERNEL + n] = _timed3(_divs[kind][0][gap], (n + 1) * MT_DIV_ITERATIONS, divisor[kind],
				    1000);
				t[MT_T_CONTROL + n] = _timed3(_divs[kind][1][gap], (n + 1) * MT_DIV_ITERATIONS, divisor[kind],
				    1000);
			}
			printf("mult_timing: div %lu %lu %lu %lu %lu %lu\n", (unsigned long)kind, (unsigned long)gap,
			    (unsigned long)t[0], (unsigned long)t[1], (unsigned long)t[2], (unsigned long)t[3]);
		}
	}
}

static void
_page_mult(void)
{
	uint32_t ok = 0;

	dbgio_printf(CLEAR ROW_AT VERSION "  page 1 of 2", 1UL);
	dbgio_printf(ROW_AT "cycles the multiplication takes", 3UL);
	dbgio_printf(ROW_AT "instructions after   0    1    2    3", 4UL);
	for (uint32_t row = 0; row < MT_ROWS; row++) {
		dbgio_printf(ROW_AT "%-18s", (unsigned long)(5 + row), _rows[row].name);
		for (uint32_t gap = 0; gap < MT_GAPS; gap++) {
			const int32_t value = _cost_x100(row, gap);
			const bool sts = !((row == MT_MAC) || (row == MT_MAC_ODD) || (row == MT_DMULS) || (row == MT_MULS) ||
			    (row == MT_MULL) || (row == MT_MACW));
			const int32_t whole = (int32_t)(1 + gap + (sts ? 1 : 0)) * HUNDREDTHS;
			const int32_t control = _control_x100(row, gap);

			ok += ((control >= whole - 1) && (control <= whole + 1)) ? 1 : 0;
			dbgio_printf(" %ld.%02ld", (long)(value / HUNDREDTHS), (long)(value % HUNDREDTHS));
		}
	}
	dbgio_printf(ROW_AT "controls (NOP in its place): %lu of %u", 21UL, (unsigned long)ok, MT_ROWS * MT_GAPS);
}

static void
_page_extra(void)
{
	static const char * const lu[MT_LU_KINDS] = { "load, use", "load, x, use", "load, no use" };
	static const char * const div[MT_DIV_KINDS] = { "32/32", "64/32", "overflow" };

	dbgio_printf(CLEAR ROW_AT VERSION "  page 2 of 2", 1UL);
	dbgio_printf(ROW_AT "load-use: cycles a unit   +0    +2", 3UL);
	for (uint32_t kind = 0; kind < MT_LU_KINDS; kind++) {
		dbgio_printf(ROW_AT "%-22s ", (unsigned long)(4 + kind), lu[kind]);
		for (uint32_t align = 0; align < MT_LU_ALIGNS; align++) {
			_print_x100(_cycles_x100(&RECORD[MT_W_LU + (kind * MT_LU_ALIGNS + align) * 2], MT_ITERATIONS,
			    MT_UNITS, 7 + align));
		}
	}

	dbgio_printf(ROW_AT "division: cycles a unit, then control", 9UL);
	dbgio_printf(ROW_AT "NOPs between   0     8    20    48", 10UL);
	for (uint32_t kind = 0; kind < MT_DIV_KINDS; kind++) {
		for (uint32_t which = 0; which < 2; which++) {
			dbgio_printf(ROW_AT "%-9s", (unsigned long)(11 + kind * 2 + which), which ? "  control" : div[kind]);
			for (uint32_t gap = 0; gap < MT_DIV_GAPS; gap++) {
				const volatile uint32_t * const t =
				    &RECORD[MT_W_DIV + (kind * MT_DIV_GAPS + gap) * MT_TICKS_WORDS];

				// The loop's DT, BF/S and its slot: 4 states.
				_print_x100(_cycles_x100(&t[which ? MT_T_CONTROL : MT_T_KERNEL], MT_DIV_ITERATIONS,
				    MT_DIV_UNITS, 4));
			}
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, BACK_COLOR_OFF), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	dbgio_printf(CLEAR ROW_AT VERSION, 2UL);
	_screen_show();

	for (uint32_t row = 0; row < MT_ROWS; row++) {
		for (uint32_t gap = 0; gap < MT_GAPS; gap++) {
			volatile uint32_t * const t = _ticks(row, gap);

			t[MT_T_KERNEL] = _timed(_rows[row].kernels[gap], MT_ITERATIONS);
			t[MT_T_CONTROL] = _timed(_rows[row].controls[gap], MT_ITERATIONS);
			t[MT_T_KERNEL + 1] = _timed(_rows[row].kernels[gap], 2 * MT_ITERATIONS);
			t[MT_T_CONTROL + 1] = _timed(_rows[row].controls[gap], 2 * MT_ITERATIONS);
			printf("mult_timing: %s %lu %ld %ld\n", _rows[row].name, (unsigned long)gap, (long)_cost_x100(row, gap),
			    (long)_control_x100(row, gap));
		}
	}

	_measure_extra();

	RECORD[MT_W_VERSION] = MT_VERSION;
	RECORD[MT_W_ITERATIONS] = MT_ITERATIONS;
	RECORD[MT_W_MAGIC] = MT_MAGIC;
	RECORD[MT_W_DONE] = MT_DONE;

	printf("mult_timing: done\n");

	// The two pages in turn, 8 s each.
	while (true) {
		_page_mult();
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		_page_extra();
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}
