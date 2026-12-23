/**
 *    Name:         main.c
 *    Description:  A field's length in the mode slInitSystem leaves (#269), measured by the sound's clock and by the
 *                  master's, for a console's screen: sgl_field_224 is TV_320x224, sgl_field_704 TV_704x480
 *    Version:      0.1.0
 *    Created:      23-12-2026
 *    Modified:     23-12-2026
 *    Author:       Sebastian Toyos
 *
 *    TV_704x480 needs the 352 family's clock (SMPC User's Manual ST-169-R1 p. 30, CKCHG352). On the 320 family's, each
 *    field lasts 1820 / 1708 of what it should, 6.6 % more, and the FRT can't tell: the same cycles of a slower clock.
 *    The SCSP has a clock of its own, so its samples can. sgl_system.py counts them in the native's --audio; here the
 *    program does it, with the SCSP's timer B, which asks for its interrupt every 256 samples (scsp/control.h, the
 *    timers), so a person can read it on a console.
 *
 *    The FRT times both: the ticks from the first V-blank-in to the last, and from the timer's first request to its
 *    last. samples = 256 * requests * ticks of the fields / ticks of the requests. Every interrupt is masked while it
 *    polls, so a request is seen within a pass of the loop.
 *
 *    sgl_field_control is sgl_field_224 with TVMD's HRESO at 352 dots while it measures and no clock change: the fault
 *    #269 had. It must read 6.6 % more samples.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#ifndef SGL_FIELD_TV
#error "SGL_FIELD_TV is set by CMakeLists.txt: slInitSystem's first argument"
#endif

// slInitSystem's other arguments and the frames before measuring, as sgl_system's discs
#define TEST_TEXTURES		100
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

// 600 fields, 10 s; the results are given over 300, as sgl_system.py's
#define FIELDS			600
#define FIELDS_SHOWN		300

// The FRT at phi/32 wraps every 78 ms, far longer than a pass of the loop
#define FRT_CYCLES_PER_TICK	32

// Timer B counts every sample from 0 and asks at each turn of its 8 bits
#define TIMER_SAMPLES		256

// 300 fields of 263 lines by 1708 cycles of the 320 family's clock: the native's m224 (sgl_system.py). Over 1 % away
// is the wrong clock's 6.6 %, not an interlaced field's half line (0.2 %: 220,715 on the console in TV_704x480)
#define SAMPLES_EXPECTED	221141
#define SAMPLES_WINDOW		(SAMPLES_EXPECTED / 100)

// TVSTAT's VBLANK (ST-058-R2 p. 21); TVMD with DISP and HRESO 1, 352 dots (p. 15)
#define TVSTAT_VBLANK		0x0008
#define TVMD_DISP_352		0x8001

#define INTERRUPTS_MASKED	15

static TEXTURE _textures[TEST_TEXTURES] __aligned(4);

typedef struct {
	uint32_t field_ticks;
	uint32_t request_ticks;
	uint32_t requests;
} measure_t;

static void
_measure(measure_t *measure)
{
	uint32_t now = 0;
	uint32_t fields = 0;
	uint32_t field_first = 0;
	uint32_t request_first = 0;
	uint32_t request_last = 0;
	uint32_t requests = 0;

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	scsp_timb_set(scsp_timb_pack(0, 0));
	scsp_mcire_set(SCSP_INT_TIMER_B);

	uint16_t last = cpu_frt_count_get();
	bool blank = true;

	while (true) {
		const bool blank_now = (vdp2_tvmd_tvstat_get() & TVSTAT_VBLANK) != 0;
		const bool request = (scsp_mcipd_get() & SCSP_INT_TIMER_B) != 0;
		const uint16_t count = cpu_frt_count_get();

		now += (uint16_t)(count - last);
		last = count;

		if (request) {
			scsp_mcire_set(SCSP_INT_TIMER_B);
			// The first one may be left from before the timer was written
			if (requests == 1) {
				request_first = now;
			}
			request_last = now;
			requests++;
		}

		if (blank_now && !blank) {
			if (fields == 0) {
				field_first = now;
			} else if (fields == FIELDS) {
				break;
			}
			fields++;
		}
		blank = blank_now;
	}

	measure->field_ticks = now - field_first;
	measure->request_ticks = request_last - request_first;
	measure->requests = (requests < 2) ? 0 : (requests - 2);
}

int
main(void)
{
	measure_t measure;

	slInitSystem(SGL_FIELD_TV, _textures, TEST_FRAMES);
	for (uint32_t i = 0; i < TEST_WARM_UP; i++) {
		slSynch();
	}

	const uint8_t mask = cpu_intc_mask_get();

	// The sound CPU's program, the BIOS's still in TV_320x224, sets the timers for itself: 643,319 samples read with it on
	(void)smpc_smc_sndoff_call();
	cpu_intc_mask_set(INTERRUPTS_MASKED);
#ifdef SGL_FIELD_CONTROL
	MEMORY_WRITE(16, VDP2(TVMD), TVMD_DISP_352);
#endif
	_measure(&measure);
	cpu_intc_mask_set(mask);

	const uint32_t cycles = (uint32_t)(((uint64_t)measure.field_ticks * FRT_CYCLES_PER_TICK) / FIELDS);
	const uint32_t samples = (measure.request_ticks == 0) ? 0 :
	    (uint32_t)(((uint64_t)measure.requests * TIMER_SAMPLES * measure.field_ticks * FIELDS_SHOWN) /
	    ((uint64_t)measure.request_ticks * FIELDS));
	const bool ok = (samples >= (SAMPLES_EXPECTED - SAMPLES_WINDOW)) &&
	    (samples <= (SAMPLES_EXPECTED + SAMPLES_WINDOW));

	// The text needs the planes off and VRAM's timings free (sgl_events, #665), and is read in 320 by 224
	vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
	vdp2_vram_cycp_clear();
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[2;2Hsgl_field 0.1.0 (#269) %s", SGL_FIELD_NAME);
	dbgio_printf("\x1b[5;2Hsamples in %u fields %lu", FIELDS_SHOWN, (unsigned long)samples);
	dbgio_printf("\x1b[6;2H             wanted %u +- %u", SAMPLES_EXPECTED, SAMPLES_WINDOW);
	dbgio_printf("\x1b[8;2Hcycles a field        %lu", (unsigned long)cycles);
	dbgio_printf("\x1b[9;2Htimer requests        %lu", (unsigned long)measure.requests);
	dbgio_printf("\x1b[12;2H%s", ok ? "ALL OK" : "FAIL");
	dbgio_flush();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	printf("sgl_field %s samples=%lu cycles=%lu requests=%lu\n", SGL_FIELD_NAME, (unsigned long)samples,
	    (unsigned long)cycles, (unsigned long)measure.requests);

	while (true) {
	}

	return 0;
}
