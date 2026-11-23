/**
 *    Name:         main.c
 *    Description:  The libtga sample: a TGA image held in the program, decoded with libtga and shown as a
 *                  VDP2 bitmap on NBG0, four colours its expected.json checks; the bit map is a plane of the
 *                  2D layer (#122).
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <scroll_plane.h>
#include <tga.h>

// The 512x256 bit map NBG0 shows the picture in.
#define BITMAP_WIDTH 512
#define BITMAP_HEIGHT 256

// 0xF8 is 31 in 5 bits, so each colour is exact in RGB555.
#define TGA_RUN16(r, g, b) 0x8F, b, g, r
#define TGA_ROW_RED_GREEN TGA_RUN16(0xF8, 0, 0), TGA_RUN16(0, 0xF8, 0)
#define TGA_ROW_BLUE_WHITE TGA_RUN16(0, 0, 0xF8), TGA_RUN16(0xF8, 0xF8, 0xF8)
#define TGA_ROWS_4(...) __VA_ARGS__, __VA_ARGS__, __VA_ARGS__, __VA_ARGS__
#define TGA_ROWS_16(...) TGA_ROWS_4(__VA_ARGS__), TGA_ROWS_4(__VA_ARGS__), TGA_ROWS_4(__VA_ARGS__), TGA_ROWS_4(__VA_ARGS__)

// Image type 10 is RLE true colour; the descriptor 0x20 puts the origin at the top left,
// which libtga requires.
static const uint8_t tga_image[] = {
	0x00, 0x00, 0x0A,
	0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x20, 0x00, 0x20, 0x00,
	0x18, 0x20,
	TGA_ROWS_16(TGA_ROW_RED_GREEN),
	TGA_ROWS_16(TGA_ROW_BLUE_WHITE)
};
_Static_assert(sizeof(tga_image) == 18 + 32 * 2 * 4, "TGA image size mismatch");

static uint16_t __aligned(4) decoded[32 * 32];

// The picture's top-left dot in the 512-wide bit map: the layer scrolls the plane by -X, -Y to put it there.
#define PICTURE_X 144
#define PICTURE_Y 96

static plane_layer_t layer;

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 8, 8, 8));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	// tga_read fills in the rest. Black is libtga's transparent colour here, and no pixel of the image is
	// black: all four quadrants come out opaque (bit 15 set).
	tga_t tga = {
		.tga_options = {
			.transparent_pixel = 0,
			.msb = false
		}
	};

	if (tga_read(&tga, tga_image) != TGA_FILE_OK) {
		while (true) {
		}
	}

	// It returns the number of pixels it wrote, or an error: anything but the whole image stops here.
	if (tga_image_decode(&tga, decoded) != 32 * 32) {
		while (true) {
		}
	}

	static const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_32768,
			.bitmap = true,
			.picture = decoded,
			.picture_width = 32,
			.picture_height = 32,
			.palette_count = 0,
			.priority = 1,
			.opaque = false,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = VDP2_VRAM_BANK_A0
		}
	};

	plane_layer_set(&layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	plane_scroll_set(&layer, VDP2_SCRN_NBG0, FIX16(-PICTURE_X), FIX16(-PICTURE_Y));

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}
