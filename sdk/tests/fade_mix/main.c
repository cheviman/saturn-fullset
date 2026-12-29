/**
 *    Name:         main.c
 *    Description:  The test of the fade by mix (#1161, liblayer2d's fade.h). Five strips of 64 dots of one colour:
 *                  NBG0, NBG1, a sprite on ratio register 0, a sprite on ratio register 1 and the back screen. NBG0,
 *                  the first sprite and the back screen are one group, NBG1 and the second sprite the other, each
 *                  with its own amounts. Two fades of 32 steps: to white with from 0, and to a third colour with from
 *                  32. fade_mix.py works out every picture from the same numbers, and each frame the emulator shows
 *                  from the first on must be one of them, whole and in order.
 *                  FADE_MIX_CONTROL RGB888 runs it in colour RAM mode 2, with a target of 8-bit channels.
 *                  FADE_MIX_CONTROL OFFSET fades NBG0, the sprites, NBG1 and the back screen by colour offset, which
 *                  must give other pictures. FADE_MIX_CONTROL TAKEN turns NBG1's colour calculation on before the
 *                  fade, which must stop on the assert that names it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <draw_list.h>
#include <fade.h>

#define CONTROL_NONE	0
/* Not a control: colour RAM mode 2. */
#define CONTROL_RGB888	1
#define CONTROL_OFFSET	2
#define CONTROL_TAKEN	3
#ifndef FADE_MIX_CONTROL
#define FADE_MIX_CONTROL CONTROL_NONE
#endif

/* The scene's numbers, fade_mix.py's too. The colour, 5 bits a channel. */
#define COLOUR_R	4
#define COLOUR_G	17
#define COLOUR_B	29
/* A strip's width: NBG0, NBG1, sprite 0, sprite 1, back. */
#define STRIP		64
#define SCREEN_LINES	224
#define STEPS		32
/* Pictures without a fade before the first, so the sprites are up, and frames each step is held. */
#define PREAMBLE	8
#define HOLD		2

/* VDP2 VRAM: the characters in A0, each plane's page in B0, the back screen's and the line colour's words at the end
 * of B1. */
#define CHAR_VRAM	VDP2_VRAM_ADDR(0, 0x00000)
#define PAGE0_VRAM	VDP2_VRAM_ADDR(2, 0x00000)
#define PAGE1_VRAM	VDP2_VRAM_ADDR(2, 0x04000)
#define BACK0_VRAM	VDP2_VRAM_ADDR(3, 0x1FFF8)
#define BACK1_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFA)
#define BACK2_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFC)
#define LINE_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
/* The back screen before any fade, outside the fade's places. */
#define FIRST_BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFF6)
/* A character number counts in 32-byte characters; a page's name table is 64 x 64 two-word names. */
#define CHAR_BYTES	32
#define CELL_WORDS	8
#define PAGE_CELLS	64
#define CELL_DOTS	8
/* Every dot of the solid cell is code 1. */
#define SOLID_DOTS	0x11111111
/* Colour RAM entries: the planes' palette is 0, the sprites' colour, and the line colour's two. */
#define PLANE_CRAM	1
#define SPRITE_CRAM	0x20
#define LINE_CRAM_A	0x300
#define LINE_CRAM_B	0x301
/* Sprite type 2: colour RAM address in bits 10-0, the colour calculation ratio register in bits 13-11. */
#define SPRITE_TYPE	2
#define SPRITE_RATIO_SHIFT 11
#define SPRITE_PRIORITY	6
#define PLANE_PRIORITY	4

static void _vdp2_set(void);
static void _cram_put(uint32_t index, uint32_t r, uint32_t g, uint32_t b);
static void _page_fill(uint32_t page, uint32_t first);
static void _frame(void);

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(FIRST_BACK_VRAM, RGB1555(1, COLOUR_R, COLOUR_G, COLOUR_B));
	vdp2_tvmd_display_set();
}

