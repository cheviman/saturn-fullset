/**
 *    Name:         main.c
 *    Description:  The external screen disc (#1061): shows, with a sprite in front and a scroll screen behind, what the
 *                  VDP2 takes from the cartridge slot's EXBG lines in NBG1's place. A goes to the next step and B to the
 *                  one before; the page says which it is and what the board needs in it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The board: a cartridge edge with EXBG0-23 each tied high or low through its own resistor, a jumper a colour, and one
 *    that puts EXON high or low; nothing on the A-bus, and no Video CD card in the console, which drives the same lines
 *    (docs/research.md, "The cartridge connector"). The slot is the board's, so the disc is a CD-R.
 *
 *    Step 1 at the start is the console before any call of vdp2_scrn_external_set(); come back to by the pad, it is the
 *    one after vdp2_scrn_external_set(false): sdk/tests/external_screen.py asks for the same picture.
 *
 *    The text is a sprite: dbgio's is NBG3, which NBG1's 11B in N1CHCN takes off the display (ST-058-R2, p. 61).
 */

#include <janus.h>
#include <scroll_plane.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define VERSION		"external_screen 0.1.0 (#1061)"

#define SCREEN_WIDTH	320
#define SCREEN_HEIGHT	224
#define BITMAP_WIDTH	512
#define BITMAP_HEIGHT	256

// Behind the external screen the plane, before it the sprites: the square and the text
#define PLANE_PRIORITY		1
#define EXTERNAL_PRIORITY	4
#define SPRITE_PRIORITY		6

// Half of each in step 5's colour calculation (ST-058-R2, 12.1: 31 less the top's part, in 32nds)
#define HALF_RATIO		15

// The plane's vertical stripes, wide enough to tell on a photo of a TV
#define STRIPE_WIDTH		32
#define STRIPES			4

// The sprite: a white square on the lower half, clear of the text
#define SPRITE_X		128
#define SPRITE_Y		128
#define SPRITE_SIZE		64

// The text's panel, one sprite of RGB dots
#define PANEL_X			8
#define PANEL_Y			16
#define PANEL_WIDTH		304
#define PANEL_HEIGHT		48
#define PANEL_LINES		(PANEL_HEIGHT / DBGIO_FONT_DEFAULT_SIZE)
#define PANEL_COLUMNS		(PANEL_WIDTH / DBGIO_FONT_DEFAULT_SIZE)
#define PANEL_BACK		RGB1555(1, 0, 0, 0)
#define PANEL_INK		RGB1555(1, 31, 31, 0)

#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)

typedef struct {
	bool external;
	bool colour_calculation;
	const char *title;
	const char *look;
} step_t;

static const step_t _steps[] = {
	{ false, false, "EXBGEN off", "the same with the board and without" },
	{ true, false, "EXBGEN on, slot empty", "write down whatever it shows" },
	{ true, false, "EXBGEN on, the board", "red, green, blue, then all" },
	{ true, false, "EXBGEN on, EXON's other level", "red, green, blue, then all" },
	{ true, true, "EXBGEN on, colour calculation", "half stripes, the sprite whole" }
};

#define STEPS	(sizeof(_steps) / sizeof(*_steps))

static plane_layer_t _layer;

static void
_stripes_draw(void)
{
	static const rgb1555_t colours[STRIPES] = {
		RGB1555_INITIALIZER(1, 8, 8, 8), RGB1555_INITIALIZER(1, 20, 20, 20),
		RGB1555_INITIALIZER(1, 24, 12, 0), RGB1555_INITIALIZER(1, 0, 16, 20)
	};
	volatile uint16_t * const bitmap = (volatile uint16_t *)(uintptr_t)plane_vram_get(&_layer, VDP2_SCRN_NBG0);

	for (uint32_t y = 0; y < SCREEN_HEIGHT; y++) {
		for (uint32_t x = 0; x < SCREEN_WIDTH; x++) {
			bitmap[(y * BITMAP_WIDTH) + x] = colours[(x / STRIPE_WIDTH) % STRIPES].raw;
		}
	}
}

static volatile uint16_t *
_panel_get(void)
{
	vdp1_vram_partitions_t partitions;

	vdp1_vram_partitions_get(&partitions);

	return (volatile uint16_t *)partitions.texture_base;
}

// A line of the panel, its rest cleared
static void
_line_draw(uint32_t line, const char *text)
{
	const uint8_t * const glyphs = dbgio_font_default_get()->cg;
	volatile uint16_t * const panel = &_panel_get()[line * DBGIO_FONT_DEFAULT_SIZE * PANEL_WIDTH];

	for (uint32_t column = 0; column < PANEL_COLUMNS; column++) {
		const uint8_t code = (*text != '\0') ? (uint8_t)*text++ : ' ';
		const uint8_t * const glyph = &glyphs[code * DBGIO_FONT_DEFAULT_GLYPH_BYTES];

		for (uint32_t y = 0; y < DBGIO_FONT_DEFAULT_SIZE; y++) {
			for (uint32_t x = 0; x < DBGIO_FONT_DEFAULT_SIZE; x++) {
				panel[(y * PANEL_WIDTH) + (column * DBGIO_FONT_DEFAULT_SIZE) + x] =
				    (((glyph[y] >> x) & 1) != 0) ? PANEL_INK.raw : PANEL_BACK.raw;
			}
		}
	}
}

