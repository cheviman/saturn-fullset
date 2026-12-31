/**
 *    Name:         main.c
 *    Description:  The input sample (#36): draws one panel per device Janus's input layer reports, on both ports
 *                  and through a SATURN 6P multitap, the Stunner included: port, connector, kind, ID, buttons,
 *                  axes, the keyboard's key and locks, the mouse's movement and the Stunner's latched H/V
 *                  counters, as a grid of cells framecheck.py checks; the bit map is a plane of the 2D layer
 *                  (#122). The back screen goes white while a Stunner's trigger is held: the gun only sees a
 *                  bright screen (Stunner bulletin, "Reading Coordinates"). The panel of a keyboard on port
 *                  1 has the last character it typed too (input_text_update, #1260).
 *    Version:      0.3.0
 *    Created:      18-11-2026
 *    Modified:     31-12-2026 (0.3.0: the typed character, #1260);
 *                  25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>

// make_expected.py holds the same layout; change one, change the other.
#define CELL_SIZE 4
#define CELL_PITCH 6
#define GRID_TOP 6
#define PANELS 7
#define PANEL_PITCH 5   // grid rows from one panel to the next: its four rows and a blank one

#define BITMAP_WIDTH 512
#define BITMAP_HEIGHT 256

#define AXIS_BITS 8
#define MOUSE_MAX 255

// Each field of a panel: the panel's row it is on, its first column and its cells, most significant bit first.
#define FIELD_PORT_ROW 0
#define FIELD_PORT_COLUMN 0
#define FIELD_PORT_BITS 2
#define FIELD_CONNECTOR_ROW 0
#define FIELD_CONNECTOR_COLUMN 3
#define FIELD_CONNECTOR_BITS 3
#define FIELD_KIND_ROW 0
#define FIELD_KIND_COLUMN 7
#define FIELD_KIND_BITS 4
#define FIELD_ID_ROW 0
#define FIELD_ID_COLUMN 12
#define FIELD_ID_BITS 8
#define FIELD_HELD_ROW 0
#define FIELD_HELD_COLUMN 21
#define FIELD_HELD_BITS 21
#define FIELD_LOCKS_ROW 0
#define FIELD_LOCKS_COLUMN 43
#define FIELD_LOCKS_BITS 3
#define FIELD_MAKE_ROW 0
#define FIELD_MAKE_COLUMN 47
#define FIELD_BREAK_ROW 0
#define FIELD_BREAK_COLUMN 49
#define FIELD_FLAG_BITS 1   // make, break, the overflows and the Stunner's latch: one cell each

#define FIELD_X_ROW 1
#define FIELD_X_COLUMN 0
#define FIELD_Y_ROW 1
#define FIELD_Y_COLUMN 9
#define FIELD_Z_ROW 1
#define FIELD_Z_COLUMN 18
#define FIELD_R_ROW 1
#define FIELD_R_COLUMN 27
#define FIELD_L_ROW 1
#define FIELD_L_COLUMN 36
#define FIELD_KEY_ROW 1
#define FIELD_KEY_COLUMN 45
#define FIELD_KEY_BITS 8

#define FIELD_X2_ROW 2
#define FIELD_X2_COLUMN 0
#define FIELD_Y2_ROW 2
#define FIELD_Y2_COLUMN 9
#define FIELD_Z2_ROW 2
#define FIELD_Z2_COLUMN 18
#define FIELD_MOUSE_X_ROW 2
#define FIELD_MOUSE_X_COLUMN 27
#define FIELD_MOUSE_Y_ROW 2
#define FIELD_MOUSE_Y_COLUMN 37
#define FIELD_X_OVER_ROW 2
#define FIELD_X_OVER_COLUMN 47
#define FIELD_Y_OVER_ROW 2
#define FIELD_Y_OVER_COLUMN 49

#define FIELD_GUN_LATCHED_ROW 3
#define FIELD_GUN_LATCHED_COLUMN 0
#define FIELD_GUN_H_ROW 3
#define FIELD_GUN_H_COLUMN 2
#define FIELD_GUN_H_BITS 10
#define FIELD_GUN_V_ROW 3
#define FIELD_GUN_V_COLUMN 13
#define FIELD_GUN_V_BITS 10

// The last character typed, a keyboard's on port 1 only.
#define FIELD_TEXT_ROW 3
#define FIELD_TEXT_COLUMN 24
#define FIELD_TEXT_BITS 8

// A mouse movement: its sign's cell, then the magnitude's cells.
#define MOUSE_SIGN_COLUMN 0
#define MOUSE_BITS_COLUMN 1

#define COLOR_ON RGB1555(1, 31, 31, 31)
#define COLOR_OFF RGB1555(1, 0, 0, 12)
#define BACK_COLOR RGB1555(1, 4, 4, 4)
#define GUN_FLASH_COLOR RGB1555(1, 31, 31, 31)
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

static plane_layer_t layer;

static void
draw_cell(volatile uint16_t *bitmap, uint32_t column, uint32_t grid_row, rgb1555_t color)
{
	uint32_t x = column * CELL_PITCH;
	uint32_t y = GRID_TOP + grid_row * CELL_PITCH;

	for (uint32_t dy = 0; dy < CELL_SIZE; dy++) {
		for (uint32_t dx = 0; dx < CELL_SIZE; dx++) {
			bitmap[(y + dy) * BITMAP_WIDTH + x + dx] = color.raw;
		}
	}
}

static void
draw_bits(volatile uint16_t *bitmap, uint32_t column, uint32_t grid_row, uint32_t value, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		uint32_t bit = (count - 1) - i;
		rgb1555_t color = (value & (1U << bit)) ? COLOR_ON : COLOR_OFF;
		draw_cell(bitmap, column + i, grid_row, color);
	}
}

static void
draw_sign_magnitude(volatile uint16_t *bitmap, uint32_t column, uint32_t grid_row, int32_t value)
{
	uint32_t abs_val = value < 0 ? (uint32_t)(-value) : (uint32_t)value;
	if (abs_val > MOUSE_MAX) {
		abs_val = MOUSE_MAX;
	}

	rgb1555_t sign_color = (value < 0) ? COLOR_ON : COLOR_OFF;
	draw_cell(bitmap, column + MOUSE_SIGN_COLUMN, grid_row, sign_color);
	draw_bits(bitmap, column + MOUSE_BITS_COLUMN, grid_row, abs_val, AXIS_BITS);
}

// One device's panel, its rows from grid row panel * PANEL_PITCH.
static void
draw_panel(volatile uint16_t *bitmap, uint32_t panel, const input_device_t *dev, char typed)
{
	const uint32_t top = panel * PANEL_PITCH;

	draw_bits(bitmap, FIELD_PORT_COLUMN, top + FIELD_PORT_ROW, dev->port, FIELD_PORT_BITS);
	draw_bits(bitmap, FIELD_CONNECTOR_COLUMN, top + FIELD_CONNECTOR_ROW, dev->connector, FIELD_CONNECTOR_BITS);
	draw_bits(bitmap, FIELD_KIND_COLUMN, top + FIELD_KIND_ROW, dev->kind, FIELD_KIND_BITS);
	draw_bits(bitmap, FIELD_ID_COLUMN, top + FIELD_ID_ROW, dev->id, FIELD_ID_BITS);
	draw_bits(bitmap, FIELD_HELD_COLUMN, top + FIELD_HELD_ROW, dev->held, FIELD_HELD_BITS);
	draw_bits(bitmap, FIELD_LOCKS_COLUMN, top + FIELD_LOCKS_ROW, dev->locks, FIELD_LOCKS_BITS);
	draw_bits(bitmap, FIELD_MAKE_COLUMN, top + FIELD_MAKE_ROW, dev->key_make, FIELD_FLAG_BITS);
	draw_bits(bitmap, FIELD_BREAK_COLUMN, top + FIELD_BREAK_ROW, dev->key_break, FIELD_FLAG_BITS);

	draw_bits(bitmap, FIELD_X_COLUMN, top + FIELD_X_ROW, dev->axis[INPUT_AXIS_X], AXIS_BITS);
	draw_bits(bitmap, FIELD_Y_COLUMN, top + FIELD_Y_ROW, dev->axis[INPUT_AXIS_Y], AXIS_BITS);
	draw_bits(bitmap, FIELD_Z_COLUMN, top + FIELD_Z_ROW, dev->axis[INPUT_AXIS_Z], AXIS_BITS);
	draw_bits(bitmap, FIELD_R_COLUMN, top + FIELD_R_ROW, dev->axis[INPUT_AXIS_R], AXIS_BITS);
	draw_bits(bitmap, FIELD_L_COLUMN, top + FIELD_L_ROW, dev->axis[INPUT_AXIS_L], AXIS_BITS);
	draw_bits(bitmap, FIELD_KEY_COLUMN, top + FIELD_KEY_ROW, dev->key, FIELD_KEY_BITS);

	draw_bits(bitmap, FIELD_X2_COLUMN, top + FIELD_X2_ROW, dev->axis[INPUT_AXIS_X2], AXIS_BITS);
	draw_bits(bitmap, FIELD_Y2_COLUMN, top + FIELD_Y2_ROW, dev->axis[INPUT_AXIS_Y2], AXIS_BITS);
	draw_bits(bitmap, FIELD_Z2_COLUMN, top + FIELD_Z2_ROW, dev->axis[INPUT_AXIS_Z2], AXIS_BITS);
	// The movement of the last report as the device carries it. Not a sum: the emulator repeats the
	// injected movement in every report while its field is set (system_bus.cpp _reportMouse), a mouse
	// moving at a steady speed, so a sum would only show how many reports went by.
	draw_sign_magnitude(bitmap, FIELD_MOUSE_X_COLUMN, top + FIELD_MOUSE_X_ROW, dev->mouse_x);
	draw_sign_magnitude(bitmap, FIELD_MOUSE_Y_COLUMN, top + FIELD_MOUSE_Y_ROW, dev->mouse_y);
	draw_bits(bitmap, FIELD_X_OVER_COLUMN, top + FIELD_X_OVER_ROW, dev->mouse_x_over, FIELD_FLAG_BITS);
	draw_bits(bitmap, FIELD_Y_OVER_COLUMN, top + FIELD_Y_OVER_ROW, dev->mouse_y_over, FIELD_FLAG_BITS);

	draw_bits(bitmap, FIELD_GUN_LATCHED_COLUMN, top + FIELD_GUN_LATCHED_ROW, dev->gun_latched, FIELD_FLAG_BITS);
	draw_bits(bitmap, FIELD_GUN_H_COLUMN, top + FIELD_GUN_H_ROW, dev->gun_h, FIELD_GUN_H_BITS);
	draw_bits(bitmap, FIELD_GUN_V_COLUMN, top + FIELD_GUN_V_ROW, dev->gun_v, FIELD_GUN_V_BITS);
	draw_bits(bitmap, FIELD_TEXT_COLUMN, top + FIELD_TEXT_ROW, (uint8_t)typed, FIELD_TEXT_BITS);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	static const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_32768,
			.bitmap = true,
			.picture = NULL,
			.picture_width = BITMAP_WIDTH,
			.picture_height = BITMAP_HEIGHT,
			.priority = 1,
			.opaque = false,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = VDP2_VRAM_BANK_A0
		}
	};

	plane_layer_set(&layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);

	input_init();

	volatile uint16_t *bitmap = (volatile uint16_t *)(uintptr_t)plane_vram_get(&layer, VDP2_SCRN_NBG0);

	// A panel after the last device: all its cells off, so a device that went away leaves nothing behind.
	static const input_device_t neutral_device = {
		.kind = INPUT_KIND_NONE,
	};

	uint16_t back_color = BACK_COLOR.raw;

	// Port 1's keyboard: its Shift keys, and the last character it typed.
	static input_text_t text;
	char typed = 0;

	while (true) {
		// Janus issues the INTBACK at VBLANK-IN and the SMPC collects after VBLANK-OUT (ST-169, without
		// acquisition time optimization), so each update reads the collection of the blanking before it,
		// once per frame.
		// Only a new collection: after a false the device still has the last key and make.
		if (input_update()) {
			const char character = input_text_update(&text, input_find(1, 0));

			if (character != 0) {
				typed = character;
			}
		}

		const uint8_t count = input_count();
		bool flash = false;

		for (uint32_t panel = 0; panel < PANELS; panel++) {
			const input_device_t *dev = (panel < count) ? input_get(panel) : &neutral_device;

			const bool typing = (dev->kind == INPUT_KIND_KEYBOARD) && (dev->port == 1) && (dev->connector == 0);

			draw_panel(bitmap, panel, dev, typing ? typed : 0);

			if ((dev->kind == INPUT_KIND_GUN) && ((dev->held & INPUT_TRIGGER) != 0)) {
				flash = true;
			}
		}

		const rgb1555_t color = flash ? GUN_FLASH_COLOR : BACK_COLOR;
		if (color.raw != back_color) {
			vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, color);
			back_color = color.raw;
		}

		vdp2_sync();
		vdp2_sync_wait();
	}
}
