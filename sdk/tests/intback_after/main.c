/**
 *    Name:         main.c
 *    Description:  The test program of #835: the INTBACK sent after the V-blank-in callbacks (smpc_peripheral_intback_t's
 *                  after_callbacks), inside ST-169-R1's window, or not at all. intback_after.py reads the native's
 *                  --events.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <cpu/frt.h>

#include <stdint.h>

//ok, 16-12-2026
/* 0, the option, with none sent past the window; 1, a control that sends past it from missed; 2, a control without the
 * option, sent at VBLANK-IN */
#ifndef VARIANT
#define VARIANT (0)
#endif

/* The callback's time in us, one a field in turn: nothing, ending before V-BLANK-OUT, ending past it (NTSC with 224
 * lines: a V blank of 39 lines of 63.5 us, 2.5 ms; ST-058-R2, TVMD) */
#define SPIN_US { 0, 1500, 3500 }

/* A read of the SCU's version register marks the callback's start and end in the native's --events */
#define MARK() ((void)*(volatile uint32_t *)0x25FE00C8UL)

static uint32_t _calls;

static void
_vblank_in(void *work)
{
	(void)work;

	static const uint32_t spins[] = SPIN_US;

	MARK();

	const uint16_t start = cpu_frt_count_get();
	const uint16_t ticks = (uint16_t)((spins[_calls % 3] * cpu_frt_count_1ms_get()) / 1000);

	while ((uint16_t)(cpu_frt_count_get() - start) < ticks) {
	}

	MARK();

	_calls++;
}

int
main(void)
{
	static const smpc_peripheral_intback_t intback = {
		.status = false,
		.optimized = true,
		.ports_15byte = true,
		.after_callbacks = (VARIANT != 2),
		.missed = (VARIANT == 1) ? smpc_peripheral_intback_issue : NULL
	};

	smpc_peripheral_intback_set(&intback);

	vdp_sync_vblank_in_set(_vblank_in, NULL);

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);

		smpc_peripheral_process();
	}

	return 0;
}

void
user_init(void)
{
	smpc_peripheral_init();

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE),
	    RGB1555(1, 0, 0, 0));

	vdp2_tvmd_display_set();
}
