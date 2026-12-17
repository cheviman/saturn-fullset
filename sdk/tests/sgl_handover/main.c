/**
 *    Name:         main.c
 *    Description:  libsgl's hand-over of the VDP2 registers against spec/sgl/system.md (#571): system.md's runs
 *                  v_f1, v_f2, v_exten, v_ramctl and v_direct, slInitSystem, 8 frames, the run's write, then slSynch
 *                  in a loop; the scroll run; and the tv run, slTVOff and slTVOn in #250's steps. sgl_handover.py
 *                  reads the registers in the dump at frame 1380 and the frames' VDP2 writes in the native's
 *                  --events.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    HANDOVER_RUN is the run (CMakeLists.txt builds one disc for each):
 *    - 1, v_f1: slInitSystem's third argument 1, nothing written;
 *    - 2, v_f2: the third argument 2, nothing written;
 *    - 3, v_exten: VDP2_EXTEN = 0x0200, SaturnRingLib's ExternalSignalEnable;
 *    - 4, v_ramctl: VDP2_RAMCTL = 0x1300, what SaturnRingLib's VDP2_RAMCTL &= 0xff00 leaves of 1327;
 *    - 5, v_direct: VDP2's RAMCTL register itself (0x25F8000E) = 0x1300, the variable left alone;
 *    - 6, scroll: slScrPosNbg0(12.5, -3.25), slTVOff and slColOffsetA(1, 2, 3) once: a scroll function's and the
 *      display's registers reach VDP2 at the frame, as every register of SGL's copy does (system.md, "One frame
 *      with nothing drawn": all 144 from 000H to 11EH). Not one of system.md's runs: sgl_handover.py says so;
 *    - 7, tv: system.md's #250 steps (slTVOff's record), each step's calls between two marks and three slSynch
 *      after them, from tv_steps.h, which sgl_handover.py writes from system.md's sentence.
 *    Each write and step comes after the 8 frames, as system.md's runs make theirs.
 */

#include <stdint.h>

#include <janus.h>

#include <sgl.h>

#ifndef HANDOVER_RUN
#error "HANDOVER_RUN is set by CMakeLists.txt: the run"
#endif

#define RUN_F1		1
#define RUN_F2		2
#define RUN_EXTEN	3
#define RUN_RAMCTL	4
#define RUN_DIRECT	5
#define RUN_SCROLL	6
#define RUN_TV		7

/* system.md's runs: TV_320x224, no texture table, 8 frames before the write. */
#define TEST_TV_320X224		0x0000
#define TEST_WARM_UP		8

/* The values system.md's runs write (its table of runs). */
#define TEST_EXTEN		0x0200
#define TEST_RAMCTL		0x1300
/* VDP2's RAMCTL itself: VDP2's register base 25F80000H, RAMCTL at 00EH (ST-058-R2 16.1). */
#define TEST_VDP2_RAMCTL	0x25F8000E

/* The scroll run's arguments. */
/* 12.5 and -3.25 as FIXED, 16.16 (sl_def.h) */
#define TEST_SCROLL_X		((FIXED)0x000C8000)
#define TEST_SCROLL_Y		((FIXED)0xFFFCC000)
#define TEST_COLOR_R		1
#define TEST_COLOR_G		2
#define TEST_COLOR_B		3

/* The tv run: each step's calls between two marks, then three slSynch (system.md, slTVOff's record, #250). The mark
 * is a read of the SCU's version register (VER at 25FE00C8H; Janus's scu/map.h), which no code of Janus's or
 * libsgl's reads, as system.md's runs mark their calls (sgl_system's main.c does the same). */
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))
#define TEST_STEP_FRAMES	3
#define TEST_CALL_OFF		'F'
#define TEST_CALL_ON		'N'

#if HANDOVER_RUN == RUN_TV
#include "tv_steps.h"	/* TV_STEPS: the steps, 'F' for slTVOff and 'N' for slTVOn, in order */
#endif

/* The variables SaturnRingLib declares (system.md, #257). */
extern uint16_t VDP2_EXTEN;
extern uint16_t VDP2_RAMCTL;

#if HANDOVER_RUN == RUN_TV
static void
tv_steps(void)
{
	static const char * const steps[] = TV_STEPS;

	for (uint32_t s = 0; s < sizeof(steps) / sizeof(steps[0]); s++) {
		TEST_MARK();
		for (const char *call = steps[s]; *call != '\0'; call++) {
			if (*call == TEST_CALL_OFF) {
				slTVOff();
			} else if (*call == TEST_CALL_ON) {
				slTVOn();
			}
		}
		TEST_MARK();
		for (uint32_t k = 0; k < TEST_STEP_FRAMES; k++) {
			slSynch();
		}
	}
}
#endif

int
main(void)
{
	const int8_t frames = (HANDOVER_RUN == RUN_F2) ? 2 : 1;

	slInitSystem(TEST_TV_320X224, NULL, frames);

	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}

	switch (HANDOVER_RUN) {
	case RUN_EXTEN:
		VDP2_EXTEN = TEST_EXTEN;
		break;
	case RUN_RAMCTL:
		VDP2_RAMCTL = TEST_RAMCTL;
		break;
	case RUN_DIRECT:
		*(volatile uint16_t *)TEST_VDP2_RAMCTL = TEST_RAMCTL;
		break;
	case RUN_SCROLL:
		slScrPosNbg0(TEST_SCROLL_X, TEST_SCROLL_Y);
		slTVOff();
		slColOffsetA(TEST_COLOR_R, TEST_COLOR_G, TEST_COLOR_B);
		break;
#if HANDOVER_RUN == RUN_TV
	case RUN_TV:
		tv_steps();
		break;
#endif
	default:
		break;
	}

	for (;;) {
		slSynch();
	}

	return 0;
}
