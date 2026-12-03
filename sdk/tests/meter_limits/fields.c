/**
 *    Name:         fields.c
 *    Description:  The performance meter's field count past its three digits (#29): a frame of 999 fields and one of
 *                  1005, each left without an update, whose first row the program writes to Mednafen's debug port with
 *                  the frame's own count; meter_limits.py checks the row against it.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>

#include <perf_meter.h>

// The most the field's three digits hold, and a frame past it.
#define FRAME_FIELDS_MOST	999
#define FRAME_FIELDS_PAST	1005

// A frame of `fields` fields with nothing in it, and the row the meter makes of it.
static void
_frame_run(uint32_t fields)
{
	perf_meter_frame_t frame;

	// A new frame, from just after a VBLANK-IN.
	vdp2_tvmd_vblank_in_next_wait(1);
	perf_meter_update();
	vdp2_tvmd_vblank_in_next_wait(fields);

	// Shown from here, so the next update takes this frame's figures and the one after makes the first row of them.
	perf_meter_shown_set(true);
	perf_meter_update();
	perf_meter_frame_get(&frame);
	perf_meter_update();

	dbgio_printf("meter_limits fields %lu row [%s]\n", (unsigned long)frame.fields,
	    perf_meter_row_get(PERF_METER_ROW_FRAME));
	dbgio_flush();

	perf_meter_shown_set(false);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	const perf_meter_config_t config = {
		.output = PERF_METER_OUTPUT_PROGRAM
	};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	vdp2_sync();
	vdp2_sync_wait();

	perf_meter_init(&config);

	_frame_run(FRAME_FIELDS_MOST);
	_frame_run(FRAME_FIELDS_PAST);

	dbgio_printf("meter_limits done\n");
	dbgio_flush();

	for (;;) {
	}
}
