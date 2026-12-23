/**
 *    Name:         main.c
 *    Description:  How many fields bring a new reading of the pads to a program that runs at one field a frame (#423),
 *                  for a console's screen; then what the pad holds, live
 *    Version:      0.1.0
 *    Created:      23-12-2026
 *    Modified:     23-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Until #423 a completed INTBACK stopped the next one, and input_update() had something new every other field only.
 *    The console was never asked: its Pong ran at two fields a frame then, and since it runs at one (12-12-2026) a
 *    video shows the speed, not the readings. Here each frame waits one V-blank and counts whether input_update() had
 *    a new reading, the fields counted apart by the V-blank-in's callback.
 *
 *    The control (PAD_RATE_CONTROL) waits a field more each frame, so it has half the readings the fields could bring.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <input.h>

// 600 fields, 10 s, after a second for the first readings
#define FIELDS		600
#define WARM_UP		60

// What the run may lack at its two ends
#define ENDS		1

static volatile uint32_t _fields;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_frame_wait(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2;2Hpad_rate 0.1.0 (#423)\x1b[4;2Hmeasuring, 10 seconds...");
	dbgio_flush();
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	input_init();

	for (uint32_t i = 0; i < WARM_UP; i++) {
		_frame_wait();
		(void)input_update();
	}

	const uint32_t first = _fields;
	uint32_t frames = 0;
	uint32_t readings = 0;

	while ((_fields - first) < FIELDS) {
		_frame_wait();
#ifdef PAD_RATE_CONTROL
		_frame_wait();
#endif
		frames++;
		if (input_update()) {
			readings++;
		}
	}

	const uint32_t fields = _fields - first;
	const bool ok = (readings + ENDS) >= fields;

	dbgio_printf("\x1b[2J\x1b[2;2Hpad_rate 0.1.0 (#423)");
	dbgio_printf("\x1b[5;2Hfields        %lu", (unsigned long)fields);
	dbgio_printf("\x1b[6;2Hframes        %lu", (unsigned long)frames);
	dbgio_printf("\x1b[7;2Hpad readings  %lu", (unsigned long)readings);
	dbgio_printf("\x1b[10;2H%s", ok ? "ALL OK" : "FAIL");
	dbgio_printf("\x1b[13;2Hpress the buttons:");
	dbgio_flush();
	_frame_wait();

	printf("pad_rate fields=%lu frames=%lu readings=%lu\n", (unsigned long)fields, (unsigned long)frames,
	    (unsigned long)readings);

	while (true) {
		(void)input_update();

		const input_device_t * const device = (input_count() > 0) ? input_get(0) : NULL;

		if (device == NULL) {
			dbgio_printf("\x1b[15;2Hno pad       ");
		} else {
			dbgio_printf("\x1b[15;2Hpad held %04X", (unsigned int)device->held);
		}
		dbgio_flush();
		_frame_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
