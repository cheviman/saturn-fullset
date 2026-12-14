/**
 *    Name:         main.c
 *    Description:  The fades and windows test's program (#127): draws scene FX_SCENE of scenes.h, a striped cell
 *                  plane (NBG0) with a sprite over it, through the 2D layer's fades (fade.h), windows (window.h)
 *                  and back colour a line (back_lines.h). fx.py works out each scene's frame from scenes.h alone
 *                  and checks the one this program leaves. FX_CONTROL_WIDER draws scene SCENE_CONTROL_SCENE with
 *                  W0 one dot wider on the right, so fx.py is seen failing on that column only.
 *    Version:      0.1.2
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *                  13-12-2026 (0.1.1: vdp2_cram_mode_set given the mode, not mode 0's size, #730)
 *                  14-12-2026 (0.1.2: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <draw_list.h>
#include <fade.h>
#include <window.h>
#include <back_lines.h>
#include "scenes.h"

#define FX_CONTROL_NONE 0
#define FX_CONTROL_WIDER 1
#ifndef FX_CONTROL
#define FX_CONTROL FX_CONTROL_NONE
#endif
#if FX_CONTROL == FX_CONTROL_WIDER
#define FX_DRAWN SCENE_CONTROL_SCENE
#define FX_W0_X1 (SCENE_W0_X1 + 1)
#else
#ifndef FX_SCENE
#error "FX_SCENE: the scene of scenes.h this disc draws"
#endif
#define FX_DRAWN FX_SCENE
#define FX_W0_X1 SCENE_W0_X1
#endif

// RAMCTL's colour RAM mode 0, VDP2_CRAM_MODE_0: 1024 colours of 5 bits a channel, the mode the palettes are written
// in (CRMD = 00; ST-058-R2 3.4, Color RAM Mode, p. 43-45). VDP2_CRAM_MODE_0_SIZE, the bytes it fills, was passed before
// #730 and landed as mode 0 only because 800H << 12 is cut to 0 in RAMCTL's 16 bits; the setter asserts on it (#760).

// Field indexes of a row, in scenes.h's order.
#define FIELD_KIND 0
#define FIELD_TARGET 1
#define FIELD_W0 2
#define FIELD_W0_AREA 3
#define FIELD_W1 4
#define FIELD_W1_AREA 5
#define FIELD_SW 6
#define FIELD_SW_AREA 7
#define FIELD_LOGIC 8
#define FIELD_LINES 9
#define FIELD_FADE_TO 10
#define FIELD_FADE_RUN 11

// The kinds of a scene row, and fade_to's black (2 is white).
#define KIND_PLANE 0
#define KIND_FADE 1
#define KIND_BACK 2
#define FADE_TO_BLACK_ROW 1

// The list's depths: the sprite and the mask never overlap, so their order draws the same.
#define SPRITE_DEPTH 10
#define MASK_DEPTH 20

// The VDP2 VRAM is four banks of 128 KB (A0, A1, B0, B1); VDP2_VRAM_ADDR takes the bank and the offset in it.
#define VDP2_BANK_SIZE 0x20000
#define SCENE_VDP2_ADDR(offset) VDP2_VRAM_ADDR((offset) / VDP2_BANK_SIZE, (offset) % VDP2_BANK_SIZE)

// A page's pattern name table is 64x64 cells.
#define PAGE_CELLS 64
// A character number counts in 32-byte characters: 8x8 dots, 4 bits a dot, one 32-bit word a row.
#define CHAR_BYTES 32
// A cell is 8x8 dots: one 32-bit word a row in the character pattern data.
#define CELL_WORDS 8
// The dots of a cell, for the stripe calculation.
#define CELL_DOTS 8
// A 16-colour palette is 16 colour RAM words.
#define PALETTE_WORDS 16
// One 1 in each 4-bit dot: 0x11111111.
#define DOTS_ONE 0x11111111
// NBG0's palette number (colour RAM words 0 to 15), the high word of a two-word pattern name.
#define NBG0_PALETTE 0
#define PND_PALETTE_SHIFT 16
// A line window table is two words a line, its start and its end (window.h).
#define LW_TABLE_WORDS 2

// The back screen a colour a line: one colour per line of the display.
static rgb1555_t _back_lines[SCENE_TV_HEIGHT];

// The line window's spans and table.
static window_span_t _spans[SCENE_LW_COUNT];
static uint16_t _lw_table[LW_TABLE_WORDS * SCENE_LW_COUNT];

static int16_t _field(uint32_t field);
static void _vdp2_set(void);
static void _windows_set(void);
static void _page_fill_stripes(uint32_t page);

static int16_t
_field(uint32_t field)
{
	return scene_rows[FX_DRAWN * SCENE_FIELDS + field];
}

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
	_vdp2_set();
	draw_list_init();

	vdp2_sync();
	vdp2_sync_wait();

	const int16_t kind = _field(FIELD_KIND);

	if (kind == KIND_FADE) {
		fade_t fade;
		fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, VDP2_SCRN_COFF_A,
		    &FADE_RGB_NONE, (_field(FIELD_FADE_TO) == FADE_TO_BLACK_ROW) ? &FADE_RGB_BLACK : &FADE_RGB_WHITE,
		    SCENE_FADE_STEPS);
		vdp2_sync();
		vdp2_sync_wait();

		const int16_t fade_run = _field(FIELD_FADE_RUN);
		for (int16_t i = 0; i < fade_run; i++) {
			fade_step(&fade);
			vdp2_sync();
			vdp2_sync_wait();
		}
	}

	while (true) {
		draw_list_begin(NULL);

		if (kind != KIND_BACK) {
			const draw_list_shape_t sprite = {
				.kind = DRAW_LIST_SHAPE_POLYGON,
				.points = {
					INT16_VEC2_INITIALIZER(SCENE_SPRITE_X0, SCENE_SPRITE_Y0),
					INT16_VEC2_INITIALIZER(SCENE_SPRITE_X1, SCENE_SPRITE_Y0),
					INT16_VEC2_INITIALIZER(SCENE_SPRITE_X1, SCENE_SPRITE_Y1),
					INT16_VEC2_INITIALIZER(SCENE_SPRITE_X0, SCENE_SPRITE_Y1)
				},
				.color = SCENE_SPRITE_WORD,
				.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
			};
			draw_list_shape_add(&sprite, SPRITE_DEPTH);

			if (_field(FIELD_SW)) {
				const draw_list_shape_t mask = {
					.kind = DRAW_LIST_SHAPE_POLYGON,
					.points = {
						INT16_VEC2_INITIALIZER(SCENE_MASK_X0, SCENE_MASK_Y0),
						INT16_VEC2_INITIALIZER(SCENE_MASK_X1, SCENE_MASK_Y0),
						INT16_VEC2_INITIALIZER(SCENE_MASK_X1, SCENE_MASK_Y1),
						INT16_VEC2_INITIALIZER(SCENE_MASK_X0, SCENE_MASK_Y1)
					},
					.color = SCENE_MASK_WORD,
					.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
				};
				draw_list_shape_add(&mask, MASK_DEPTH);
			}
		}

		draw_list_submit();
		vdp1_sync();
		vdp1_sync_wait();
	}
}

static void
_vdp2_set(void)
{
	// Banks A and B each split in two: the scene's addresses need A0 for the characters and B0 for the pages.
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);

	// Mode 0: RGB555, 1024 colours, the mode the scene's palettes are written in.
	vdp2_cram_mode_set(VDP2_CRAM_MODE_0);

	// Colour RAM: the 16 words of the NBG0 palette at entry 0, the sprite and mask colours at their entries.
	volatile uint16_t * const cram = (volatile uint16_t *)VDP2_CRAM_ADDR(0);
	for (uint32_t i = 0; i < PALETTE_WORDS; i++) {
		cram[i] = scene_nbg0_palette[i];
	}
	cram[SCENE_SPRITE_CRAM] = SCENE_SPRITE_COLOR;
	cram[SCENE_MASK_CRAM] = SCENE_MASK_COLOR;

	// The characters: SCENE_NBG0_STRIPES cells, every dot of cell k at k.
	volatile uint32_t * const char_nbg0 = (volatile uint32_t *)SCENE_VDP2_ADDR(SCENE_NBG0_CHAR_VRAM);
	for (uint32_t k = 0; k < SCENE_NBG0_STRIPES; k++) {
		const uint32_t word = k * DOTS_ONE;
		for (uint32_t r = 0; r < CELL_WORDS; r++) {
			char_nbg0[k * CELL_WORDS + r] = word;
		}
	}

	// The page: every line of cells the same, so the display shows the stripes.
	_page_fill_stripes(SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM));

	const int16_t kind = _field(FIELD_KIND);

	if (kind != KIND_BACK) {
		// NBG0's cell format: 8x8 cells of 16 colours, two-word pattern name data, one-page plane.
		const vdp2_scrn_cell_format_t nbg0_format = {
			.scroll_screen = VDP2_SCRN_NBG0,
			.ccc = VDP2_SCRN_CCC_PALETTE_16,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = SCENE_VDP2_ADDR(SCENE_NBG0_CHAR_VRAM),
			.palette_base = VDP2_CRAM_ADDR(NBG0_PALETTE * PALETTE_WORDS)
		};
		const vdp2_scrn_normal_map_t nbg0_map = {
			.plane_a = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
			.plane_b = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
			.plane_c = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM),
			.plane_d = SCENE_VDP2_ADDR(SCENE_NBG0_PAGE_VRAM)
		};
		vdp2_scrn_cell_format_set(&nbg0_format, &nbg0_map);

		// Scroll 0, priority, display.
		vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, FIX16(0));
		vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, FIX16(0));
		vdp2_scrn_priority_set(VDP2_SCRN_NBG0, SCENE_NBG0_PRIORITY);
		vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);

		// Cycle patterns: NBG0 reads from A0 (characters) and B0 (pages) on slot T0.
		const vdp2_vram_cycp_bank_t cycp_a0 = {
			.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
		};
		vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);

		const vdp2_vram_cycp_bank_t cycp_a1 = {
			.raw = (VDP2_VRAM_CYCP_NO_ACCESS << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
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
			.raw = (VDP2_VRAM_CYCP_NO_ACCESS << 0) | (VDP2_VRAM_CYCP_NO_ACCESS << 4) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 8) | (VDP2_VRAM_CYCP_NO_ACCESS << 12) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 16) | (VDP2_VRAM_CYCP_NO_ACCESS << 20) |
			    (VDP2_VRAM_CYCP_NO_ACCESS << 24) | (VDP2_VRAM_CYCP_NO_ACCESS << 28)
		};
		vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &cycp_b1);
	}

	if (kind == KIND_BACK) {
		// The back screen a colour a line: a gradient from top to bottom.
		back_gradient_fill(_back_lines, SCENE_TV_HEIGHT,
		    RGB1555(1, SCENE_BACK_TOP_R, SCENE_BACK_TOP_G, SCENE_BACK_TOP_B),
		    RGB1555(1, SCENE_BACK_BOTTOM_R, SCENE_BACK_BOTTOM_G, SCENE_BACK_BOTTOM_B));
		vdp2_scrn_back_buffer_set(SCENE_VDP2_ADDR(SCENE_BACK_LINES_VRAM), _back_lines, SCENE_TV_HEIGHT);
		vdp2_scrn_back_sync();
	}

	// The sprite layer: all palette data (SPCLMD 0) and sprite type 2, what the sprite window needs (p. 187).
	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	env.sprite_type = SCENE_SPRITE_TYPE;
	vdp1_env_set(&env);

	// Sprite priorities: sprite register 0 for the sprite, register 1 for the mask.
	vdp2_sprite_priority_set(0, SCENE_SPRITE_PRIORITY);
	vdp2_sprite_priority_set(1, SCENE_MASK_PRIORITY);

	if (kind == KIND_PLANE) {
		_windows_set();
	}
}

static void
_windows_set(void)
{
	const int16_t w0 = _field(FIELD_W0);
	const int16_t w1 = _field(FIELD_W1);
	const int16_t sw = _field(FIELD_SW);
	const int16_t lines = _field(FIELD_LINES);

	if (w0) {
		if (lines) {
			for (uint16_t i = 0; i < SCENE_LW_COUNT; i++) {
				_spans[i].x0 = SCENE_LW_X0 + (i >> 1);
				_spans[i].x1 = SCENE_LW_X1 - (i >> 2);
			}
			window_lines_set(WINDOW_W0, SCENE_VDP2_ADDR(SCENE_LW_VRAM), _lw_table, _spans,
			    SCENE_LW_Y0, SCENE_LW_COUNT);
			window_lines_sync();
		} else {
			window_rect_set(WINDOW_W0, SCENE_W0_X0, SCENE_W0_Y0, FX_W0_X1, SCENE_W0_Y1);
		}
	}

	if (w1) {
		window_rect_set(WINDOW_W1, SCENE_W1_X0, SCENE_W1_Y0, SCENE_W1_X1, SCENE_W1_Y1);
	}

	if (sw) {
		window_sprite_mask_set(true);
	}

	const window_use_t use = {
		.w0 = (w0 != 0),
		.w0_area = _field(FIELD_W0_AREA) ? WINDOW_AREA_OUTSIDE : WINDOW_AREA_INSIDE,
		.w1 = (w1 != 0),
		.w1_area = _field(FIELD_W1_AREA) ? WINDOW_AREA_OUTSIDE : WINDOW_AREA_INSIDE,
		.sprite = (sw != 0),
		.sprite_area = _field(FIELD_SW_AREA) ? WINDOW_AREA_OUTSIDE : WINDOW_AREA_INSIDE,
		.logic = _field(FIELD_LOGIC) ? WINDOW_LOGIC_AND : WINDOW_LOGIC_OR
	};
	window_screen_set(_field(FIELD_TARGET) ? WINDOW_SCREEN_SPRITE : WINDOW_SCREEN_NBG0, &use);
}

// Writes the page's 64x64 pattern name entries as layer2d's _page_fill does: the high word the palette number,
// the low word the character number counted in CHAR_BYTES characters from the character base. The cell under
// dot x of a line is character (x / SCENE_NBG0_STRIPE_DOTS) % SCENE_NBG0_STRIPES.
static void
_page_fill_stripes(uint32_t page)
{
	volatile uint32_t * const pnd = (volatile uint32_t *)page;

	for (uint32_t r = 0; r < PAGE_CELLS; r++) {
		for (uint32_t c = 0; c < PAGE_CELLS; c++) {
			const uint32_t cell = ((c * CELL_DOTS) / SCENE_NBG0_STRIPE_DOTS) % SCENE_NBG0_STRIPES;
			pnd[r * PAGE_CELLS + c] = ((uint32_t)NBG0_PALETTE << PND_PALETTE_SHIFT) |
			    (SCENE_NBG0_CHAR_VRAM / CHAR_BYTES + cell);
		}
	}
}
