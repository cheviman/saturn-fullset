/**
 *    Name:         main.c
 *    Description:  The profiling zones' sample (#693): three zones of known length, busy loops whose cycles the
 *                  SH7604 manual's timings give, run on the master and on the slave at the same time for a few
 *                  frames. sdk/tests/profile_zones.py builds it with PROFILE and without, and checks the trace
 *                  chevoz_headless --zones writes, the frames and the binary.
 *    Version:      0.1.1
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *                  13-12-2026 (0.1.1: the slave settles before its round, #758)
 *    Author:       Sebastian Toyos
 *
 *    The zones' macros, PROFILE_ZONE, PROFILE_BEGIN and PROFILE_END, are each alone on a line: profile_zones.py
 *    builds a copy of this file with those lines left empty, whose binary without PROFILE must be this one's byte
 *    for byte. Nothing here may use
 *    __FILE__ (an assert would): the copy has another path.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include <sys/profile.h>

#include "profile_zones_test.h"

// sdk/tests/frt_perf/loops.sx's loops, with the iteration count in R4.
void frt_perf_loop_nops(uint32_t iterations);
void frt_perf_loop_branches(uint32_t iterations);

// The slave's round is over. In the cache-through partition, since the master polls it while the slave writes it.
static volatile bool _slave_done __uncached;

// One round: the three zones, at interrupt level 15 so no handler runs inside one. A zone holds a loop's call
// and nothing else, so its length is the loop's and the zone's own cost (<sys/profile.h>).
static void
_round(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	{
		PROFILE_ZONE(PROFILE_ZONES_0_NAME);
		frt_perf_loop_nops(PROFILE_ZONES_0_ITERATIONS);
	}

	PROFILE_BEGIN(PROFILE_ZONES_1_NAME);
	frt_perf_loop_branches(PROFILE_ZONES_1_ITERATIONS);
	PROFILE_END(PROFILE_ZONES_1_NAME);

	PROFILE_BEGIN(PROFILE_ZONES_2_NAME);
	frt_perf_loop_nops(PROFILE_ZONES_2_ITERATIONS);
	PROFILE_END(PROFILE_ZONES_2_NAME);

	cpu_intc_mask_set(mask);
}

static void
_slave_entry(void)
{
	// Off the bus the master still uses after the notify (profile_zones_test.h).
	frt_perf_loop_nops(PROFILE_ZONES_SLAVE_SETTLE_ITERATIONS);
	_round();

	_slave_done = true;
}

void
main(void)
{
	cpu_dual_slave_set(_slave_entry);

	for (uint32_t frame = 0; frame < PROFILE_ZONES_FRAMES; frame++) {
		vdp2_tvmd_vblank_in_next_wait(1);

		_slave_done = false;
		cpu_dual_slave_notify();
		_round();

		while (!_slave_done) {
		}
	}

	// The screen, after the rounds: dbgio's flush is a CPU-DMAC transfer, which would share the bus with a zone.
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("profile_zones: %u rounds done\n", PROFILE_ZONES_FRAMES);

	while (true) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}
