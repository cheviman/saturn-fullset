/**
 *    Name:         main.c
 *    Description:  The multiplier's timing disc (#954): what a MAC.L and a DMULS.L take with 0 to 3 other instructions
 *                  after them, by the FRT, each against the same loop with a NOP in its place. For a console: the table
 *                  is on the screen; the ticks are in VDP2 VRAM and on stdout for sdk/tests/mult_timing.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "mult_timing_test.h"

#define VERSION			"mult_timing 0.1.0 (#954)"
#define ROW_AT			"\x1b[%lu;1H"
#define CLEAR			"\x1b[2J"

// The FRT at phi/8, a tick each 8 cycles.
#define CYCLES_PER_TICK		8
#define HUNDREDTHS		100
#define UNITS_TIMED		(MT_ITERATIONS * MT_UNITS)
// Only the FRT's overflow gets in while a kernel runs, and FRC starts at 0 and doesn't get there (bus_timing's mask).
#define RUN_MASK		14
// The last word of VDP2 VRAM's bank B1: the back screen's colour.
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
	[MT_DMULS_STS] = { "dmuls.l, sts", KERNELS(mt_dmuls_sts) }
};

// The operands: 32 significant bits each, of both signs. The manual gives no time by the operand's value.
static const int32_t _a[MT_UNITS] __aligned(16) = {
	0x12345678, -0x23456789, 0x3456789A, -0x456789AB, 0x56789ABC, -0x6789ABCD, 0x789ABCDE, -0x01234567
};
static const int32_t _b[MT_UNITS] __aligned(16) = {
	-0x0FEDCBA9, 0x7EDCBA98, -0x6DCBA987, 0x5CBA9876, 0x4BA98765, -0x3A987654, -0x29876543, 0x18765432
};

static uint32_t
_timed(kernel_t kernel, uint32_t iterations)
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
	kernel(iterations, _a, _b);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	return cpu_perf_ticks_get(&perf);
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
_table(uint32_t at, const char *title, int32_t (*x100)(uint32_t, uint32_t))
{
	dbgio_printf(ROW_AT "%s", (unsigned long)at, title);
	dbgio_printf(ROW_AT "instructions after   0    1    2    3", (unsigned long)(at + 1));
	for (uint32_t row = 0; row < MT_ROWS; row++) {
		dbgio_printf(ROW_AT "%-17s", (unsigned long)(at + 2 + row), _rows[row].name);
		for (uint32_t gap = 0; gap < MT_GAPS; gap++) {
			const int32_t value = x100(row, gap);

			dbgio_printf(" %ld.%02ld", (long)(value / HUNDREDTHS), (long)(value % HUNDREDTHS));
		}
	}
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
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

	RECORD[MT_W_VERSION] = MT_VERSION;
	RECORD[MT_W_ITERATIONS] = MT_ITERATIONS;
	RECORD[MT_W_MAGIC] = MT_MAGIC;
	RECORD[MT_W_DONE] = MT_DONE;

	_table(4, "cycles the multiplication takes", _cost_x100);
	_table(13, "control: a NOP in its place, whole unit", _control_x100);
	dbgio_printf(ROW_AT "complete!", 22UL);
	_screen_show();
	printf("mult_timing: done\n");

	while (true) {
	}
}
