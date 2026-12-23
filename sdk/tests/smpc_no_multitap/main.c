/**
 *    Name:         main.c
 *    Description:  The pads read with SMPC_PERIPHERAL_NO_MULTITAP() (#919): prints, over the master's SCI, what input.h
 *                  and smpc_peripheral_digital_port() give after each collection, whenever it changes.
 *                  smpc_no_multitap.py drives the two ports with --input and checks the lines. With NO_MULTITAP 0 (the
 *                  control disc) the driver keeps its default storage.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#if NO_MULTITAP
SMPC_PERIPHERAL_NO_MULTITAP();
#endif

/* The most one line holds: 12 devices of 40 characters and the getter's */
#define LINE_SIZE		576

static void
_line_make(char *line)
{
	uint32_t length = (uint32_t)snprintf(line, LINE_SIZE, "n=%u", (unsigned int)input_count());

	for (uint8_t i = 0; i < input_count(); i++) {
		const input_device_t * const device = input_get(i);

		length += (uint32_t)snprintf(&line[length], LINE_SIZE - length, " p%u.%u id=%02x h=%04x p=%04x r=%04x a=%02x,%02x,%02x,%02x",
		    (unsigned int)device->port, (unsigned int)device->connector, (unsigned int)device->id,
		    (unsigned int)device->held, (unsigned int)device->pressed, (unsigned int)device->released,
		    (unsigned int)device->axis[INPUT_AXIS_X], (unsigned int)device->axis[INPUT_AXIS_Y],
		    (unsigned int)device->axis[INPUT_AXIS_R], (unsigned int)device->axis[INPUT_AXIS_L]);
	}

	/* Port 1 as the driver holds it: its bytes and, behind them, the collection before's */
	smpc_peripheral_digital_t digital;

	smpc_peripheral_digital_port(1, &digital);

	if (digital.connected != 0) {
		(void)snprintf(&line[length], LINE_SIZE - length, " d1=%04x,%04x", (unsigned int)digital.pressed.raw,
		    (unsigned int)digital.previous.pressed.raw);
	} else {
		(void)snprintf(&line[length], LINE_SIZE - length, " d1=-");
	}
}

int
main(void)
{
	static char line[LINE_SIZE];
	static char last[LINE_SIZE];

	input_init();

	while (true) {
		if (input_update()) {
			_line_make(line);

			if (strcmp(line, last) != 0) {
				(void)strcpy(last, line);
				printf("%s\n", line);
			}
		}

		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
