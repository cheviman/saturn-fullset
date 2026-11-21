/**
 *    Name:         main.c
 *    Description:  The 2D layer's test program (#119): draws scene.h, one sprite through the VDP1 command
 *                  tables and two cell planes on the VDP2. The sprite's character is placed and loaded by the
 *                  layer (#121); the rest is still by hand, as a program does it today with Janus.
 *                  layer2d.py checks what it leaves in the chips against what it works out from scene.h.
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <sprite_vram.h>
#include "scene.h"

// The controls: the same program with one thing changed, built by CMakeLists.txt, so layer2d.py is seen
// failing on each (#119's Done when). scene.h, and so what layer2d.py expects, never changes with them.
#define LAYER2D_CONTROL_NONE 0
#define LAYER2D_CONTROL_SPRITE_MOVED 1
#define LAYER2D_CONTROL_PLANE_SCROLLED 2
#define LAYER2D_CONTROL_PRIORITIES_SWAPPED 3

#ifndef LAYER2D_CONTROL
#define LAYER2D_CONTROL LAYER2D_CONTROL_NONE
#endif

// What the program draws: scene.h's values, but for the one a control moves.
#if LAYER2D_CONTROL == LAYER2D_CONTROL_SPRITE_MOVED
#define DRAWN_SPRITE0_X (SCENE_SPRITE0_X + 1)
#else
#define DRAWN_SPRITE0_X SCENE_SPRITE0_X
#endif

#if LAYER2D_CONTROL == LAYER2D_CONTROL_PLANE_SCROLLED
#define DRAWN_NBG0_SCROLL_X (SCENE_NBG0_SCROLL_X + 1)
#else
#define DRAWN_NBG0_SCROLL_X SCENE_NBG0_SCROLL_X
#endif

#if LAYER2D_CONTROL == LAYER2D_CONTROL_PRIORITIES_SWAPPED
#define DRAWN_NBG0_PRIORITY SCENE_NBG1_PRIORITY
#define DRAWN_NBG1_PRIORITY SCENE_NBG0_PRIORITY
#else
#define DRAWN_NBG0_PRIORITY SCENE_NBG0_PRIORITY
#define DRAWN_NBG1_PRIORITY SCENE_NBG1_PRIORITY
#endif

// The VDP2 VRAM is four banks of 128 KB (A0, A1, B0, B1); VDP2_VRAM_ADDR takes the bank and the offset in it.
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// A page's pattern name table is 64x64 cells, whatever map of scene.h is repeated over it.
#define PAGE_CELLS 64
// A character number counts in 32-byte characters: 8x8 dots, 4 bits a dot, one 32-bit word a row.
#define CHAR_BYTES 32
// A cell is 8x8 dots: one 32-bit word a row in the character pattern data.
#define CELL_WORDS 8
// A 16-colour palette is 16 colour RAM words.
#define PALETTE_WORDS 16

// The command list: the preamble's system clip, user clip and local coordinates, sprite 0, the end.
#define CMDT_SYSTEM_CLIP 0
#define CMDT_SPRITE0 3
#define CMDT_END 4
#define CMDT_COUNT 5

static vdp1_cmdt_t _cmdts[CMDT_COUNT];

// VDP1 VRAM's command tables: one is reserved at 0 and the program's come after it, then the texture region
// (vdp1_vram_partitions_set). With this many, the texture region starts at scene.h's sprite 0 character, so
// the layer's first character lands where the script expects it: one table fewer than Janus's 2048.
#define SCENE_VDP1_CMDT_COUNT ((SCENE_SPRITE0_CHAR_VRAM - sizeof(vdp1_cmdt_t)) / sizeof(vdp1_cmdt_t))

static void _scene_vdp2_set(void);
static void _scene_vdp1_set(void);
static void _page_fill(uint32_t page, const uint16_t *map, uint32_t map_width,
    uint32_t map_height, uint32_t palette, uint32_t char_vram);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(SCENE_VDP2_ADDR(SCENE_BACK_VRAM),
	    RGB1555(1, SCENE_BACK_R, SCENE_BACK_G, SCENE_BACK_B));
	vdp2_tvmd_display_set();
}

void
main(void)
{
	_scene_vdp2_set();
	_scene_vdp1_set();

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
_scene_vdp2_set(void)
{
	// Banks A and B each split in two: the scene's addresses need A0 and A1 for the characters and
	// B0 and B1 for the pages. The coefficient table stays in VRAM, the reset value; none is used.
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);

	// Mode 0: RGB555, 1024 colours, the mode the scene's palettes are written in.
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0_SIZE);

	// Colour RAM: each plane's 16 colours at the slot its palette number names (16 entries a palette).
	volatile uint16_t * const cram_nbg0 =
	    (volatile uint16_t *)VDP2_CRAM_ADDR(SCENE_NBG0_PALETTE * PALETTE_WORDS);
	for (uint32_t i = 0; i < PALETTE_WORDS; i++) {
		cram_nbg0[i] = scene_nbg0_palette[i];
	}
	volatile uint16_t * const cram_nbg1 =
	    (volatile uint16_t *)VDP2_CRAM_ADDR(SCENE_NBG1_PALETTE * PALETTE_WORDS);
	for (uint32_t i = 0; i < PALETTE_WORDS; i++) {
		cram_nbg1[i] = scene_nbg1_palette[i];
	}

	// The characters, CELL_WORDS words a cell, where the cell format's cpd_base points.
	volatile uint32_t * const char_nbg0 =
	    (volatile uint32_t *)SCENE_VDP2_ADDR(SCENE_NBG0_CHAR_VRAM);
	for (uint32_t i = 0; i < SCENE_NBG0_CELL_COUNT * CELL_WORDS; i++) {
		char_nbg0[i] = scene_nbg0_cells[i];
	}
	volatile uint32_t * const char_nbg1 =
	    (volatile uint32_t *)SCENE_VDP2_ADDR(SCENE_NBG1_CHAR_VRAM);
	for (uint32_t i = 0; i < SCENE_NBG1_CELL_COUNT * CELL_WORDS; i++) {
		char_nbg1[i] = scene_nbg1_cells[i];
	}

	// The pattern name tables: scene.h's map repeated over the page's 64x64 cells.
	_page_fill(SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM), scene_nbg0_map, SCENE_NBG0_MAP_WIDTH,
	    SCENE_NBG0_MAP_HEIGHT, SCENE_NBG0_PALETTE, SCENE_NBG0_CHAR_VRAM);
	_page_fill(SCENE_VDP2_ADDR(SCENE_NBG1_PAGE_VRAM), scene_nbg1_map, SCENE_NBG1_MAP_WIDTH,
	    SCENE_NBG1_MAP_HEIGHT, SCENE_NBG1_PALETTE, SCENE_NBG1_CHAR_VRAM);

	// NBG0's cell format: 8x8 cells of 16 colours, two-word pattern name data, one-page plane with
	// the four planes on the same page.
	const vdp2_scrn_cell_format_t nbg0_format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 2,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = SCENE_VDP2_ADDR(SCENE_NBG0_CHAR_VRAM),
		.palette_base = VDP2_CRAM_ADDR(SCENE_NBG0_PALETTE * PALETTE_WORDS)
	};
	const vdp2_scrn_normal_map_t nbg0_map = {
		.plane_a = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
		.plane_b = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
		.plane_c = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
		.plane_d = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM)
	};
	// Writes the format and the four planes' map registers.
	vdp2_scrn_cell_format_set(&nbg0_format, &nbg0_map);

	const vdp2_scrn_cell_format_t nbg1_format = {
		.scroll_screen = VDP2_SCRN_NBG1,
		.ccc = VDP2_SCRN_CCC_PALETTE_16,
		.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
		.pnd_size = 2,
		.aux_mode = VDP2_SCRN_AUX_MODE_0,
		.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
		.cpd_base = SCENE_VDP2_ADDR(SCENE_NBG1_CHAR_VRAM),
		.palette_base = VDP2_CRAM_ADDR(SCENE_NBG1_PALETTE * PALETTE_WORDS)
	};
	const vdp2_scrn_normal_map_t nbg1_map = {
		.plane_a = SCENE_VDP2_ADDR(SCENE_NBG1_PAGE_VRAM),
		.plane_b = SCENE_VDP2_ADDR(SCENE_NBG1_PAGE_VRAM),
		.plane_c = SCENE_VDP2_ADDR(SCENE_NBG1_PAGE_VRAM),
		.plane_d = SCENE_VDP2_ADDR(SCENE_NBG1_PAGE_VRAM)
	};
	vdp2_scrn_cell_format_set(&nbg1_format, &nbg1_map);

	// The scrolls: whole dots, so the fix16 value is the dot count shifted up.
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, FIX16(DRAWN_NBG0_SCROLL_X));
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, FIX16(SCENE_NBG0_SCROLL_Y));
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, FIX16(SCENE_NBG1_SCROLL_X));
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG1, FIX16(SCENE_NBG1_SCROLL_Y));

	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, DRAWN_NBG0_PRIORITY);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG1, DRAWN_NBG1_PRIORITY);
	// DISPTP, not DISP: the transparent code stays on, so the back screen shows through the pixels a
	// plane leaves at dot 0 (asset/main.c says the same).
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);

	// The cycle patterns: every slot the scene doesn't read is no access, and the character and page
	// banks take the read their plane needs on slot T0.
	//? The patterns are unproven on hardware: htmlsaturn does not emulate VRAM access timing, so only
	//  the console can tell whether one access a slot is enough for what the scene reads.
	const vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
		    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
	};
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

	const vdp2_vram_cycp_bank_t cycp_a1 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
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

	// The sprite layer: sprite 0's character is RGB, so the environment is mixed (RGB_PALETTE) — a
	// sprite pixel with its MSB set shows as RGB, which that character needs (SPCTL SPCLMD 1).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	// An RGB sprite pixel takes its priority from sprite register 0 (PRISA S0PRIN): above both planes.
	vdp2_sprite_priority_set(0, SCENE_SPRITE_PRIORITY);
}

static void
_scene_vdp1_set(void)
{
	// The sprite's character, placed by the layer and loaded at the next VBLANK-IN (#121): the first
	// one of a fresh texture region is at its start.
	vdp1_vram_partitions_set(SCENE_VDP1_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	sprite_vram_init(SPRITE_VRAM_CHAR_BLOCK_DEFAULT);
	void * const char0 = sprite_vram_alloc(SPRITE_VRAM_CHAR, sizeof(scene_sprite0_char), NULL);
	assert(char0 != NULL);
	sprite_vram_load(char0, scene_sprite0_char, sizeof(scene_sprite0_char));

	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(SCENE_SYSTEM_CLIP_X, SCENE_SYSTEM_CLIP_Y),
		.user_clip_ul = INT16_VEC2_INITIALIZER(SCENE_USER_CLIP_X0, SCENE_USER_CLIP_Y0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCENE_USER_CLIP_X1, SCENE_USER_CLIP_Y1),
		.local = INT16_VEC2_INITIALIZER(SCENE_LOCAL_X, SCENE_LOCAL_Y)
	};
	vdp1_env_preamble_populate(_cmdts, &coords);

	vdp1_cmdt_t * const sprite = &_cmdts[CMDT_SPRITE0];
	vdp1_cmdt_normal_sprite_set(sprite);
	// End codes off: an RGB word that happens to be the end code must still be drawn. Transparent
	// pixels on: 0x0000 lets the planes through.
	const vdp1_cmdt_draw_mode_t draw_mode = {
		.end_code_disable = true,
		.trans_pixel_disable = false,
		.color_mode = VDP1_CMDT_CM_RGB_32768,
		.cc_mode = VDP1_CMDT_CC_REPLACE
	};
	vdp1_cmdt_draw_mode_set(sprite, draw_mode);
	vdp1_cmdt_char_base_set(sprite, (vdp1_vram_t)char0);
	vdp1_cmdt_char_size_set(sprite, SCENE_SPRITE0_WIDTH, SCENE_SPRITE0_HEIGHT);
	vdp1_cmdt_char_flip_set(sprite,
	    (SCENE_SPRITE0_HFLIP ? VDP1_CMDT_CHAR_FLIP_H : VDP1_CMDT_CHAR_FLIP_NONE) |
	    (SCENE_SPRITE0_VFLIP ? VDP1_CMDT_CHAR_FLIP_V : VDP1_CMDT_CHAR_FLIP_NONE));
	sprite->cmd_xa = DRAWN_SPRITE0_X;
	sprite->cmd_ya = SCENE_SPRITE0_Y;

	vdp1_cmdt_end_set(&_cmdts[CMDT_END]);
}

// Writes a page's 64x64 pattern name entries: two-word entries, the high word the palette number in its
// bits 6-0, the low word the character number counted in CHAR_BYTES characters from the character base.
// The map is repeated, wrapping at its own width and height.
static void
_page_fill(uint32_t page, const uint16_t *map, uint32_t map_width, uint32_t map_height,
    uint32_t palette, uint32_t char_vram)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)page;

	for (uint32_t cy = 0; cy < PAGE_CELLS; cy++) {
		for (uint32_t cx = 0; cx < PAGE_CELLS; cx++) {
			const uint32_t cell =
			    map[(cy % map_height) * map_width + (cx % map_width)];
			pnd[cy * PAGE_CELLS + cx] = ((uint32_t)palette << 16) |
			    ((char_vram / CHAR_BYTES) + cell);
		}
	}
}
