/**
 *    Name:         main.c
 *    Description:  The test program of #1006: a V-blank-in callback that lasts past the V-blank-out, in each of the ways
 *                  Janus gives a program to have one, counting the V-blank-ins and the V-blank-outs. The V-blank-out comes
 *                  while the BIOS's trampoline holds it masked in IMS, and stays in IST until the trampoline puts IMS
 *                  back (sdk/tests/scu_mask_chg, on the console, #780, #822), so it is late and not lost. What loses it
 *                  is a 0 written to its IST bit meanwhile (SCU User's Manual, Table 3.8, p. 59): the cases that do are
 *                  the controls. sdk/tests/vblank_late.py reads what it writes to its debug port.
 *    Version:      0.4.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.4.0: chg_old's read and write span the V-blank-out by construction, #1185);
 *                  25-12-2026 (0.3.0: the frame_pass case, vdp_sync_frame_t's after_pass, #1045);
 *                  24-12-2026 (0.2.0: vblank_late_console, its cases on the screen, #1011)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

#ifdef VBLANK_LATE_CONSOLE
#include "../console_probes/probe.h"
#endif

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
#define LINE_SIZE (128)

/* The V-blank-ins of a case whose callback is held */
#define HELD_FIELDS (60)
/* V-blank-ins after them with a short callback, so that a V-blank-out still waiting is taken before the counts are read */
#define QUIET_FIELDS (3)
/* How far into the display a held callback goes on, in FRT ticks of 8 cycles (cpu_frt_init's default): some 8 lines of
 * 1708 cycles, well past the V-blank-out */
#define PAST_TICKS (1708)

/* chg_old's places (#1185): each field, the call whose read and write span the V-blank-out is made this much further into
 * the callback, as vdp1_vbe's EDGE moves its handler's start. The blank is 39 lines of 1708 cycles, 8327 ticks, so the
 * last place, 5600 ticks or some 26 lines in, is still well inside it */
#define SPAN_PLACES (8)
#define SPAN_PLACE_TICKS (800)
/* Where that call stops waiting for the V-blank-out, so that a disc with none says so and doesn't hang: twice the blank */
#define SPAN_LIMIT_TICKS (16654)

/* What SGL writes to IST after slIntFunction's function (spec/sgl/system.md): every bit but the system manager's to 0 */
#define IST_SGL (SCU_IC_IST_SYSTEM_MANAGER)
/* The same with the V-blank-out's bit kept */
#define IST_KEEP_OUT (SCU_IC_IST_SYSTEM_MANAGER | SCU_IC_IST_VBLANK_OUT)

typedef enum hold {
	HOLD_DISPLAY, /* until PAST_TICKS after the V-blank-out */
	HOLD_FIELD,   /* the same after the next V-blank-out */
	HOLD_CHG,     /* HOLD_DISPLAY, with scu_ic_status_chg called all along */
	HOLD_CHG_OLD  /* the same with scu_ic_status_chg as it was before #1006, one of its calls over the V-blank-out */
} hold_t;

typedef enum place {
	PLACE_IN,    /* vdp_sync_vblank_in_set */
	PLACE_AFTER, /* vdp_sync_vblank_in_after_set */
	PLACE_FRAME  /* vdp_frame_after_set */
} place_t;

typedef struct test_case {
	const char *name;
	place_t place;
	hold_t hold;
	uint32_t ist; /* PLACE_FRAME's after_ist, 0 for no write */
	uint32_t pass; /* PLACE_FRAME's after_pass */
} test_case_t;

static const test_case_t _cases[] = {
	{ "in",         PLACE_IN,    HOLD_DISPLAY, 0 },
	{ "after",      PLACE_AFTER, HOLD_DISPLAY, 0 },
	{ "frame",      PLACE_FRAME, HOLD_DISPLAY, 0 },
	{ "frame_keep", PLACE_FRAME, HOLD_DISPLAY, IST_KEEP_OUT },
#ifndef VBLANK_LATE_CONSOLE
	/* Not on the console's disc, which was made before it (#1011) */
	{ "frame_pass", PLACE_FRAME, HOLD_DISPLAY, IST_SGL, SCU_IC_MASK_VBLANK_OUT },
#endif
	{ "frame_0080", PLACE_FRAME, HOLD_DISPLAY, IST_SGL },
	{ "chg",        PLACE_IN,    HOLD_CHG,     0 },
	{ "chg_old",    PLACE_IN,    HOLD_CHG_OLD, 0 },
	{ "field",      PLACE_IN,    HOLD_FIELD,   0 }
};

#define CASE_COUNT (sizeof(_cases) / sizeof(_cases[0]))

static volatile uint32_t _ins;
static volatile uint32_t _outs;
/* The V-blank-in callbacks that ended with the display already on */
static volatile uint32_t _past;
/* chg_old's calls that read IST before the V-blank-out and wrote it after */
static volatile uint32_t _spans;
static volatile hold_t _hold;

static vdp_frame_t _frame;

static void
_print(const char *text)
{
#ifdef VBLANK_LATE_CONSOLE
	/* On a console the debug port is the cartridge's space, where a SAROO may be: nothing is written there */
	(void)text;
#else
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
#endif
}

#ifdef VBLANK_LATE_CONSOLE
/* Each case's V-blank-ins, V-blank-outs and callbacks held past the blank, for the page: the text screen starts after
 * the last case, so that its own work in the V blank is in none of them */
static uint32_t _counts[CASE_COUNT][3];

