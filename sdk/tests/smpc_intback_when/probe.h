/**
 *    Name:         probe.h
 *    Description:  What the INTBACK probes of this folder share (#744, #826): the SMPC's waits and requests, the
 *                  V-BLANK-IN edge timed on the FRT, the three points and the order they are shot in. Included once
 *                  by each disc's source.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

// ---------- The SMPC (ST-169-R1) ----------
// IREG2 is F0H for every INTBACK (p. 38).
#define IREG2_INTBACK		0xF0
// IREG0's BREAK (bit 6) ends the peripheral phase (p. 50).
#define IREG0_BREAK		0x40
// SF's bit 0: 1 while a command runs (2.2, p. 13).
#define SF_BUSY			0x01
// Port 1's status byte when one peripheral is on it directly (smpc/peripheral.h's PORT_STATUS_DIRECT), and an ID
// byte that is no peripheral.
#define PORT_DIRECT_VALUE	PORT_STATUS_DIRECT
#define ID_NONE			0xFF

// ---------- The points, in microseconds from V-BLANK-IN ----------
// p. 56 puts an INTBACK without time optimization from 300 us before V-BLANK-IN and one with it from 300 us after,
// both before V-BLANK-OUT; p. 17 holds every command 300 us from V-BLANK-IN. +600 us is 300 us past that hold, still
// well inside V-BLANK (39 lines of 63.5 us, about 2.5 ms, at 224 lines).
#define BEFORE_US		300
#define CONTROL_US		600
#define US_PER_MS		1000

// ---------- The waits ----------
// The pads come from V-BLANK-OUT (p. 17), at most a field after the issue; two fields given.
#define PAD_WAIT_FIELDS		2
// SF back to 0 after the break: two fields given.
#define END_WAIT_FIELDS		2

// ---------- The run ----------
#define CASES			3
#define ROUNDS			30
#define MASK_ALL		15
// Each case's last pad bytes shown: OREG0-3.
#define PAD_KEPT		4

// ---------- The screen ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"

typedef enum {
	CASE_BEFORE,
	CASE_AT,
	CASE_CONTROL
} case_t;

static const char * const _case_names[CASES] = { "-300us", "VBI", "+600us" };

// The FRT's 16-bit count, followed past its wrap.
typedef struct {
	uint16_t last;
	uint32_t ticks;
} span_t;

static span_t _span;
static uint32_t _field_ticks;
static uint32_t _ticks_1ms;

static uint32_t
_now(void)
{
	const uint16_t now = cpu_frt_count_get();

	_span.ticks += (uint16_t)(now - _span.last);
	_span.last = now;

	return _span.ticks;
}

static uint32_t
_us_ticks(uint32_t us)
{
	return ((us * _ticks_1ms) + (US_PER_MS - 1)) / US_PER_MS;
}

static void
_until(uint32_t tick)
{
	while (_now() < tick) {
	}
}

// The next V-BLANK-IN's tick: VBLANK read 0, then 1.
static uint32_t
_vblank_in_edge(void)
{
	while (vdp2_tvmd_vblank_in()) {
		_now();
	}
	while (!vdp2_tvmd_vblank_in()) {
		_now();
	}

	return _now();
}

// Waits for the case's point, after the V-BLANK-IN edge at `edge`: the next one is a field later.
static void
_point_wait(case_t c, uint32_t edge)
{
	switch (c) {
	case CASE_BEFORE:
		// 300 us before the next V-BLANK-IN
		_until(edge + _field_ticks - _us_ticks(BEFORE_US));
		break;
	case CASE_AT:
		break;
	case CASE_CONTROL:
		_until(edge + _us_ticks(CONTROL_US));
		break;
	}
}

// The case shot `i`th of round `round`: the order turned by one each round and reversed every three rounds, so each
// case is in every position as often and a drift over the run falls on all three alike.
static case_t
_case_at(uint32_t round, uint32_t i)
{
	const uint32_t turned = (i + round) % CASES;

	return (case_t)(((round / CASES) % 2 == 0) ? turned : (CASES - 1 - turned));
}

static bool
_smpc_requested(void)
{
	return (scu_ic_status_get() & SCU_IC_IST_SYSTEM_MANAGER) != 0;
}

static void
_smpc_request_clear(void)
{
	scu_ic_status_chg(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
}

// Waits for the SMPC's interrupt request, at most `ticks`: whether it came.
static bool
_request_wait(uint32_t ticks)
{
	const uint32_t start = _now();

	while (!_smpc_requested()) {
		if ((_now() - start) >= ticks) {
			return false;
		}
	}

	return true;
}

static bool
_sf_wait(uint32_t ticks)
{
	const uint32_t start = _now();

	while ((MEMORY_READ(8, SMPC(SF)) & SF_BUSY) != 0) {
		if ((_now() - start) >= ticks) {
			return false;
		}
	}

	return true;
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
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