#if FADE_MIX_CONTROL != CONTROL_OFFSET
static fade_mix_t _mix = {
	.line_vram = LINE_VRAM,
	.back_vram = { BACK0_VRAM, BACK1_VRAM, BACK2_VRAM },
	.back_color = RGB1555_INITIALIZER(1, COLOUR_R, COLOUR_G, COLOUR_B),
	.back_offset = VDP2_SCRN_COFF_A,
	.groups = {
		{ .screens = VDP2_SCRN_NBG0 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, .sprite_ratios = 0x01 },
		{ .screens = VDP2_SCRN_NBG1 | VDP2_SCRN_SPRITE, .sprite_ratios = 0x02 }
	}
};
#endif

static void
_fade_run(fade_t *fade)
{
	do {
		for (uint32_t i = 0; i < HOLD; i++) {
			_frame();
		}
	} while (fade_step(fade));
}

void
main(void)
{
	_vdp2_set();
	draw_list_init();

	for (uint32_t i = 0; i < PREAMBLE; i++) {
		_frame();
	}

	fade_t fade;

#if FADE_MIX_CONTROL == CONTROL_OFFSET
	fade_start(&fade, VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1 | VDP2_SCRN_SPRITE | VDP2_SCRN_BACK, VDP2_SCRN_COFF_A,
	    &FADE_RGB_NONE, &FADE_RGB_WHITE, STEPS);
	_fade_run(&fade);
	fade_stop(&fade);
#else
#if FADE_MIX_CONTROL == CONTROL_TAKEN
	vdp2_scrn_cc_set(VDP2_SCRN_NBG1);
#endif
	/* The first fade: to white, from nothing. */
	_mix.color = (rgb888_t)RGB888_INITIALIZER(0, 255, 255, 255);
	_mix.line_cram = LINE_CRAM_A;
	_mix.groups[0].from = 0;
	_mix.groups[0].to = FADE_MIX_WHOLE;
	_mix.groups[1].from = 0;
	_mix.groups[1].to = FADE_MIX_WHOLE / 2;
	fade_mix_start(&fade, &_mix, STEPS);
	_fade_run(&fade);
	fade_stop(&fade);
	/* The unfaded picture: a vdp2_sync between a stop and the next start (fade.h). */
	for (uint32_t i = 0; i < HOLD; i++) {
		_frame();
	}

	/* The second: from the whole of another colour, started again over the first's registers. */
	_mix.color = (rgb888_t)RGB888_INITIALIZER(0, 83, 5, 163);
	_mix.line_cram = LINE_CRAM_B;
	_mix.groups[0].from = FADE_MIX_WHOLE;
	_mix.groups[0].to = 0;
	_mix.groups[1].from = FADE_MIX_WHOLE;
	_mix.groups[1].to = FADE_MIX_WHOLE / 4;
	fade_mix_start(&fade, &_mix, STEPS);
	_fade_run(&fade);
#endif

	while (true) {
		_frame();
	}
}

/* One frame with the two sprites, and the registers' shadow sent. */
static void
_frame(void)
{
	draw_list_begin(NULL);

	for (uint32_t i = 0; i < 2; i++) {
		const int32_t x = (2 + i) * STRIP;
		const draw_list_shape_t sprite = {
			.kind = DRAW_LIST_SHAPE_POLYGON,
			.points = {
				INT16_VEC2_INITIALIZER(x, 0),
				INT16_VEC2_INITIALIZER(x + STRIP - 1, 0),
				INT16_VEC2_INITIALIZER(x + STRIP - 1, SCREEN_LINES - 1),
				INT16_VEC2_INITIALIZER(x, SCREEN_LINES - 1)
			},
			.color = SPRITE_CRAM | (i << SPRITE_RATIO_SHIFT),
			.draw_mode = { .cc_mode = VDP1_CMDT_CC_REPLACE }
		};
		draw_list_shape_add(&sprite, 1);
	}

	draw_list_submit();
	vdp1_sync();
	vdp1_sync_wait();
	vdp2_sync();
	vdp2_sync_wait();
}

/* A colour into colour RAM in the disc's mode: 8-bit channels in mode 2, their high 5 bits below. */
static void
_cram_put(uint32_t index, uint32_t r, uint32_t g, uint32_t b)
{
#if FADE_MIX_CONTROL == CONTROL_RGB888
	*(volatile uint32_t *)VDP2_CRAM_ADDR(index * 2) = (b << 16) | (g << 8) | r;
#else
	*(volatile uint16_t *)VDP2_CRAM_ADDR(index) = (uint16_t)(0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3));
