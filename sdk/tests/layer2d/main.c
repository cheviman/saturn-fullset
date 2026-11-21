/**
 *    Name:         main.c
 *    Description:  The 2D layer's test program (#119): draws scene.h, its sprites and shapes through the layer's
 *                  command list (#120) and two cell planes on the VDP2. The characters, lookup tables and
 *                  Gouraud tables are placed and loaded by the layer (#121); the planes are still by hand, as
 *                  a program does it today with Janus. layer2d.py checks what it leaves in the chips against
 *                  what it works out from scene.h.
 *    Version:      0.3.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <sprite_vram.h>
#include <draw_list.h>
#include "scene.h"

// The controls: the same program with one thing changed, built by CMakeLists.txt, so layer2d.py is seen
// failing on each (#119's and #120's Done when). scene.h, and so what layer2d.py expects, never changes with
// them; the two list controls (OVERFLOW, FILL) add tables layer2d.py is told about.
#define LAYER2D_CONTROL_NONE 0
#define LAYER2D_CONTROL_SPRITE_MOVED 1
#define LAYER2D_CONTROL_PLANE_SCROLLED 2
#define LAYER2D_CONTROL_PRIORITIES_SWAPPED 3
// P1 and P2 take each other's depth: the other one is drawn on top.
#define LAYER2D_CONTROL_DEPTHS_SWAPPED 4
// Q2 is added before Q1, at the same depth: the program's order decides, so Q1 is on top.
#define LAYER2D_CONTROL_ORDER_SWAPPED 5
// Tables up to one more than the command table region holds: the layer's assert stops the program.
#define LAYER2D_CONTROL_OVERFLOW 6
// Tables up to exactly what the region holds: the list passes.
#define LAYER2D_CONTROL_FILL 7

#ifndef LAYER2D_CONTROL
#define LAYER2D_CONTROL LAYER2D_CONTROL_NONE
#endif

// What the program draws: scene.h's values, but for the one a control moves. SPRITE_MOVED moves #119's
// sprite 0 (row SCENE_ROW_S0) one dot right.
#if LAYER2D_CONTROL == LAYER2D_CONTROL_SPRITE_MOVED
#define DRAWN_ROW_MOVED SCENE_ROW_S0
#define DRAWN_MOVED_DX 1
#else
#define DRAWN_ROW_MOVED (-1)
#define DRAWN_MOVED_DX 0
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

// scene_items' rows, and scene_sprite_palette's pairs.
#define SCENE_ITEM_COUNT (sizeof(scene_items) / sizeof(scene_items[0]) / SCENE_ITEM_FIELDS)
#define SCENE_SPRITE_PALETTE_COUNT (sizeof(scene_sprite_palette) / sizeof(scene_sprite_palette[0]) / 2)

// The filler the two list controls add: a line at a point left of and above the system clip, so it draws
// nothing and the frame stays scene.h's; at depth 0, after every row of the scene.
#define FILLER_POINT (-1000)
#define FILLER_DEPTH 0
#define FILLER_COLOR 0x8000

// Where the layer placed each character, lookup table and Gouraud table.
static vdp1_vram_t _chars[SCENE_CHAR_COUNT];
static vdp1_vram_t _luts[SCENE_LUT_COUNT];
static vdp1_vram_t _gouraud[SCENE_GOURAUD_COUNT];

static void _scene_vdp2_set(void);
static void _scene_vdp1_set(void);
static void _scene_draw(void);
static void _row_add(uint32_t row);
#if (LAYER2D_CONTROL == LAYER2D_CONTROL_OVERFLOW) || (LAYER2D_CONTROL == LAYER2D_CONTROL_FILL)
static void _filler_add(void);
#endif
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
		_scene_draw();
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

	// The sprites' palette colours: each at the colour RAM entry its palette code names (sprite type 0, the
	// sprite's colour RAM offset 0).
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	for (uint32_t i = 0; i < SCENE_SPRITE_PALETTE_COUNT; i++) {
		cram[scene_sprite_palette[2 * i]] = scene_sprite_palette[2 * i + 1];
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

	// The sprite layer: the scene has RGB and palette sprites, so the environment is mixed (RGB_PALETTE): a
	// sprite pixel with its MSB set shows as RGB, one with it clear as a palette code (SPCTL SPCLMD 1).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);

	// A sprite pixel with PR 0, every one of the scene, takes its priority from sprite register 0 (PRISA
	// S0PRIN): above both planes.
	vdp2_sprite_priority_set(0, SCENE_SPRITE_PRIORITY);
}

static void
_scene_vdp1_set(void)
{
	// The regions: SCENE_CMDT_COUNT tables, so the texture region starts at SCENE_TEXTURE_VRAM, and Janus's
	// default sizes after it.
	vdp1_vram_partitions_set(SCENE_CMDT_COUNT, VDP1_VRAM_DEFAULT_TEXTURE_SIZE,
	    VDP1_VRAM_DEFAULT_GOURAUD_COUNT, VDP1_VRAM_DEFAULT_CLUT_COUNT);
	sprite_vram_init(SCENE_CHAR_BLOCK);
	draw_list_init();

	// The characters, lookup tables and Gouraud tables, placed by the layer in scene order and loaded at
	// the next VBLANK-IN (#121): eight loads, within Janus's queue of DMA_QUEUE_REQUESTS_MAX_COUNT. A program's
	// asserts are compiled out (no DEBUG, #103); the loads are outside them.
	const void * const chars[SCENE_CHAR_COUNT] = {
		scene_char0, scene_char1, scene_char2, scene_char3
	};
	const uint32_t char_sizes[SCENE_CHAR_COUNT] = {
		sizeof(scene_char0), sizeof(scene_char1), sizeof(scene_char2), sizeof(scene_char3)
	};
	for (uint32_t i = 0; i < SCENE_CHAR_COUNT; i++) {
		void * const vram = sprite_vram_alloc(SPRITE_VRAM_CHAR, char_sizes[i], NULL);
		assert(vram != NULL);
		const bool queued = sprite_vram_load(vram, chars[i], char_sizes[i]);
		assert(queued);
		(void)queued;
		_chars[i] = (vdp1_vram_t)vram;
	}
	for (uint32_t i = 0; i < SCENE_LUT_COUNT; i++) {
		void * const vram = sprite_vram_alloc(SPRITE_VRAM_LUT, SPRITE_VRAM_LUT_SIZE, NULL);
		assert(vram != NULL);
		const bool queued = sprite_vram_load(vram,
		    &scene_lut0[i * SPRITE_VRAM_LUT_SIZE / sizeof(uint16_t)], SPRITE_VRAM_LUT_SIZE);
		assert(queued);
		(void)queued;
		_luts[i] = (vdp1_vram_t)vram;
	}
	for (uint32_t i = 0; i < SCENE_GOURAUD_COUNT; i++) {
		void * const vram = sprite_vram_alloc(SPRITE_VRAM_GOURAUD, SPRITE_VRAM_GOURAUD_SIZE, NULL);
		assert(vram != NULL);
		const bool queued = sprite_vram_load(vram,
		    &scene_gouraud[i * SPRITE_VRAM_GOURAUD_SIZE / sizeof(uint16_t)], SPRITE_VRAM_GOURAUD_SIZE);
		assert(queued);
		(void)queued;
		_gouraud[i] = (vdp1_vram_t)vram;
	}
}

// One frame's list: scene.h's rows in their order (but for what a control changes), then the fillers of
// the list controls.
static void
_scene_draw(void)
{
	draw_list_begin(NULL);

	for (uint32_t row = 0; row < SCENE_ITEM_COUNT; row++) {
#if LAYER2D_CONTROL == LAYER2D_CONTROL_ORDER_SWAPPED
		if (row == SCENE_ROW_Q1) {
			_row_add(SCENE_ROW_Q2);
			continue;
		}
		if (row == SCENE_ROW_Q2) {
			_row_add(SCENE_ROW_Q1);
			continue;
		}
#endif
		_row_add(row);
	}

#if LAYER2D_CONTROL == LAYER2D_CONTROL_OVERFLOW
	// Up to the last table the region holds with the end, then one more: the layer stops there.
	while ((draw_list_count_get() + DRAW_LIST_END_COUNT) <= draw_list_capacity_get()) {
		_filler_add();
	}
#elif LAYER2D_CONTROL == LAYER2D_CONTROL_FILL
	while ((draw_list_count_get() + DRAW_LIST_END_COUNT) < draw_list_capacity_get()) {
		_filler_add();
	}
#endif

	draw_list_submit();
}

// A scene row as the layer takes it.
static void
_row_add(uint32_t row)
{
	const int32_t * const f = &scene_items[row * SCENE_ITEM_FIELDS];
	const int32_t flags = f[SCENE_F_FLAGS];

	uint16_t depth = f[SCENE_F_DEPTH];
#if LAYER2D_CONTROL == LAYER2D_CONTROL_DEPTHS_SWAPPED
	if (row == SCENE_ROW_P1) {
		depth = scene_items[SCENE_ROW_P2 * SCENE_ITEM_FIELDS + SCENE_F_DEPTH];
	} else if (row == SCENE_ROW_P2) {
		depth = scene_items[SCENE_ROW_P1 * SCENE_ITEM_FIELDS + SCENE_F_DEPTH];
	}
#endif

	int16_vec2_t points[4];
	for (uint32_t i = 0; i < 4; i++) {
		points[i].x = f[SCENE_F_X0 + 2 * i];
		points[i].y = f[SCENE_F_X0 + 2 * i + 1];
	}
	if ((int32_t)row == DRAWN_ROW_MOVED) {
		points[0].x += DRAWN_MOVED_DX;
	}

	const vdp1_cmdt_draw_mode_t draw_mode = {
		.msb_enable = ((flags & SCENE_FLAG_MON) != 0),
		.pre_clipping_disable = ((flags & SCENE_FLAG_PCLP) != 0),
		.mesh_enable = ((flags & SCENE_FLAG_MESH) != 0),
		.end_code_disable = ((flags & SCENE_FLAG_ECD) != 0),
		.trans_pixel_disable = ((flags & SCENE_FLAG_SPD) != 0),
		.color_mode = (vdp1_cmdt_cm_t)f[SCENE_F_CM],
		.cc_mode = (vdp1_cmdt_cc_t)f[SCENE_F_CC]
	};
	const vdp1_vram_t gouraud = (f[SCENE_F_GOURAUD] < 0) ? 0 : _gouraud[f[SCENE_F_GOURAUD]];

	const int32_t kind = f[SCENE_F_KIND];
	if (kind >= SCENE_KIND_POLYGON) {
		draw_list_shape_t shape = {
			.kind = (draw_list_shape_kind_t)(kind - SCENE_KIND_POLYGON),
			.color = f[SCENE_F_COLOR],
			.draw_mode = draw_mode,
			.gouraud_base = gouraud
		};
		memcpy(shape.points, points, sizeof(points));
		draw_list_shape_add(&shape, depth);
		return;
	}

	const int32_t c = f[SCENE_F_CHAR];
	const uint16_t widths[SCENE_CHAR_COUNT] = {
		SCENE_CHAR0_WIDTH, SCENE_CHAR1_WIDTH, SCENE_CHAR2_WIDTH, SCENE_CHAR3_WIDTH
	};
	const uint16_t heights[SCENE_CHAR_COUNT] = {
		SCENE_CHAR0_HEIGHT, SCENE_CHAR1_HEIGHT, SCENE_CHAR2_HEIGHT, SCENE_CHAR3_HEIGHT
	};
	const bool lut = (f[SCENE_F_CM] == VDP1_CMDT_CM_CLUT_16);
	draw_list_sprite_t sprite = {
		.form = (draw_list_form_t)kind,
		.zoom_point = (vdp1_cmdt_zoom_point_t)f[SCENE_F_ZOOM],
		.char_base = _chars[c],
		.width = widths[c],
		.height = heights[c],
		.flip = (vdp1_cmdt_char_flip_t)(((f[SCENE_F_FLIP] & 1) ? VDP1_CMDT_CHAR_FLIP_H : 0) |
		    ((f[SCENE_F_FLIP] & 2) ? VDP1_CMDT_CHAR_FLIP_V : 0)),
		.draw_mode = draw_mode,
		.color_bank = lut ? 0 : f[SCENE_F_COLOR],
		.lut_base = lut ? _luts[f[SCENE_F_COLOR]] : 0,
		.gouraud_base = gouraud
	};
	memcpy(sprite.points, points, sizeof(points));
	draw_list_sprite_add(&sprite, depth);
}

#if (LAYER2D_CONTROL == LAYER2D_CONTROL_OVERFLOW) || (LAYER2D_CONTROL == LAYER2D_CONTROL_FILL)
static void
_filler_add(void)
{
	const draw_list_shape_t filler = {
		.kind = DRAW_LIST_SHAPE_LINE,
		.points = {
			INT16_VEC2_INITIALIZER(FILLER_POINT, FILLER_POINT),
			INT16_VEC2_INITIALIZER(FILLER_POINT, FILLER_POINT)
		},
		.color = FILLER_COLOR,
		.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
	};
	draw_list_shape_add(&filler, FILLER_DEPTH);
}
#endif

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