// One list, which the automatic mode draws every field
static void
_sprites_draw(void)
{
	static const vdp1_env_coords_t env_coords = {
		.system_clip  = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local        = INT16_VEC2_INITIALIZER(0, 0)
	};
	static const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(SPRITE_X, SPRITE_Y),
		INT16_VEC2_INITIALIZER(SPRITE_X + SPRITE_SIZE - 1, SPRITE_Y),
		INT16_VEC2_INITIALIZER(SPRITE_X + SPRITE_SIZE - 1, SPRITE_Y + SPRITE_SIZE - 1),
		INT16_VEC2_INITIALIZER(SPRITE_X, SPRITE_Y + SPRITE_SIZE - 1)
	};
	/* vdp1_cmdt_vtx_set reads four; a normal sprite is placed by the first */
	static const int16_vec2_t panel_points[4] = { INT16_VEC2_INITIALIZER(PANEL_X, PANEL_Y) };
	const volatile uint16_t * const panel = _panel_get();
	// The preamble's three commands (vdp1_env.c), the square, the panel and the end
	vdp1_cmdt_list_t * const list = vdp1_cmdt_list_alloc(6);
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };
	const vdp1_cmdt_draw_mode_t panel_mode = { .color_mode = VDP1_CMDT_CM_RGB_32768 };

	vdp1_env_preamble_populate(list->cmdts, &env_coords);

	vdp1_cmdt_polygon_set(&list->cmdts[3]);
	vdp1_cmdt_draw_mode_set(&list->cmdts[3], draw_mode);
	vdp1_cmdt_color_set(&list->cmdts[3], RGB1555(1, 31, 31, 31));
	vdp1_cmdt_link_type_set(&list->cmdts[3], VDP1_CMDT_LINK_TYPE_JUMP_NEXT);
	vdp1_cmdt_vtx_set(&list->cmdts[3], points);

	vdp1_cmdt_normal_sprite_set(&list->cmdts[4]);
	vdp1_cmdt_draw_mode_set(&list->cmdts[4], panel_mode);
	vdp1_cmdt_char_base_set(&list->cmdts[4], (vdp1_vram_t)panel);
	vdp1_cmdt_char_size_set(&list->cmdts[4], PANEL_WIDTH, PANEL_HEIGHT);
	vdp1_cmdt_link_type_set(&list->cmdts[4], VDP1_CMDT_LINK_TYPE_JUMP_NEXT);
	vdp1_cmdt_vtx_set(&list->cmdts[4], panel_points);

	vdp1_cmdt_end_set(&list->cmdts[5]);
	list->count = 6;

	vdp1_sync_cmdt_list_put(list, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp1_sync_wait();
}

static void
_step_set(uint32_t step)
{
	const step_t * const s = &_steps[step];
	const vdp2_scrn_disp_t others = vdp2_scrn_display_get() & ~VDP2_SCRN_DISP_NBG1;

	vdp2_scrn_external_set(s->external, VDP2_SCRN_CCC_RGB_16770000, VDP2_SCRN_EXTERNAL_AREA_DISPLAY);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG1, s->external ? EXTERNAL_PRIORITY : 0);
	vdp2_scrn_display_set(s->external ? (others | VDP2_SCRN_DISP_NBG1) : others);

	if (s->colour_calculation) {
		vdp2_scrn_cc_ratio_set(VDP2_SCRN_NBG1, HALF_RATIO);
		vdp2_scrn_cc_set(VDP2_SCRN_NBG1);
	} else {
		vdp2_scrn_cc_unset(VDP2_SCRN_NBG1);
	}
}

static void
_page_show(uint32_t step)
{
	const step_t * const s = &_steps[step];

	char line[PANEL_COLUMNS + 1];

	_line_draw(0, VERSION);
	_line_draw(1, "");
	(void)snprintf(line, sizeof(line), "step %lu of %lu", (unsigned long)(step + 1), (unsigned long)STEPS);
	_line_draw(2, line);
	_line_draw(3, s->title);
	_line_draw(4, s->look);
	_line_draw(PANEL_LINES - 1, "A next, B back");
}

int
main(void)
{
	static const plane_t planes[] = {
		{
			.screen = VDP2_SCRN_NBG0,
			.colours = PLANE_BANKS_COLOURS_32768,
			.bitmap = true,
			.picture = NULL,
			.picture_width = BITMAP_WIDTH,
			.picture_height = BITMAP_HEIGHT,
			.priority = PLANE_PRIORITY,
			.opaque = false,
			.pn_bank = PLANE_BANKS_ANY,
			.cg_bank = VDP2_VRAM_BANK_A0
		}
	};

	plane_layer_set(&_layer, planes, 1, &PLANE_LAYER_CONFIG_DEFAULT);
	_stripes_draw();
	input_init();

	uint32_t step;
	step = 0;

	_page_show(step);
	_sprites_draw();

	while (true) {
		input_update();

		const input_device_t * const pad = input_get(0);
		const uint32_t pressed = ((pad != NULL) && (input_count() > 0)) ? pad->pressed : 0;
		uint32_t next;
		next = step;

		if ((pressed & INPUT_A) != 0) {
			next = (step + 1) % STEPS;
		} else if ((pressed & INPUT_B) != 0) {
			next = (step + STEPS - 1) % STEPS;
		}

		if (next != step) {
			step = next;
			_step_set(step);
			_page_show(step);
		}

		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, RGB1555(1, 0, 0, 8));
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp1_env_default_set();
	vdp2_tvmd_display_set();
}
