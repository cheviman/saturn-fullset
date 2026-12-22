/**
 *    Name:         main.c
 *    Description:  The RDBS disc (#34): compress's memcpy control, timed into high work RAM and VDP2 VRAM banks A0,
 *                  A1 and B0 with the display off, under four RAMCTL values in turn (rdbs_cpu_test.h), so the
 *                  console tells which of #389's two fields moved compress's VDP2 figure from 6.22 to 6.15. The
 *                  record goes to VDP2 VRAM for sdk/tests/rdbs_cpu.py, and a page shows it for a photo. Built
 *                  with RDBS_CONTROL the disc never writes RAMCTL: every arm reads back Janus's, which the script
 *                  must fail on.
 *    Version:      0.2.2
 *    Created:      08-12-2026
 *    Modified:     22-12-2026 (0.2.2: the wrap control times control_copy too, the loop its tolerance was measured
 *                  with, #865, #926); 21-12-2026 (0.2.1: the copy is compress's control_copy, the loop measured until now, #926; 0.2.0: the
 *                  memcpy windows at SR mask 15, so the FRT's overflow handler never runs inside one, and the wrap
 *                  control that proves it, #865), 08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <malloc.h> /* memalign (#334) */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <vdp2/fields.h> /* vdp2_fields_rdbs_get */

#include "compress_test.h"
#include "rdbs_cpu_test.h"

#ifndef RDBS_CONTROL
#define RDBS_CONTROL		0
#endif

#define RECORD			((volatile uint32_t *)VDP2_VRAM_ADDR(0, RDBS_RECORD_OFFSET))
_Static_assert(RDBS_RECORD_OFFSET + RDBS_RECORD_WORDS * 4 <= 0x60000, "the record ends in bank B0");
_Static_assert(0x40000 + COMPRESS_CTL_SIZE <= RDBS_RECORD_OFFSET, "the B0 destination ends before the record");

static const uint16_t _ramctl[RDBS_ARMS] = {
	RDBS_RAMCTL_ARM0, RDBS_RAMCTL_ARM1, RDBS_RAMCTL_ARM2, RDBS_RAMCTL_ARM3
};

static cpu_perf_t _perf;
static uint8_t _saved_cpu_mask;
static uint32_t _saved_scu_mask;
// The windows that read one FRT wrap or more (RDBS_W_FAILURES)
static uint32_t _failures;

// The windows run at COMPRESS_CTL_MASK, 15 (#865, as compress's since #850): at 14 the FRT's overflow interrupt
// (level 15) ran inside a window a wrap fell in, and its handler's ticks counted as the copy's. At 15 it can't, and
// cpu_perf counts a pending wrap through OVF, one at most, which holds while a window is under COMPRESS_FRC_TICKS
// (the disc counts a failure past it). The SCU masked keeps its V-BLANK-IN out of the time.
static void
_quiet_begin(uint8_t cpu_mask)
{
	_saved_scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	_saved_cpu_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(cpu_mask);
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
}

static uint32_t
_quiet_end(void)
{
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(_saved_cpu_mask);
	scu_ic_mask_set(_saved_scu_mask);
	return cpu_perf_ticks_get(&_perf);
}

// The display register is written at the sync's VBLANK, so wait until it actually changes (compress's).
static void
_display_wait(bool on)
{
	if (on) {
		vdp2_tvmd_display_set();
	} else {
		vdp2_tvmd_display_clear();
	}
	vdp2_sync();
	vdp2_sync_wait();
	while (vdp2_tvmd_display() != on) {
	}
}

// RAMCTL for arm a, through Janus's setters (the colour RAM mode and the rotation data bank uses), committed by a
// sync, then read back from the register into the arm's word when record is true. The control build leaves
// Janus's value.
static void
_ramctl_set(uint32_t a, bool record)
{
#if !RDBS_CONTROL
	const uint16_t v = _ramctl[a];
	const uint32_t a0 = vdp2_fields_rdbs_get(v, VDP2_VRAM_BANK_A0);
	const vdp2_vram_usage_t usage = {
		.a0 = (vdp2_vram_usage_type_t)a0,
		.a1 = VDP2_VRAM_USAGE_TYPE_NONE,
		.b0 = VDP2_VRAM_USAGE_TYPE_NONE,
		.b1 = VDP2_VRAM_USAGE_TYPE_NONE
	};
	vdp2_vram_usage_set(&usage);
	vdp2_cram_mode_set((vdp2_cram_mode_t)((v >> RDBS_RAMCTL_CRMD_SHIFT) & RDBS_RAMCTL_CRMD_MASK));
#endif
	vdp2_sync();
	vdp2_sync_wait();
	if (record) {
		RECORD[RDBS_W_RAMCTL + a] = ((volatile vdp2_ioregs_t *)VDP2_IOREG_BASE)->ramctl;
	}
}

