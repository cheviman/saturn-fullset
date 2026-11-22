/**
 *    Name:         main.c
 *    Description:  The input sample (#36): draws what Janus's input layer reads from the device on port 1, as a
 *                  grid of cells that framecheck.py checks: kind, buttons, axes, peripheral ID and the mouse's
 *                  movement.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     22-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

// make_expected.py holds the same layout; change one, change the other.
#define CELL_SIZE 12
#define CELL_PITCH 16
#define GRID_TOP 16
#define ROW_PITCH 32

#define BITMAP_WIDTH 512
#define BITMAP_HEIGHT 256

#define KIND_COUNT (INPUT_KIND_UNKNOWN + 1)
#define BUTTON_BITS 20
#define AXIS_BITS 8
#define HALF_COLUMN 10
#define MOUSE_MAX 255
#define MOUSE_SIGN_COLUMN 0
#define MOUSE_BITS_COLUMN 1

#define ROW_KIND 0
#define ROW_BUTTONS 1
#define ROW_AXES_XY 2
#define ROW_AXES_RL 3
#define ROW_AXIS_Z_ID 4
#define ROW_MOUSE 5

#define COLOR_ON RGB1555(1, 31, 31, 31)
#define COLOR_OFF RGB1555(1, 0, 0, 12)
#define BACK_COLOR RGB1555(1, 4, 4, 4)

static void
draw_cell(volatile uint16_t *bitmap, uint32_t column, uint32_t row, rgb1555_t color)
{
	uint32_t x = column * CELL_PITCH;
	uint32_t y = GRID_TOP + row * ROW_PITCH;

	for (uint32_t dy = 0; dy < CELL_SIZE; dy++) {
		for (uint32_t dx = 0; dx < CELL_SIZE; dx++) {
			bitmap[(y + dy) * BITMAP_WIDTH + x + dx] = color.raw;
		}
	}
}

static void
draw_bits(volatile uint16_t *bitmap, uint32_t column, uint32_t row, uint32_t value, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		uint32_t bit = (count - 1) - i;
		rgb1555_t color = (value & (1U << bit)) ? COLOR_ON : COLOR_OFF;
		draw_cell(bitmap, column + i, row, color);
	}
}

static void
draw_sign_magnitude(volatile uint16_t *bitmap, uint32_t column, uint32_t row, int32_t value)
{
	uint32_t abs_val = value < 0 ? (uint32_t)(-value) : (uint32_t)value;
	if (abs_val > MOUSE_MAX) {
		abs_val = MOUSE_MAX;
	}

	rgb1555_t sign_color = (value < 0) ? COLOR_ON : COLOR_OFF;
	draw_cell(bitmap, column + MOUSE_SIGN_COLUMN, row, sign_color);
	draw_bits(bitmap, column + MOUSE_BITS_COLUMN, row, abs_val, AXIS_BITS);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	vdp2_scrn_bitmap_format_t nbg0 = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_RGB_32768,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = 0,
		.bitmap_base = VDP2_VRAM_ADDR(0, 0x00000)
	};
	vdp2_scrn_bitmap_format_set(&nbg0);

	// NBG0 reads its bitmap from banks A0 and A1; the other slots are no access.
	vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

	vdp2_vram_cycp_bank_t cycp_a1 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_a1);

	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
	// DISPTP, not DISP: VDP2_SCRN_DISP_NBG0 (0x0101) also sets BGON's N0TPON, which turns the
	// transparent code off and draws the cleared pixels black instead of letting the back screen through.
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);

	// Clear the bitmap to 0 so the back screen shows through transparent pixels.
	volatile uint32_t *bitmap_base = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0x00000);
	for (uint32_t i = 0; i < (BITMAP_WIDTH * BITMAP_HEIGHT) / 2; i++) {
		bitmap_base[i] = 0;
	}

	input_init();

	volatile uint16_t *bitmap = (volatile uint16_t *)VDP2_VRAM_ADDR(0, 0x00000);

	static const input_device_t neutral_device = {
		.kind = INPUT_KIND_NONE,
	};

	while (true) {
		// Janus issues the INTBACK at VBLANK-IN and the SMPC collects after VBLANK-OUT (ST-169, without
		// acquisition time optimization), so each update reads the collection of the blanking before it,
		// once per frame.
		input_update();

		const input_device_t *dev = input_find(1, 0);
		if (dev == NULL) {
			dev = &neutral_device;
		}

		// Row 0: KIND
		for (uint32_t k = 0; k < KIND_COUNT; k++) {
			rgb1555_t color = (dev->kind == k) ? COLOR_ON : COLOR_OFF;
			draw_cell(bitmap, k, ROW_KIND, color);
		}

		// Row 1: BUTTONS
		draw_bits(bitmap, 0, ROW_BUTTONS, dev->held, BUTTON_BITS);

		// Row 2: AXES X and Y
		draw_bits(bitmap, 0, ROW_AXES_XY, dev->axis[INPUT_AXIS_X], AXIS_BITS);
		draw_bits(bitmap, HALF_COLUMN, ROW_AXES_XY, dev->axis[INPUT_AXIS_Y], AXIS_BITS);

		// Row 3: AXES R and L
		draw_bits(bitmap, 0, ROW_AXES_RL, dev->axis[INPUT_AXIS_R], AXIS_BITS);
		draw_bits(bitmap, HALF_COLUMN, ROW_AXES_RL, dev->axis[INPUT_AXIS_L], AXIS_BITS);

		// Row 4: AXIS Z and ID
		draw_bits(bitmap, 0, ROW_AXIS_Z_ID, dev->axis[INPUT_AXIS_Z], AXIS_BITS);
		draw_bits(bitmap, HALF_COLUMN, ROW_AXIS_Z_ID, dev->id, AXIS_BITS);

		// Row 5: MOUSE, the movement of the last report as the device carries it. Not a sum: htmlsaturn
		// repeats the injected movement in every report while its field is set (bus.js _reportMouse1),
		// a mouse moving at a steady speed, so a sum would only show how many reports went by.
		draw_sign_magnitude(bitmap, 0, ROW_MOUSE, dev->mouse_x);
		draw_sign_magnitude(bitmap, HALF_COLUMN, ROW_MOUSE, dev->mouse_y);

		vdp2_sync();
		vdp2_sync_wait();
	}
}
