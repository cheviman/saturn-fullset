/**
 *    Name:         main.c
 *    Description:  The wheel force sample (#1071): plays each force of smpc/wheel_force.h, on the wheels whose adapter
 *                  makes them. A spring, on and off; a constant force to each side, while its button is held; a shake;
 *                  and the stop. The buttons are those of whatever is on either port, so a pad on one can play the
 *                  wheel on the other. The screen says what each port has and what it is asked for.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program says a force once, or every frame, which is the same: Janus sends it to the adapter, and again every few
 *    fields, for as long as the program reads its peripherals. On a device with no force nothing is sent.
 */

#include <stdio.h>

#include <janus.h>
#include <input.h>

#define BACKGROUND_COLOR	RGB1555(1, 0, 0, 16)

// Strong enough to feel and to steer against. The adapter's own limit is SMPC_WHEEL_FORCE_MAX.
#define SPRING_STRENGTH		160
#define CONSTANT_STRENGTH	96
#define SHAKE_STRENGTH		200
#define SHAKE_HZ		20
#define SHAKE_LENGTH		50	// half a second, in hundredths

#define ESC_CURSOR_HOME		"\x1b[H"
#define ESC_CLEAR		"\x1b[2J"

static const char *
_port_text(uint8_t port)
{
	const input_device_t * const device = input_find(port, 0);

	if (smpc_wheel_force_available(port)) {
		return "a wheel with force";
	}
	if ((device != NULL) && (device->kind == INPUT_KIND_WHEEL)) {
		return "a wheel with no force";
	}
	return (device != NULL) ? "not a wheel" : "nothing";
}

void
main(void)
{
	bool spring = false;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	input_init();

	while (true) {
		input_buttons_t held = 0;
		input_buttons_t pressed = 0;

		input_update();
		for (uint32_t i = 0; i < input_count(); i++) {
			held |= input_get(i)->held;
			pressed |= input_get(i)->pressed;
		}

		if ((pressed & INPUT_A) != 0) {
			spring = !spring;
		}

		const bool left = ((held & INPUT_B) != 0);
		const bool right = !left && ((held & INPUT_C) != 0);
		const bool shake = ((pressed & INPUT_X) != 0);
		const bool stop = ((pressed & INPUT_START) != 0);

		if (stop) {
			spring = false;
		}

		for (uint8_t port = 1; port <= MAX_PORTS; port++) {
			if (stop) {
				smpc_wheel_force_stop(port);
			}
			smpc_wheel_force_spring(port, WHEEL_CENTER, spring ? SPRING_STRENGTH : 0);
			smpc_wheel_force_constant(port, left ? SMPC_WHEEL_FORCE_LEFT : SMPC_WHEEL_FORCE_RIGHT,
			    (left || right) ? CONSTANT_STRENGTH : 0);
			if (shake) {
				smpc_wheel_force_shake(port, SHAKE_STRENGTH, SHAKE_HZ, SHAKE_LENGTH);
			}
		}

		dbgio_puts(ESC_CURSOR_HOME ESC_CLEAR);
		dbgio_puts("\n  WHEEL FORCE\n\n");
		for (uint8_t port = 1; port <= MAX_PORTS; port++) {
			dbgio_printf("  port %u: %s\n", port, _port_text(port));
		}
		dbgio_puts("\n");
		dbgio_printf("  A      the spring       %s\n", spring ? "on" : "off");
		dbgio_printf("  B      to the left      %s\n", left ? "on" : "off");
		dbgio_printf("  C      to the right     %s\n", right ? "on" : "off");
		dbgio_printf("  X      a shake\n");
		dbgio_printf("  START  no force\n");
		dbgio_flush();

		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACKGROUND_COLOR);
	vdp2_tvmd_display_set();
}
