/**
 *    Name:         main.c
 *    Description:  The libtga sample: a TGA image held in the program, decoded with libtga and shown as a
 *                  VDP2 bitmap on NBG0, four colours its expected.json checks.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <tga.h>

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

	vdp2_scrn_bitmap_format_t nbg0 = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_RGB_32768,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = 0,
		.bitmap_base = VDP2_VRAM_ADDR(0, 0x00000)
	};
	vdp2_scrn_bitmap_format_set(&nbg0);

	//? This sample's frame is checked in htmlsaturn and not yet on the console, so the cycle
	//   pattern is unproven on hardware.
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
	for (uint32_t i = 0; i < (512 * 256) / 2; i++) {
		bitmap_base[i] = 0;
	}

	for (uint32_t y = 0; y < 32; y++) {
		volatile uint16_t *dst = (volatile uint16_t *)(VDP2_VRAM_ADDR(0, 0x00000) + ((96 + y) * 512 + 144) * 2);
		for (uint32_t x = 0; x < 32; x++) {
			dst[x] = decoded[y * 32 + x];
		}
	}

	vdp2_sync();
	vdp2_sync_wait();

	while (true) {
	}
}