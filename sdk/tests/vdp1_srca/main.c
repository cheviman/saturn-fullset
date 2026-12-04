/**
 *    Name:         main.c
 *    Description:  The console probe of #352: what the VDP1 does with a CMDSRCA whose low two bits aren't 0, which
 *                  ST-013-R3 6.5, p. 103 fixes at 00B. One character, a staircase of 4 bits a dot whose row r (from
 *                  0) lights its leftmost r + 1 dots, drawn 8 rows high with CMDSRCA at its address / 8 plus 0, 1,
 *                  2, 3, 4 and 8, each as a normal sprite and as a scaled one. 8 bytes are one row, so a sprite's
 *                  top bar says which byte the VDP1 read first: it has (bytes past the staircase) / 8 + 1 dots.
 *                  +0, +4 and +8 are legal addresses, the controls: their top bars have 1, 5 and 9 dots whatever
 *                  the answer. In +1, +2 and +3, bars of 2, 3 and 4 dots say the VDP1 reads from the address as
 *                  written (8-byte units); 1 dot, the one of +0, says it takes the two bits as 0. Anything else is
 *                  what the photo shows. It draws; it checks nothing: the console is the reference.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

// The screen: 320x224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224).
#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224

// The back screen, which shows through the transparent dots: dark blue, so the white and green bars stand out.
#define BACK_COLOR		RGB1555(1, 0, 0, 8)
// The back screen's word, at the end of VRAM-B1.
#define BACK_VRAM		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The staircase: 16 dots wide at 4 bits a dot (8 bytes a row, CMDSRCA's unit), 16 rows, 128 bytes.
#define STAIR_WIDTH		16
#define STAIR_ROWS		16
#define STAIR_ROW_BYTES		(STAIR_WIDTH / 2)
#define STAIR_ROW_WORDS		(STAIR_ROW_BYTES / 2)
// A word holds 4 dots of 4 bits, the leftmost in its top bits (ST-013-R3, character patterns).
#define DOTS_PER_WORD		4
#define DOT_BITS		4

// The rows a sprite draws: at +8, 64 bytes, the last 8 of the staircase, so no sprite reads past it.
#define SPRITE_ROWS		8

// The dot values of the even and odd rows, so two bars side by side can be counted apart, and their colours.
#define DOT_EVEN		1
#define DOT_ODD			2
#define COLOR_EVEN		RGB1555(1, 31, 31, 31)
#define COLOR_ODD		RGB1555(1, 0, 31, 0)

// VDP1 VRAM: the staircase on a 20H-byte boundary, and its lookup table of 16 words on another (ST-013-R3 3.3).
#define STAIR_VRAM		0x10000
#define LUT_VRAM		0x18000
#define LUT_COLORS		16

// Where the sprites are: a row each, 32 dots apart, the normal one and the scaled one (3x) side by side.
#define ROW_Y			32
#define ROW_STEP		32
#define NORMAL_X		24
#define SCALED_X		56
#define SCALE			3

// The sprite layer's priority, above the back screen (the VDP2's sprite register 0, which an RGB dot takes).
#define SPRITE_PRIORITY		6

// The text: its column right of the sprites, and the first sprite row's text row (ROW_Y / 8, a step of
// ROW_STEP / 8 rows).
#define TEXT_COL		21
#define TEXT_ROW		(ROW_Y / 8)
#define TEXT_ROW_STEP		(ROW_STEP / 8)

// CMDSRCA's offsets from the staircase's address / 8, in the order of the rows.
static const uint16_t _offsets[] = { 0, 1, 2, 3, 4, 8 };

#define OFFSET_COUNT		(sizeof(_offsets) / sizeof(_offsets[0]))

// The command list: the preamble's system clip, user clip and local coordinates, two sprites a row, the end.
#define CMDT_SYSTEM_CLIP	0
#define CMDT_SPRITES		3
#define CMDT_END		(CMDT_SPRITES + (2 * OFFSET_COUNT))
#define CMDT_COUNT		(CMDT_END + 1)

static vdp1_cmdt_t _cmdts[CMDT_COUNT];

static void
_character_write(void)
{
	volatile uint16_t * const stair = (volatile uint16_t *)VDP1_VRAM(STAIR_VRAM);

	for (uint32_t row = 0; row < STAIR_ROWS; row++) {
		const uint16_t value = ((row & 1) == 0) ? DOT_EVEN : DOT_ODD;

		for (uint32_t w = 0; w < STAIR_ROW_WORDS; w++) {
			uint16_t word = 0;

			for (uint32_t dot = 0; dot < DOTS_PER_WORD; dot++) {
				const uint16_t index = (((w * DOTS_PER_WORD) + dot) <= row) ? value : 0;

				word = (uint16_t)((word << DOT_BITS) | index);
			}

			stair[(row * STAIR_ROW_WORDS) + w] = word;
		}
	}

	volatile uint16_t * const lut = (volatile uint16_t *)VDP1_VRAM(LUT_VRAM);

	for (uint32_t i = 0; i < LUT_COLORS; i++) {
		lut[i] = 0;
	}
	lut[DOT_EVEN] = COLOR_EVEN.raw;
	lut[DOT_ODD] = COLOR_ODD.raw;
}

// The staircase through its lookup table, 8 rows from CMDSRCA's offset. Dot 0 is transparent.
static void
_sprite_set(vdp1_cmdt_t *cmdt, uint16_t offset)
{
	const vdp1_cmdt_draw_mode_t draw_mode = {
		.end_code_disable = true,
		.color_mode = VDP1_CMDT_CM_CLUT_16,
		.cc_mode = VDP1_CMDT_CC_REPLACE
	};

	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_color_mode1_set(cmdt, VDP1_VRAM(LUT_VRAM));
	vdp1_cmdt_char_base_set(cmdt, VDP1_VRAM(STAIR_VRAM));
	vdp1_cmdt_char_size_set(cmdt, STAIR_WIDTH, SPRITE_ROWS);

	// The offset goes into CMDSRCA itself, after the staircase's address / 8.
	cmdt->cmd_srca += offset;
}

static void
_list_set(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	vdp1_env_set(&env);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);

	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local = INT16_VEC2_INITIALIZER(0, 0)
	};

	vdp1_env_preamble_populate(_cmdts, &coords);

	for (uint32_t i = 0; i < OFFSET_COUNT; i++) {
		const int16_t y = (int16_t)(ROW_Y + (i * ROW_STEP));
		vdp1_cmdt_t * const normal = &_cmdts[CMDT_SPRITES + (2 * i)];
		vdp1_cmdt_t * const scaled = &_cmdts[CMDT_SPRITES + (2 * i) + 1];

		vdp1_cmdt_normal_sprite_set(normal);
		_sprite_set(normal, _offsets[i]);
		normal->cmd_xa = NORMAL_X;
		normal->cmd_ya = y;

		// Its two points are the upper left and lower right dots (ST-013-R3, scaled sprite draw command).
		vdp1_cmdt_scaled_sprite_set(scaled);
		_sprite_set(scaled, _offsets[i]);
		scaled->cmd_xa = SCALED_X;
		scaled->cmd_ya = y;
		scaled->cmd_xc = (int16_t)(SCALED_X + (STAIR_WIDTH * SCALE) - 1);
		scaled->cmd_yc = (int16_t)(y + (SPRITE_ROWS * SCALE) - 1);
	}

	vdp1_cmdt_end_set(&_cmdts[CMDT_END]);
}

static void
_text_put(void)
{
	char line[64];

	dbgio_puts("\x1B[1;2H#352: CMDSRCA's low two bits");
	dbgio_puts("\x1B[2;2Htop bar = dots read first");

	for (uint32_t i = 0; i < OFFSET_COUNT; i++) {
		const char * const note = ((_offsets[i] & 3) == 0) ? "control" : "?";

		(void)snprintf(line, sizeof(line), "\x1B[%lu;%dHSRCA +%u %s",
		    (unsigned long)(TEXT_ROW + 1 + (i * TEXT_ROW_STEP)), TEXT_COL, _offsets[i], note);
		dbgio_puts(line);
	}

	dbgio_flush();
}

void
main(void)
{
	_character_write();
	_list_set();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	_text_put();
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

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOR);
	vdp2_tvmd_display_set();
}
