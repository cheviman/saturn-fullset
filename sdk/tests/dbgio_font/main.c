/**
 *    Name:         main.c
 *    Description:  A program's own line of text with Janus's 8x8 font by its public name (#1028): dbgio_font_default_get's
 *                  dots expanded to 4 bits a dot in an NBG0 bitmap. dbgio is never started. dbgio_font.py reads the
 *                  line from the frame and compares it with font/default_font.c.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.1.1: bit 0 is the left dot, and letters whose mirror is no letter)
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <string.h>

#include <vdp.h>
#include <dbgio.h>

/* Every shape of the font a line of 40 columns has room for; dbgio_font.py has the same text */
#define TEXT		"FILING... don't turn off #1028 @~{}\x01\xDB\xFF"
#define TEXT_X		16
#define TEXT_Y		24

#define BITMAP		VDP2_VRAM_ADDR(0, 0)
#define BITMAP_WIDTH	512
#define BITMAP_HEIGHT	256
#define STRIDE		(BITMAP_WIDTH / 2)
#define PALETTE		VDP2_CRAM_ADDR(0)
#define INK		RGB1555(1, 31, 31, 31)

static void
_text_draw(const char *text)
{
	const dbgio_font_t * const font = dbgio_font_default_get();
	volatile uint8_t *cell = (volatile uint8_t *)(BITMAP + (TEXT_Y * STRIDE) + (TEXT_X / 2));

	for (; *text != '\0'; text++, cell += DBGIO_FONT_DEFAULT_SIZE / 2) {
		const uint8_t * const glyph = &font->cg[(uint8_t)*text * DBGIO_FONT_DEFAULT_GLYPH_BYTES];

		for (uint32_t y = 0; y < DBGIO_FONT_DEFAULT_SIZE; y++) {
			for (uint32_t x = 0; x < (DBGIO_FONT_DEFAULT_SIZE / 2); x++) {
				const uint8_t dots = glyph[y] >> (x * 2);

				cell[(y * STRIDE) + x] = (uint8_t)(((dots & 1) << 4) | ((dots >> 1) & 1));
			}
		}
	}
}

int
main(void)
{
	const vdp2_scrn_bitmap_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
		.palette_base = PALETTE,
		.bitmap_base = BITMAP
	};
	/* One read a cycle for 16 colours (ST-058-R2 table 3.3), the rest for the CPU */
	vdp2_vram_cycp_bank_t reads = { .raw = 0 };

	reads.t0 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t1 = reads.t2 = reads.t3 = VDP2_VRAM_CYCP_CPU_RW;
	reads.t4 = reads.t5 = reads.t6 = reads.t7 = VDP2_VRAM_CYCP_CPU_RW;

	memset((void *)BITMAP, 0, STRIDE * BITMAP_HEIGHT);
	((volatile uint16_t *)PALETTE)[1] = INK.raw;
	_text_draw(TEXT);

	vdp2_scrn_bitmap_format_set(&format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 7);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &reads);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
