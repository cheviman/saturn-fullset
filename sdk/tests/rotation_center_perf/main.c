/**
 *    Name:         main.c
 *    Description:  The two centers a rotation table's translation counts from (#825): the cycles a call of Janus's
 *                  vdp2_scrn_rotation_matrix_set (Mx = x - the table's Cx) and of vdp2_scrn_rotation_matrix_center_set
 *                  (Mx = x - a kept center, the one libsgl's slScrMatSet passes) take, on the master with its FRT,
 *                  interleaved and counterbalanced rep by rep, with two controls, and libsgl's slScrMatSet for scale.
 *                  sdk/tests/rotation_center_perf.py builds it, runs it on the native emulator with --sci-out and
 *                  reads the lines.
 *    Version:      0.1.0
 *    Created:      15-12-2026
 *    Modified:     15-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each interval is TEST_CALLS calls over TEST_MATRICES matrices, the same for both centers, so a tick (8 cycles at
 *    phi/8) is 8 / TEST_CALLS cycles a call. A rep runs both centers, the table's first in even reps and the kept one
 *    first in odd ones, so each takes every position. The controls: the table's call in both slots (the floor: what
 *    the probe reads when nothing differs), and the table's call against itself with TEST_PAD_NOPS NOPs after it
 *    (what the probe reads for a difference it knows: a NOP is one state at the least). Every interval runs at
 *    interrupt mask 15, under one wrap of the FRC. libsgl's slScrMatSet, with slLoadMatrix before it, is timed
 *    against slLoadMatrix alone: the call both centers sit in.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <cpu/intc.h>
#include <cpu/perf.h>

#include <sgl.h>

/* Calls an interval: 2048 calls of some tens of cycles stay well inside a wrap of the FRC (65536 ticks, 524288
 * cycles at phi/8), and a tick is 1/256 of a cycle a call. */
#define TEST_CALLS		2048
/* slScrMatSet and slLoadMatrix take some 2100 cycles: 128 calls keep the interval inside one wrap, as an interval at
 * mask 15 must be (cpu/perf.h: only the first wrap is seen when the OVI isn't taken). */
#define TEST_SGL_CALLS		128
/* SR's I3-I0 at 15 masks every interrupt but NMI (SH7604 hardware manual, 4.1): no V-blank handler of SGL's lands in
 * an interval (with them a rep read about 1.4 cycles a call either way, by the same call in both slots). */
#define TEST_MASK_ALL		15
#define TEST_REPS		16
#define TEST_MATRICES		8
#define TEST_MATRIX_MASK	(TEST_MATRICES - 1)
#define TEST_TV_320X224		0x0000
/* Where slRparaInitSet puts the tables: VDP2 VRAM's last 100H bytes, as sgl_registers.py's BASE_TABLES. */
#define TEST_TABLES		0x25E3FF00
/* The center libsgl keeps after slRparaInitSet with TV_320x224: half the screen, 160 and 112 (scroll.md,
 * slScrMatSet), as the table's Cx and Cy longword. */
#define TEST_KEPT_CENTER	0x00A00070
/* The table's own Cx and Cy, another point (the two centers then give different Mx and My). */
#define TEST_TABLE_CENTER	0x01230045
/* The table _table starts as: TV_320x224's screen and slInitSystem's distance, 00A00000H (system.md). */
#define TEST_WIDTH		320
#define TEST_HEIGHT		224
#define TEST_DISTANCE		0x00A00000
/* The NOPs in _time_padded's asm: one state each at the least (SH7604 hardware manual's instruction table). //? On
 * the native the eight read 12 cycles, steady to 0.02 over 16 reps: the compiler puts them right after the call's last
 * two stores, which go to work RAM-H write-through; whether the console takes those 4 more there isn't measured. */
#define TEST_PAD_NOPS		8

/* After every call in every loop: the table's words are memory something may read, so the compiler can't keep the
 * last call's stores only (without it a call read 5 cycles; the NOPs' asm, a barrier of its own, read the call whole). */
#define TEST_BARRIER()		__asm__ volatile ("" : : : "memory")

static vdp2_scrn_rotation_table_t _table;
/* What libsgl passes is a static it writes at slRparaInitSet: a load, not a constant. */
static uint32_t _kept_center;

/* Rows and translations of eight turns, 16.16. */
static const fix16_t _rows[TEST_MATRICES][2][3] = {
	{ { 0x00010000, 0x00000000, 0x00000000 }, { 0x00000000, 0x00010000, 0x00000000 } },
	{ { 0x0000DDB4, 0x00008000, 0x00000000 }, { 0xFFFF8000, 0x0000DDB4, 0x00000000 } },
	{ { 0x0000B505, 0x0000B505, 0x00001000 }, { 0xFFFF4AFB, 0x0000B505, 0x00002000 } },
	{ { 0x00008000, 0x0000DDB4, 0xFFFFF000 }, { 0xFFFF224C, 0x00008000, 0x00000800 } },
	{ { 0x00000000, 0x00010000, 0x00004000 }, { 0xFFFF0000, 0x00000000, 0xFFFFC000 } },
	{ { 0xFFFF8000, 0x0000DDB4, 0x00000100 }, { 0xFFFF224C, 0xFFFF8000, 0x00000200 } },
	{ { 0xFFFF0000, 0x00000000, 0x00000000 }, { 0x00000000, 0xFFFF0000, 0x00000000 } },
	{ { 0x00012000, 0x00003000, 0x00000040 }, { 0xFFFFD000, 0x0000F000, 0xFFFFFF80 } }
};
static const fix16_t _moves[TEST_MATRICES][2] = {
	{ 0x00A00000, 0x00700000 }, { 0x00500000, 0x00010000 }, { 0xFFF00000, 0x00200000 }, { 0x01000000, 0xFF800000 },
	{ 0x00000000, 0x00000000 }, { 0x00123456, 0x00654321 }, { 0xFF000000, 0x00800000 }, { 0x00008000, 0xFFFF8000 }
};
static FIXED _matrices[TEST_MATRICES][4][3];

