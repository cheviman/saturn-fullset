/**
 *    Name:         text_load.c
 *    Description:  liblayer2d's text_vdp1_load on a frame list with room for one copy (#824): it must queue neither
 *                  of its two loads and keep none of its VRAM; with room for two, both, and the glyphs arrive. The
 *                  list is filled with interrupts masked, so the V-blank-in doesn't run it meanwhile. The control,
 *                  dma_text_old, asks for no room, as before (old_text.c): the glyphs' load stays queued when the
 *                  palette's is refused. sdk/tests/dma_list.py reads what the disc writes to its debug port.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <sprite_vram.h>
#include <text.h>

#include "check.h"
#include "list.h"

#if defined(DMA_TEXT_OLD)
#define DISC_NAME "dma_text_old"
#else
#define DISC_NAME "dma_text"
#endif

/* A font of two 8 by 8 glyphs of 32 bytes each, 4 bits a dot */
#define GLYPH_BYTES 32
#define GLYPH_COUNT 2

static const uint8_t _glyphs[GLYPH_COUNT * GLYPH_BYTES] __aligned(4) = {
	1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
	17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
	33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48,
	49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64
};
static const uint32_t _chars[GLYPH_COUNT] = { ' ', 'A' };
static const uint16_t _char_glyphs[GLYPH_COUNT] = { 0, 1 };
static const uint16_t _palette[SPRITE_VRAM_LUT_SIZE / 2] __aligned(4) = {
	0x8000, 0x8001, 0x8002, 0x8003, 0x8004, 0x8005, 0x8006, 0x8007,
	0x8008, 0x8009, 0x800A, 0x800B, 0x800C, 0x800D, 0x800E, 0x800F
};
static const text_font_t _font = {
	.glyphs = _glyphs,
	.chars = _chars,
	.char_glyphs = _char_glyphs,
	.widths = NULL,
	.glyph_count = GLYPH_COUNT,
	.glyph_width = 8,
	.glyph_height = 8,
	.glyph_size = GLYPH_BYTES
};

static text_vdp1_t _text;

/* With the list's room taken up to room copies, loads the font, and says whether it loaded and how many copies it
 * queued. Interrupts stay masked from the fill to the count, and the V-blank-in runs the list afterwards */
static bool
_load(uint32_t room, uint32_t *queued)
{
	const uint32_t sr_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(15);

	_list_fill(room);
	_check(vdp_dma_count_get() == (vdp_dma_capacity_get() - room), "text: room", "count", vdp_dma_count_get());
	const uint32_t count = vdp_dma_count_get();
	const bool loaded = text_vdp1_load(&_text, &_font, _palette, 0);
	*queued = vdp_dma_count_get() - count;

	cpu_intc_mask_set(sr_mask);

	return loaded;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}

int
main(void)
{
	/* Whatever Janus's start queued goes out first, so the list is empty here */
	_frame_end();

	_print("start " DISC_NAME "\n");

	(void)sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);

	uint32_t free_before = 0;
	uint32_t free_after = 0;
	uint32_t queued = 0;

	/* Room for one of the two loads: nothing queued, and nothing kept */
	(void)sprite_vram_free_get(&free_before);
	bool loaded = _load(1, &queued);
	_check(!loaded && (queued == 0), "text: refused, nothing queued", "queued", queued);
	(void)sprite_vram_free_get(&free_after);
	_check(free_after == free_before, "text: nothing kept", "free", free_after);
	_frame_end();

	/* Room for both */
	loaded = _load(2, &queued);
	_check(loaded && (queued == 2), "text: both loads queued", "queued", queued);
	_frame_end();
	_check(_vram_same((uintptr_t)_text.glyph_base, _glyphs, sizeof(_glyphs)), "text: glyphs copied", "first",
	    *(volatile uint32_t *)(uintptr_t)_text.glyph_base);

	_print("end ");
	_print_dec(_bad);
	_print("\n");

	while (true) {
	}

	return 0;
}