#endif
}

static void
_vdp2_set(void)
{
	const vdp2_vram_ctl_t vram_ctl = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&vram_ctl);
	vdp2_cram_mode_set((FADE_MIX_CONTROL == CONTROL_RGB888) ? VDP2_CRAM_MODE_2 : VDP2_CRAM_MODE_1);

	_cram_put(PLANE_CRAM, COLOUR_R << 3, COLOUR_G << 3, COLOUR_B << 3);
	_cram_put(SPRITE_CRAM, COLOUR_R << 3, COLOUR_G << 3, COLOUR_B << 3);

	/* Cell 0 is all code 0 (transparent), cell 1 all code 1. */
	volatile uint32_t * const chars = (volatile uint32_t *)CHAR_VRAM;
	for (uint32_t i = 0; i < CELL_WORDS; i++) {
		chars[i] = 0;
		chars[CELL_WORDS + i] = SOLID_DOTS;
	}
	_page_fill(PAGE0_VRAM, 0);
	_page_fill(PAGE1_VRAM, STRIP / CELL_DOTS);

	for (uint32_t i = 0; i < 2; i++) {
		const vdp2_scrn_t screen = (i == 0) ? VDP2_SCRN_NBG0 : VDP2_SCRN_NBG1;
		const uint32_t page = (i == 0) ? PAGE0_VRAM : PAGE1_VRAM;
		const vdp2_scrn_cell_format_t format = {
			.scroll_screen = screen,
			.ccc = VDP2_SCRN_CCC_PALETTE_16,
			.char_size = VDP2_SCRN_CHAR_SIZE_1X1,
			.pnd_size = 2,
			.aux_mode = VDP2_SCRN_AUX_MODE_0,
			.plane_size = VDP2_SCRN_PLANE_SIZE_1X1,
			.cpd_base = CHAR_VRAM,
			.palette_base = VDP2_CRAM_ADDR(0)
		};
		const vdp2_scrn_normal_map_t map = {
			.plane_a = page, .plane_b = page, .plane_c = page, .plane_d = page
		};
		vdp2_scrn_cell_format_set(&format, &map);
		vdp2_scrn_scroll_x_set(screen, FIX16(0));
		vdp2_scrn_scroll_y_set(screen, FIX16(0));
		vdp2_scrn_priority_set(screen, PLANE_PRIORITY);
	}
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);

	/* NBG0 and NBG1 read their characters in A0 and their names in B0. */
	const vdp2_vram_cycp_bank_t cycp_a0 = {
		.raw = (VDP2_VRAM_CYCP_CHPNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_CHPNDR_NBG1 << 4) | 0xFFFFFF00
	};
	const vdp2_vram_cycp_bank_t cycp_b0 = {
		.raw = (VDP2_VRAM_CYCP_PNDR_NBG0 << 0) | (VDP2_VRAM_CYCP_PNDR_NBG1 << 4) | 0xFFFFFF00
	};
	const vdp2_vram_cycp_bank_t cycp_none = { .raw = 0xFFFFFFFF };
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &cycp_a0);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &cycp_none);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &cycp_b0);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B1, &cycp_none);

	vdp1_env_t env;
	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_PALETTE;
	env.sprite_type = SPRITE_TYPE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
}

/* The strip's cells are cell 1 in a page's 8 columns from column first; the rest of it is cell 0. */
static void
_page_fill(uint32_t page, uint32_t first)
{
	volatile uint32_t * const names = (volatile uint32_t *)page;

	for (uint32_t r = 0; r < PAGE_CELLS; r++) {
		for (uint32_t c = 0; c < PAGE_CELLS; c++) {
			const uint32_t cell = ((c >= first) && (c < first + (STRIP / CELL_DOTS))) ? 1 : 0;

			names[r * PAGE_CELLS + c] = (CHAR_VRAM & 0x7FFFF) / CHAR_BYTES + cell;
		}
	}
}