static void __noreturn
_page(void)
{
	bool controls = true;

	probe_video_init();
	probe_begin("vblank_late 0.2.0 (#1006, #1011)");
	probe_line("%-11s%6s%6s%6s", "case", "ins", "outs", "past");
	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const uint32_t * const counts = _counts[i];

		probe_line("%-11s%6lu%6lu%6lu", _cases[i].name, counts[0], counts[1], counts[2]);
		/* SGL's write to IST puts the V-blank-out's bit to 0: the case that must lose them */
		if (_cases[i].ist == IST_SGL) {
			controls = controls && (counts[1] < counts[0]);
		} else if (i == 0) {
			controls = controls && (counts[1] == counts[0]);
		}
	}
	probe_line("//? how many outs \"field\" keeps");
	probe_end(controls);
}
#endif

/* scu_ic_status_chg before #1006: what rose between the read and the write was written 0 */
static void
_status_chg_old(uint32_t and_mask, uint32_t or_mask)
{
	volatile uint32_t * const reg_ist = (volatile uint32_t *)SCU(IST);

	*reg_ist = (*reg_ist & and_mask) | or_mask;
}

static void
_step(hold_t hold)
{
	if (hold == HOLD_CHG) {
		scu_ic_status_chg(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
	} else if (hold == HOLD_CHG_OLD) {
		_status_chg_old(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
	}
}

/* The same call with the V-blank-out between its read and its write by construction (#1185): the write waits for the bit
 * in IST, where it stays, masked by the BIOS's trampoline. Left to the loop's timing, whether any call was over it
 * depended on where the bus's waits came, and on saturn-chevoz a9ed3799 none was */
static void
_status_chg_old_span(uint32_t and_mask, uint32_t or_mask)
{
	volatile uint32_t * const reg_ist = (volatile uint32_t *)SCU(IST);

	const uint32_t ist = *reg_ist;
	const uint16_t start = cpu_frt_count_get();

	while (((*reg_ist & SCU_IC_IST_VBLANK_OUT) == 0) &&
	    ((uint16_t)(cpu_frt_count_get() - start) < SPAN_LIMIT_TICKS)) {
	}

	if (((ist & SCU_IC_IST_VBLANK_OUT) == 0) && ((*reg_ist & SCU_IC_IST_VBLANK_OUT) != 0)) {
		_spans++;
	}

	*reg_ist = (ist & and_mask) | or_mask;
}

static void
_ticks_wait(uint16_t ticks)
{
	const uint16_t start = cpu_frt_count_get();

	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
	}
}

/* chg_old's calls up to `place` ticks into the callback, and there the one over the V-blank-out */
static void
_old_span(uint16_t place)
{
	const uint16_t start = cpu_frt_count_get();

	while ((uint16_t)(cpu_frt_count_get() - start) < place) {
		_step(HOLD_CHG_OLD);
	}

	_status_chg_old_span(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);
}

/* From inside the V blank until PAST_TICKS after its end */
static void
_blank_pass(hold_t hold)
{
	while (vdp2_tvmd_vblank_in()) {
		_step(hold);
	}

	_ticks_wait(PAST_TICKS);
}

static void
_held(void *work __unused)
{
	_ins++;

	if (_ins > HELD_FIELDS) {
		return;
	}

	const hold_t hold = _hold;

	if (hold == HOLD_CHG_OLD) {
		_old_span((uint16_t)(((_ins - 1) % SPAN_PLACES) * SPAN_PLACE_TICKS));
	}

	_blank_pass(hold);

	if (hold == HOLD_FIELD) {
		while (!vdp2_tvmd_vblank_in()) {
		}
		_blank_pass(hold);
	}

	if (!vdp2_tvmd_vblank_in()) {
		_past++;
	}
}

static void
_out(void *work __unused)
{
	_outs++;
}

static void
_case_run(const test_case_t *test)
{
	/* In the display, past the V-blank-out, so that both counts start together */
	vdp2_tvmd_vblank_in_next_wait(1);
	vdp2_tvmd_vblank_out_wait();
	_ticks_wait(PAST_TICKS);

	_hold = test->hold;
	_ins = 0;
	_outs = 0;
	_past = 0;
	_spans = 0;

	switch (test->place) {
	case PLACE_IN:
		vdp_sync_vblank_out_set(_out, NULL);
		vdp_sync_vblank_in_set(_held, NULL);
		break;
	case PLACE_AFTER:
		vdp_sync_vblank_out_set(_out, NULL);
		vdp_sync_vblank_in_after_set(_held, NULL);
		break;
	case PLACE_FRAME:
		vdp_frame_init(&_frame, 1);
		_frame.after_ist_write = (test->ist != 0);
		_frame.after_ist = test->ist;
		_frame.after_pass = test->pass;
		vdp_frame_after_set(&_frame, _held, NULL);
		vdp_frame_out_set(&_frame, _out, NULL);
		vdp_frame_start(&_frame);
		break;
	}

	while (_ins < (HELD_FIELDS + QUIET_FIELDS)) {
	}
	/* The last V-blank-in's own V-blank-out */
	vdp2_tvmd_vblank_out_wait();
	_ticks_wait(PAST_TICKS);

	const uint32_t ins = _ins;
	const uint32_t outs = _outs;

	vdp_frame_stop();

	char line[LINE_SIZE];

	(void)snprintf(line, sizeof(line), "case %s ins=%lu outs=%lu past=%lu spans=%lu\n", test->name, ins, outs,
	    _past, _spans);
	_print(line);
#ifdef VBLANK_LATE_CONSOLE
	uint32_t * const counts = _counts[test - _cases];

	counts[0] = ins;
	counts[1] = outs;
	counts[2] = _past;
#endif
}

int
main(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		_case_run(&_cases[i]);
	}

	_print("done\n");
#ifdef VBLANK_LATE_CONSOLE
	_page();
#endif

	while (true) {
	}
}

void
user_init(void)
{
	smpc_peripheral_init();
}