static volatile uint32_t *
_ticks(uint32_t a, uint32_t d, uint32_t rep)
{
	return &RECORD[RDBS_W_TICKS + ((a * RDBS_DESTS + d) * RDBS_REPS + rep) * 2];
}

// compress's _control_memcpy for one destination: twice before so the source's lines and the copy's are in the
// cache, then COMPRESS_CTL_COPIES whole copies and as many half copies.
static void
_memcpy_timed(uint8_t *dst, const uint8_t *src, volatile uint32_t *out)
{
	control_copy(dst, src, COMPRESS_CTL_SIZE);
	control_copy(dst, src, COMPRESS_CTL_SIZE);

	_quiet_begin(COMPRESS_CTL_MASK);
	for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
		control_copy(dst, src, COMPRESS_CTL_SIZE);
	}
	out[0] = _quiet_end();

	_quiet_begin(COMPRESS_CTL_MASK);
	for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
		control_copy(dst, src, COMPRESS_CTL_SIZE / 2);
	}
	out[1] = _quiet_end();

	// At mask 15 a window counts one wrap at most: a longer one reads wrong, not slow.
	if (out[0] >= COMPRESS_FRC_TICKS) {
		_failures++;
	}
}

// The wrap control (#865, compress's #850): the whole copies to high work RAM twice, once with FRC set to 0, so the
// wrap is past the window, and once with FRC set so that the wrap falls in the window's middle. FRC is set before
// the window starts and cpu_perf_start reads it after. The two must be within RDBS_WRAP_TOLERANCE_TICKS
// (rdbs_cpu.py); built with the windows at mask 14 (rdbs_cpu_old_mask) the second holds the overflow handler.
// At mask 15 the window the wrap falls in is still longer, on the console (30 ticks, 21-12-2026) as on the native
// (21): the hardware's cost, not the native's, so the tolerance is this disc's own (rdbs_cpu_test.h, #865).
static void
_control_wrap(uint8_t *dst, const uint8_t *src)
{
	control_copy(dst, src, COMPRESS_CTL_SIZE);
	control_copy(dst, src, COMPRESS_CTL_SIZE);

	uint32_t ticks[2] = { 0, 0 };

	for (uint32_t w = 0; w < 2; w++) {
		// The first pass starts FRC at 0; the second half of what the first took short of the wrap.
		cpu_frt_count_set((uint16_t)((w == 0) ? 0 : (COMPRESS_FRC_TICKS - ticks[0] / 2)));

		_quiet_begin(COMPRESS_CTL_MASK);
		for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
			control_copy(dst, src, COMPRESS_CTL_SIZE);
		}
		ticks[w] = _quiet_end();
	}

	// The first window must be one the half can be taken of, and well under a wrap.
	if (ticks[0] == 0 || ticks[0] >= COMPRESS_FRC_TICKS / 2) {
		_failures++;
	}
	RECORD[RDBS_W_WRAP] = ticks[0];
	RECORD[RDBS_W_WRAP + 1] = ticks[1];
}

// ---------- The page ----------

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#if RDBS_CONTROL
#define VERSION			"rdbs_cpu 0.2.2 CONTROL (#34 #865)"
#else
#define VERSION			"rdbs_cpu 0.2.2 (#34 #865)"
#endif
#define X100			100

// The iteration in hundredths of a cycle (compress's _ctl_cycles_x100).
static uint32_t
_cycles_x100(volatile const uint32_t *t)
{
	const uint64_t cycles_x100 = (uint64_t)(t[0] - t[1]) * COMPRESS_TICK_CYCLES * X100;

	return (uint32_t)((cycles_x100 + COMPRESS_CTL_ITERATIONS / 2) / COMPRESS_CTL_ITERATIONS);
}