static uint32_t __attribute__((noinline))
_time_table(void)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t k = 0; k < TEST_CALLS; k++) {
		const uint32_t m = k & TEST_MATRIX_MASK;

		vdp2_scrn_rotation_matrix_set(_table, _rows[m], _moves[m][0], _moves[m][1]);
		TEST_BARRIER();
	}
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);
	return cpu_perf_ticks_get(&perf);
}

static uint32_t __attribute__((noinline))
_time_kept(void)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t k = 0; k < TEST_CALLS; k++) {
		const uint32_t m = k & TEST_MATRIX_MASK;

		vdp2_scrn_rotation_matrix_center_set(_table, _rows[m], _moves[m][0], _moves[m][1], _kept_center);
		TEST_BARRIER();
	}
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);
	return cpu_perf_ticks_get(&perf);
}

/* The control's known difference: the table's call and TEST_PAD_NOPS NOPs. */
static uint32_t __attribute__((noinline))
_time_padded(void)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t k = 0; k < TEST_CALLS; k++) {
		const uint32_t m = k & TEST_MATRIX_MASK;

		vdp2_scrn_rotation_matrix_set(_table, _rows[m], _moves[m][0], _moves[m][1]);
		TEST_BARRIER();
		__asm__ volatile ("nop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop\n\tnop" : : : "memory");
	}
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);
	return cpu_perf_ticks_get(&perf);
}

static uint32_t __attribute__((noinline))
_time_sgl(bool set)
{
	const uint8_t mask = cpu_intc_mask_get();
	cpu_perf_t perf;

	cpu_intc_mask_set(TEST_MASK_ALL);
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	for (uint32_t k = 0; k < TEST_SGL_CALLS; k++) {
		slLoadMatrix(_matrices[k & TEST_MATRIX_MASK]);
		if (set) {
			slScrMatSet();
		}
		TEST_BARRIER();
	}
	cpu_perf_stop(&perf);
	cpu_intc_mask_set(mask);
	return cpu_perf_ticks_get(&perf);
}

void
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	slRparaInitSet((ROTSCROLL *)TEST_TABLES);
	slCurRpara(0);

	for (uint32_t m = 0; m < TEST_MATRICES; m++) {
		for (uint32_t r = 0; r < 2; r++) {
			for (uint32_t c = 0; c < 3; c++) {
				_matrices[m][r][c] = _rows[m][r][c];
			}
		}
		_matrices[m][2][0] = 0;
		_matrices[m][2][1] = 0;
		_matrices[m][2][2] = 0x00010000;
		_matrices[m][3][0] = _moves[m][0];
		_matrices[m][3][1] = _moves[m][1];
		_matrices[m][3][2] = 0;
	}
	vdp2_scrn_rotation_table_init(_table, TEST_WIDTH, TEST_HEIGHT, TEST_DISTANCE);
	_table[VDP2_FIELDS_RPT_CX_CY] = TEST_TABLE_CENTER;
	*(volatile uint32_t *)&_kept_center = TEST_KEPT_CENTER;

	/* Not libsgl's phi/128 (#1055): the finest tick. */
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	cpu_perf_t probe;

	cpu_perf_clear(&probe);
	cpu_perf_start(&probe);
	cpu_perf_stop(&probe);
	/* CCR: whether the cache was on (CE, bit 0) for the code and the matrices the loops read. */
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	printf("ccr %02X\n", (unsigned)cpu_ioregs->ccr);
	printf("calls %u sgl_calls %u cks %u\n", (unsigned)TEST_CALLS, (unsigned)TEST_SGL_CALLS,
	    (unsigned)probe.clock_div);

	/* One warm-up of each, so the first rep's first slot doesn't fill the cache for the second. */
	(void)_time_table();
	(void)_time_kept();
	(void)_time_padded();
	(void)_time_sgl(false);
	(void)_time_sgl(true);

	for (uint32_t rep = 0; rep < TEST_REPS; rep++) {
		const bool table_first = (rep & 1) == 0;
		uint32_t table, kept, same_a, same_b, pad_a, pad_b, load, set;

		if (table_first) {
			table = _time_table();
			kept = _time_kept();
			same_a = _time_table();
			same_b = _time_table();
			pad_a = _time_table();
			pad_b = _time_padded();
			load = _time_sgl(false);
			set = _time_sgl(true);
		} else {
			kept = _time_kept();
			table = _time_table();
			same_b = _time_table();
			same_a = _time_table();
			pad_b = _time_padded();
			pad_a = _time_table();
			set = _time_sgl(true);
			load = _time_sgl(false);
		}
		printf("rep %u first %s table %lu kept %lu same_a %lu same_b %lu pad_a %lu pad_b %lu load %lu set %lu\n",
		    (unsigned)rep, table_first ? "table" : "kept", (unsigned long)table, (unsigned long)kept,
		    (unsigned long)same_a, (unsigned long)same_b, (unsigned long)pad_a, (unsigned long)pad_b,
		    (unsigned long)load, (unsigned long)set);
	}
	/* The tables' words, so that no call can be dropped as a write nothing reads. */
	uint32_t sum = 0;

	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		sum += _table[k];
	}
	printf("sum %08lX\n", (unsigned long)sum);
	printf("done\n");

	while (true) {
	}
}
