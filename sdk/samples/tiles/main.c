/**
 *    Name:         main.c
 *    Description:  The tiles sample (#129): three PNGs the build converts with satasset, a 16-colour tile set
 *                  of 8x8 tiles on NBG0, a 256-colour set of 16x16 tiles on NBG1, both with their maps, and a
 *                  sprite sheet's three frames drawn by the VDP1 through their lookup table. Its frame is
 *                  checked against the PNGs' own pixels, so it fails wherever a tile kept once or flipped
 *                  is drawn wrong.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include "plane.h"
#include "big.h"
#include "sheet.h"

// The screen: 320x224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 224

// The back screen, which shows through the transparent dots: make_expected.py expects it there.
#define BACK_COLOR RGB1555(1, 8, 8, 8)
// At the end of bank B1, where nothing else of the sample lives.
#define BACK_VRAM 0x7FFFE

// Where each picture's top-left dot is on screen, and where each frame of the sheet is drawn.
// make_expected.py uses the same places: change one, change the other.
#define PLANE_X 16
#define PLANE_Y 16
#define BIG_X 16
#define BIG_Y 80
#define SPRITE_X 160
#define SPRITE_Y 40
#define SPRITE_STEP 24

// The VDP2 VRAM is four banks of 128 KB (A0, A1, B0, B1); VDP2_VRAM_ADDR takes the bank and the offset in it.
#define VDP2_BANK_SIZE 0x20000
#define VDP2_OFFSET_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// A character number counts 32 bytes of VRAM; a palette number counts 16 colour RAM words (docs/decisions.md,
// satasset's map). The maps hold both from 0, so each entry gets these bases added.
#define CHAR_BYTES 32
#define PALETTE_WORDS 16
#define PND_PALETTE_SHIFT 16

// NBG0: a blank 8x8 16-colour character (32 bytes of dot 0, the transparent code), then plane's tiles.
#define NBG0_CHAR_VRAM 0x00000
#define NBG0_BLANK_SIZE 32
#define NBG0_TILES_VRAM (NBG0_CHAR_VRAM + NBG0_BLANK_SIZE)
// NBG1: a blank 2x2 256-colour character (256 bytes of dot 0), then big's tiles.
#define NBG1_CHAR_VRAM 0x20000
#define NBG1_BLANK_SIZE 256
#define NBG1_TILES_VRAM (NBG1_CHAR_VRAM + NBG1_BLANK_SIZE)

// The pages, two-word pattern names: 64x64 of them for 1x1 characters, 32x32 for 2x2 ones (a page is 512x512
// dots either way).
#define NBG0_PAGE_VRAM 0x40000
#define NBG0_PAGE_CELLS 64
#define NBG1_PAGE_VRAM 0x60000
#define NBG1_PAGE_CELLS 32

// Where each map starts in its page: the cell its picture's top-left dot falls in.
#define NBG0_MAP_COL (PLANE_X / PLANE_TILE_SIDE)
#define NBG0_MAP_ROW (PLANE_Y / PLANE_TILE_SIDE)
#define NBG1_MAP_COL (BIG_X / BIG_TILE_SIDE)
#define NBG1_MAP_ROW (BIG_Y / BIG_TILE_SIDE)

// Colour RAM mode 1 (RGB555, 2048 colours): plane's banks from word 0, big's 256-colour bank from word 256.
#define PLANE_CRAM_WORD 0
#define BIG_CRAM_WORD 256

// The pattern name bases: the tile set's first character and the asset's first palette number.
#define NBG0_BLANK_PND (NBG0_CHAR_VRAM / CHAR_BYTES)
#define NBG0_PND_BASE (((uint32_t)(PLANE_CRAM_WORD / PALETTE_WORDS) << PND_PALETTE_SHIFT) | \
    (NBG0_TILES_VRAM / CHAR_BYTES))
#define NBG1_BLANK_PND (((uint32_t)(BIG_CRAM_WORD / PALETTE_WORDS) << PND_PALETTE_SHIFT) | \
    (NBG1_CHAR_VRAM / CHAR_BYTES))
#define NBG1_PND_BASE (((uint32_t)(BIG_CRAM_WORD / PALETTE_WORDS) << PND_PALETTE_SHIFT) | \
    (NBG1_TILES_VRAM / CHAR_BYTES))

// Priorities: the sprite above both planes (they don't overlap it, but a tie would be the manual's order).
#define NBG0_PRIORITY 3
#define NBG1_PRIORITY 2
#define SPRITE_PRIORITY 5

// VDP1 VRAM: the sheet's frames one after another, SHEET_FRAME_SIZE bytes each (a multiple of 8, CMDSRCA's
// unit), and the 16-word lookup table.
#define SHEET_VRAM 0x10000
#define SHEET_LUT_VRAM 0x18000

// The command list: the preamble's system clip, user clip and local coordinates, a sprite per frame, the end.
#define CMDT_SYSTEM_CLIP 0
#define CMDT_SPRITES 3
#define CMDT_END (CMDT_SPRITES + SHEET_FRAMES)
#define CMDT_COUNT (CMDT_END + 1)

static vdp1_cmdt_t _cmdts[CMDT_COUNT];

static void _planes_set(void);
static void _sprites_set(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_OFFSET_ADDR(BACK_VRAM), BACK_COLOR);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	_planes_set();
	_sprites_set();

	vdp2_sync();
	vdp2_sync_wait();

	// The list goes to VDP1 VRAM every frame: vdp1_sync_render draws nothing unless a list was put.
	while (true) {
		vdp1_sync_cmdt_put(_cmdts, CMDT_COUNT, CMDT_SYSTEM_CLIP);
		vdp1_sync_render();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_planes_set(void)
{
	// Banks A and B each split in two: NBG0's characters in A0, NBG1's in A1, their pages in B0 and B1. The
	// coefficient table stays in VRAM, the reset value; none is used.
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);

	// Mode 1: RGB555, 2048 colours, so a 256-colour bank fits beside plane's 16-colour ones.
	vdp2_cram_mode_set(1);

	// Colour RAM takes word or long word writes, never bytes; one word a colour, every bank whole.
	// VDP2_CRAM_ADDR takes the word index (it shifts it left once).
	volatile uint16_t * const cram_plane = (volatile uint16_t *)VDP2_CRAM_ADDR(PLANE_CRAM_WORD);
	for (uint32_t i = 0; i < PLANE_PALETTES * PLANE_COLORS; i++) {
		cram_plane[i] = plane_palette[i];
	}
	volatile uint16_t * const cram_big = (volatile uint16_t *)VDP2_CRAM_ADDR(BIG_CRAM_WORD);
	for (uint32_t i = 0; i < BIG_PALETTES * BIG_COLORS; i++) {
		cram_big[i] = big_palette[i];
	}

	// The characters: each set's blank character (every dot index 0, the transparent code), then its
	// tiles, copied 32 bits at a time (plane[] and big[] are aligned(4)).
	volatile uint32_t * const char_nbg0 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG0_CHAR_VRAM);
	for (uint32_t i = 0; i < NBG0_BLANK_SIZE / sizeof(uint32_t); i++) {
		char_nbg0[i] = 0;
	}
	volatile uint32_t * const tiles_nbg0 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG0_TILES_VRAM);
	const uint32_t * const plane_src = (const uint32_t *)plane;
	for (uint32_t i = 0; i < PLANE_TILES * PLANE_TILE_SIZE / sizeof(uint32_t); i++) {
		tiles_nbg0[i] = plane_src[i];
	}
	volatile uint32_t * const char_nbg1 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG1_CHAR_VRAM);
	for (uint32_t i = 0; i < NBG1_BLANK_SIZE / sizeof(uint32_t); i++) {
		char_nbg1[i] = 0;
	}
	volatile uint32_t * const tiles_nbg1 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG1_TILES_VRAM);
	const uint32_t * const big_src = (const uint32_t *)big;
	for (uint32_t i = 0; i < BIG_TILES * BIG_TILE_SIZE / sizeof(uint32_t); i++) {
		tiles_nbg1[i] = big_src[i];
	}

	// The pages: the blank character everywhere, then each map at its place, every entry the map's own
	// pattern name plus the set's bases (satasset writes them from 0).
	volatile uint32_t * const page_nbg0 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG0_PAGE_VRAM);
	for (uint32_t i = 0; i < NBG0_PAGE_CELLS * NBG0_PAGE_CELLS; i++) {
		page_nbg0[i] = NBG0_BLANK_PND;
	}
	for (uint32_t y = 0; y < PLANE_MAP_HEIGHT; y++) {
		for (uint32_t x = 0; x < PLANE_MAP_WIDTH; x++) {
			page_nbg0[(NBG0_MAP_ROW + y) * NBG0_PAGE_CELLS + NBG0_MAP_COL + x] =
			    plane_map[y * PLANE_MAP_WIDTH + x] + NBG0_PND_BASE;
		}
	}
	volatile uint32_t * const page_nbg1 = (volatile uint32_t *)VDP2_OFFSET_ADDR(NBG1_PAGE_VRAM);
	for (uint32_t i = 0; i < NBG1_PAGE_CELLS * NBG1_PAGE_CELLS; i++) {
		page_nbg1[i] = NBG1_BLANK_PND;
	}
	for (uint32_t y = 0; y < BIG_MAP_HEIGHT; y++) {
		for (uint32_t x = 0; x < BIG_MAP_WIDTH; x++) {
			page_nbg1[(NBG1_MAP_ROW + y) * NBG1_PAGE_CELLS + NBG1_MAP_COL + x] =
			    big_map[y * BIG_MAP_WIDTH + x] + NBG1_PND_BASE;
		}
	}

	// The cell formats: two-word pattern names (the form satasset's map takes), one-page planes with the
	// four planes on the same page. The palette base only matters to one-word pattern names.
	const vdp2_scrn_cell_format_t nbg0_format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 2,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_OFFSET_ADDR(NBG0_CHAR_VRAM),
		.palette_base = VDP2_CRAM_ADDR(PLANE_CRAM_WORD)
	};
	const vdp2_scrn_normal_map_t nbg0_map = {
		.plane_a = VDP2_OFFSET_ADDR(NBG0_PAGE_VRAM),
		.plane_b = VDP2_OFFSET_ADDR(NBG0_PAGE_VRAM),
		.plane_c = VDP2_OFFSET_ADDR(NBG0_PAGE_VRAM),
		.plane_d = VDP2_OFFSET_ADDR(NBG0_PAGE_VRAM)
	};
	vdp2_scrn_cell_format_set(&nbg0_format, &nbg0_map);

	// NBG1: 2x2 characters, big's 16x16 tiles, each four cells one after another.
	const vdp2_scrn_cell_format_t nbg1_format = {
		.scroll_screen = VDP2_SCRN_NBG1,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.char_size = VDP2_SCRN_CHAR_SIZE_2X2,
		.pnd_size = 2,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = VDP2_OFFSET_ADDR(NBG1_CHAR_VRAM),
		.palette_base = VDP2_CRAM_ADDR(BIG_CRAM_WORD)
	};
	const vdp2_scrn_normal_map_t nbg1_map = {
		.plane_a = VDP2_OFFSET_ADDR(NBG1_PAGE_VRAM),
		.plane_b = VDP2_OFFSET_ADDR(NBG1_PAGE_VRAM),
		.plane_c = VDP2_OFFSET_ADDR(NBG1_PAGE_VRAM),
		.plane_d = VDP2_OFFSET_ADDR(NBG1_PAGE_VRAM)
	};
	vdp2_scrn_cell_format_set(&nbg1_format, &nbg1_map);

	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, NBG0_PRIORITY);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG1, NBG1_PRIORITY);
	// DISPTP, not DISP: the transparent code stays on, so the back screen shows through the dots a plane
	// leaves at index 0 (the palette sample says the same).
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);

	// The cycle patterns: every slot the sample doesn't read is no access; NBG1's 256-colour characters
	// hold twice the bytes of a 16-colour one, so A1 gives it two character reads (as the palette sample).
	//? The patterns are unproven on hardware: htmlsaturn does not emulate VRAM access timing, so only
	//  the console can tell whether these slots are enough for what the sample reads.
	const vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

	const vdp2_vram_cycp_bank_t cycp_a1 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 0) | (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_a1);

	const vdp2_vram_cycp_bank_t cycp_b0 = {
		.raw = (VDP2_VRAM_CYCP_PNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &cycp_b0);

	const vdp2_vram_cycp_bank_t cycp_b1 = {
		.raw = (VDP2_VRAM_CYCP_PNDR_NBG1 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &cycp_b1);
}

static void
_sprites_set(void)
{
	// The sprite layer: the lookup table's words are RGB, so the environment is mixed (RGB_PALETTE) —
	// a sprite pixel with its MSB set shows as RGB, which those words are (SPCTL SPCLMD 1).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	// An RGB sprite pixel takes its priority from sprite register 0 (PRISA S0PRIN): above both planes.
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	// The sheet's frames, one after another, copied word by word into VDP1 VRAM where CMDSRCA points.
	// sheet[] is 4-byte aligned, so reading it as 16-bit words is safe; a frame is a multiple of 8
	// bytes, CMDSRCA's unit, so every frame's base stays representable.
	volatile uint16_t * const frame_dst = (volatile uint16_t *)VDP1_VRAM(SHEET_VRAM);
	const uint16_t * const frame_src = (const uint16_t *)sheet;
	for (uint32_t i = 0; i < SHEET_FRAMES * SHEET_FRAME_SIZE / 2; i++) {
		frame_dst[i] = frame_src[i];
	}

	// The 16-word lookup table the frames' pixels index, at the base color mode 1 names.
	volatile uint16_t * const lut_dst = (volatile uint16_t *)VDP1_VRAM(SHEET_LUT_VRAM);
	for (uint32_t i = 0; i < SHEET_COLORS; i++) {
		lut_dst[i] = sheet_palette[i];
	}

	// The clips end at the screen's last dot; the local coordinates start at its top left.
	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local = INT16_VEC2_INITIALIZER(0, 0)
	};
	vdp1_env_preamble_populate(_cmdts, &coords);

	for (uint32_t i = 0; i < SHEET_FRAMES; i++) {
		vdp1_cmdt_t * const sprite = &_cmdts[CMDT_SPRITES + i];
		vdp1_cmdt_normal_sprite_set(sprite);
		// Dot 0 is the transparent code, so the planes show through it; dot 15 is a colour like any
		// other, so the end code stays off (docs/decisions.md).
		const vdp1_cmdt_draw_mode_t draw_mode = {
			.end_code_disable = true,
			.trans_pixel_disable = false,
			.color_mode = VDP1_CMDT_CM_CLUT_16,
			.cc_mode = VDP1_CMDT_CC_REPLACE
		};
		vdp1_cmdt_draw_mode_set(sprite, draw_mode);
		// Color mode 1: cmd_colr holds the lookup table's base, not a colour bank (CM 001).
		vdp1_cmdt_color_mode1_set(sprite, VDP1_VRAM(SHEET_LUT_VRAM));
		vdp1_cmdt_char_base_set(sprite, VDP1_VRAM(SHEET_VRAM + i * SHEET_FRAME_SIZE));
		vdp1_cmdt_char_size_set(sprite, SHEET_FRAME_WIDTH, SHEET_FRAME_HEIGHT);
		sprite->cmd_xa = SPRITE_X + i * SPRITE_STEP;
		sprite->cmd_ya = SPRITE_Y;
	}

	vdp1_cmdt_end_set(&_cmdts[CMDT_END]);
}