// The median of the reps (sorted; RDBS_REPS is even: the lower middle one) and their spread, max - min.
static void
_reps(uint32_t a, uint32_t d, uint32_t *median, uint32_t *spread)
{
	uint32_t v[RDBS_REPS];

	for (uint32_t i = 0; i < RDBS_REPS; i++) {
		const uint32_t c = _cycles_x100(_ticks(a, d, i));
		uint32_t j = i;
		for (; j > 0 && v[j - 1] > c; j--) {
			v[j] = v[j - 1];
		}
		v[j] = c;
	}
	*median = v[(RDBS_REPS - 1) / 2];
	*spread = v[RDBS_REPS - 1] - v[0];
}

static void
_page(void)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "memcpy cycles/longword, display off");
	dbgio_printf(AT(3, 1) "median of %lu reps; spread max-min", (unsigned long)RDBS_REPS);
	dbgio_printf(AT(5, 1) "ramctl read   hw    A0    A1    B0");
	for (uint32_t a = 0; a < RDBS_ARMS; a++) {
		dbgio_printf("\x1b[%lu;1H%04X  %04lX", (unsigned long)(6 + a), (unsigned int)_ramctl[a],
		    (unsigned long)(RECORD[RDBS_W_RAMCTL + a] & 0xFFFF));
		for (uint32_t d = 0; d < RDBS_DESTS; d++) {
			uint32_t m;
			uint32_t s;
			_reps(a, d, &m, &s);
			dbgio_printf(" %2lu.%02lu", (unsigned long)(m / X100), (unsigned long)(m % X100));
		}
	}
	dbgio_printf(AT(11, 1) "spread       hw    A0    A1    B0");
	for (uint32_t a = 0; a < RDBS_ARMS; a++) {
		dbgio_printf("\x1b[%lu;1H%04X      ", (unsigned long)(12 + a), (unsigned int)_ramctl[a]);
		for (uint32_t d = 0; d < RDBS_DESTS; d++) {
			uint32_t m;
			uint32_t s;
			_reps(a, d, &m, &s);
			dbgio_printf(" %2lu.%02lu", (unsigned long)(s / X100), (unsigned long)(s % X100));
		}
	}
	dbgio_printf(AT(17, 1) "compress 0.2.1 A0: 6.22 (0301), 6.15");
	dbgio_printf(AT(18, 1) "(1300); hwram 6.15-6.16");
	dbgio_printf(AT(20, 1) "wrap off %lu on %lu", (unsigned long)RECORD[RDBS_W_WRAP],
	    (unsigned long)RECORD[RDBS_W_WRAP + 1]);
	dbgio_printf(AT(21, 1) "failures %lu", (unsigned long)RECORD[RDBS_W_FAILURES]);
}

// ---------- Main ----------

void
main(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	for (uint32_t i = 0; i < RDBS_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[RDBS_W_MAGIC] = RDBS_MAGIC;
	RECORD[RDBS_W_CLOCK] = cpu_perf_clock_get();

	uint8_t * const src = memalign(16, COMPRESS_CTL_SIZE);
	uint8_t * const hwram = memalign(16, COMPRESS_CTL_SIZE);
	assert(src != NULL && hwram != NULL);
	for (uint32_t i = 0; i < COMPRESS_CTL_SIZE; i++) {
		src[i] = (uint8_t)(i * 7 + 1);
	}
	uint8_t * const dest[RDBS_DESTS] = {
		hwram,
		(uint8_t *)VDP2_VRAM_ADDR(0, 0),
		(uint8_t *)VDP2_VRAM_ADDR(1, 0),
		(uint8_t *)VDP2_VRAM_ADDR(2, 0)
	};

	// Every time with the display off, as compress's (and bus_timing's) figures.
	_display_wait(false);

	for (uint32_t rep = 0; rep < RDBS_REPS; rep++) {
		for (uint32_t i = 0; i < RDBS_ARMS; i++) {
			const uint32_t a = (i + rep) % RDBS_ARMS;

			_ramctl_set(a, true);
			for (uint32_t d = 0; d < RDBS_DESTS; d++) {
				_memcpy_timed(dest[d], src, _ticks(a, d, rep));
			}
		}
	}

	// Janus's value back before the page: dbgio's VDP2 device takes the VRAM as Janus's start left it.
	_ramctl_set(RDBS_ARM_JANUS, false);
	_control_wrap(hwram, src);
	RECORD[RDBS_W_FAILURES] = _failures;
	RECORD[RDBS_W_DONE] = RDBS_DONE;

	free(hwram);
	free(src);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	_display_wait(true);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_page();
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
