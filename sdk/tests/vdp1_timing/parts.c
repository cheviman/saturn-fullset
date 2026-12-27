/**
 *    Name:         parts.c
 *    Description:  The second VDP1 timing disc's cases (#524): the commands of vdp1_timing_parts.h's table, the frame
 *                  buffer modes they are drawn in and the count of the dots they leave. The timed run is main.c's, the
 *                  same #428's disc has.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 */

#include "parts.h"

const vt_case_t parts_cases[VT_CASE_COUNT] = {
#define CASE_ENTRY(name, kind, count, character, char_side, shape, color_mode, pmod, buffer, window, gap) \
	{ #name, kind, count, character, char_side, shape, color_mode, pmod, buffer, window, gap },
	VT_CASES(CASE_ENTRY)
#undef CASE_ENTRY
};

// ---------- The shapes ----------
#define P(x, y)			INT16_VEC2_INITIALIZER(x, y)
// A rectangle from (x, y), its last dots included.
#define RECT(x, y, w, h)	{ P(x, y), P((x) + (w) - 1, y), P((x) + (w) - 1, (y) + (h) - 1), P(x, (y) + (h) - 1) }
// A line from A to B; C and D aren't read.
#define LINE(xa, ya, xb, yb)	{ P(xa, ya), P(xb, yb), P(0, 0), P(0, 0) }

static const int16_vec2_t _shapes[PARTS_SHAPES][4] = {
	[VT_SHAPE_64] = RECT(8, 8, 64, 64),
	[VT_SHAPE_32] = RECT(8, 8, 32, 32),
	[VT_SHAPE_16] = RECT(8, 8, 16, 16),
	[VT_SHAPE_128] = RECT(8, 8, 128, 128),
	[VT_SHAPE_W32] = RECT(8, 8, 32, 64),
	[VT_SHAPE_W16] = RECT(8, 8, 16, 64),
	[VT_SHAPE_W8] = RECT(8, 8, 8, 64),
	[VT_SHAPE_W128] = RECT(8, 8, 128, 64),
	[VT_SHAPE_H32] = RECT(8, 8, 64, 32),
	[VT_SHAPE_H128] = RECT(8, 8, 64, 128),
	[VT_SHAPE_96_48] = RECT(8, 8, 96, 48),
	[VT_SHAPE_STRADDLE] = RECT(288, 8, 64, 64),
	[VT_SHAPE_ENTER] = RECT(-400, 8, 472, 64),
	[VT_SHAPE_SHEAR_X] = { P(8, 8), P(71, 8), P(103, 71), P(40, 71) },
	[VT_SHAPE_SHEAR_Y] = { P(8, 8), P(71, 40), P(71, 103), P(8, 71) },
	[VT_SHAPE_DIAMOND] = { P(72, 8), P(135, 71), P(72, 134), P(9, 71) },
	[VT_SHAPE_LINE_16] = LINE(8, 8, 23, 8),
	[VT_SHAPE_LINE_64] = LINE(8, 8, 71, 8),
	[VT_SHAPE_LINE_256] = LINE(8, 8, 263, 8),
	[VT_SHAPE_LINE_V64] = LINE(8, 8, 8, 71),
	[VT_SHAPE_LINE_D64] = LINE(8, 8, 71, 71),
	[VT_SHAPE_LINE_OUT] = LINE(400, 8, 463, 8),
	// The zoom point and the display size (ST-013-R3 7.5): 31 ends the part 31 dots past the point, 32 dots.
	//? Whether the console counts the size so is what the dots say: 1024 a part if it does.
	[VT_SHAPE_ZOOM_32] = { P(8, 8), P(31, 31), P(0, 0), P(0, 0) },
#if VT_PARTS == 2
	[VT_SHAPE_W60] = RECT(8, 8, 60, 64),
	[VT_SHAPE_W56] = RECT(8, 8, 56, 64),
	[VT_SHAPE_W48] = RECT(8, 8, 48, 64),
	[VT_SHAPE_W40] = RECT(8, 8, 40, 64),
	[VT_SHAPE_W24] = RECT(8, 8, 24, 64),
	[VT_SHAPE_W96] = RECT(8, 8, 96, 64),
	[VT_SHAPE_W192] = RECT(8, 8, 192, 64),
	[VT_SHAPE_W256] = RECT(8, 8, 256, 64),
	[VT_SHAPE_W4] = RECT(8, 8, 4, 64),
	[VT_SHAPE_W6] = RECT(8, 8, 6, 64),
	[VT_SHAPE_W12] = RECT(8, 8, 12, 64),
	[VT_SHAPE_W20] = RECT(8, 8, 20, 64),
	[VT_SHAPE_STRAD32] = RECT(304, 8, 32, 64),
	[VT_SHAPE_16_AT0] = RECT(0, 0, 16, 16),
	[VT_SHAPE_16_AT8] = RECT(8, 8, 16, 16),
	[VT_SHAPE_16_AT16] = RECT(16, 16, 16, 16)
#endif
};

// ---------- The characters ----------
// 64 x 64 dots at 4 bits a dot: 4 dots a word.
#define CHAR_4BPP_WORDS		((64 * 64) / 4)
#define CHAR_4BPP_ROW_WORDS	(64 / 4)
#define CHAR_FILL		0x5555
// The word of a row with dots 12 to 15, its last two the end code of 16 colours (FH).
#define CHAR_END_WORD		3
#define CHAR_END_FILL		0x55FF

void
parts_textures_make(void)
{
#if VT_PARTS == 2
	// A 256 dot wide character at 4 bits a dot takes 8 KB, and others up to 32: all of the region, no end code.
	volatile uint16_t * const full = (volatile uint16_t *)VDP1_VRAM(CHAR_OFFSET);

	for (uint32_t i = 0; i < ((LUT_OFFSET - CHAR_OFFSET) / 2); i++) {
		full[i] = CHAR_FILL;
	}
#endif

	volatile uint16_t * const clear = (volatile uint16_t *)VDP1_VRAM(CHAR_CLEAR_OFFSET);
	volatile uint16_t * const end = (volatile uint16_t *)VDP1_VRAM(CHAR_END_OFFSET);

	for (uint32_t i = 0; i < CHAR_4BPP_WORDS; i++) {
		clear[i] = 0;
		end[i] = ((i % CHAR_4BPP_ROW_WORDS) == CHAR_END_WORD) ? CHAR_END_FILL : CHAR_FILL;
	}
}

// ---------- The commands ----------
#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223

uint32_t
parts_window_make(vdp1_cmdt_t *cmdt, const vt_case_t *c)
{
	int16_vec2_t upper_left = INT16_VEC2_INITIALIZER(0, 0);
	int16_vec2_t lower_right = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);

	switch (c->window) {
	case VT_WINDOW_ALL:
		break;
	case VT_WINDOW_LEFT:
		lower_right.x = 39;
		break;
	case VT_WINDOW_RIGHT:
		upper_left.x = 40;
		break;
	case VT_WINDOW_FAR:
		upper_left.x = 200;
		break;
	default:
		return 0;
	}

	vdp1_cmdt_user_clip_coord_set(cmdt);
	vdp1_cmdt_vtx_user_clip_coord_set(cmdt, upper_left, lower_right);

	return 1;
}

static uint32_t
_char_offset_get(uint8_t character)
{
	switch (character) {
	case VT_CHAR_CLEAR:
		return CHAR_CLEAR_OFFSET;
	case VT_CHAR_END:
		return CHAR_END_OFFSET;
	default:
		return CHAR_OFFSET;
	}
}

void
parts_command_make(vdp1_cmdt_t *cmdt, const vt_case_t *c, uint32_t i, rgb1555_t color)
{
#if VT_PARTS == 2
	if (c->kind == VT_KIND_PERF) {
		// perf_meter's _polygon_make (sdk/tests/perf_meter/times.c): the same places and colours.
		const int16_t x = (int16_t)((i % 20) * 16);
		const int16_t y = (int16_t)(((i / 20) * 16) % (SCREEN_LAST_Y + 1 - 16));
		const int16_vec2_t points[4] = RECT(x, y, 16, 16);
		const vdp1_cmdt_draw_mode_t mode = { .raw = 0x0000 };

		vdp1_cmdt_polygon_set(cmdt);
		vdp1_cmdt_draw_mode_set(cmdt, mode);
		vdp1_cmdt_color_set(cmdt, RGB1555(1, 31, i & 31, 8));
		vdp1_cmdt_vtx_set(cmdt, points);
		return;
	}
#else
	(void)i;
#endif

	const int16_vec2_t * const shape = _shapes[c->shape];
	const bool textured = (c->kind == VT_KIND_SPRITE) || (c->kind == VT_KIND_SCALED) || (c->kind == VT_KIND_ZOOMED) ||
	    (c->kind == VT_KIND_DISTORTED);
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = (uint16_t)(c->pmod | (c->color_mode << 3)) };

	switch (c->kind) {
	case VT_KIND_POLYGON:
		vdp1_cmdt_polygon_set(cmdt);
		break;
	case VT_KIND_SPRITE:
		vdp1_cmdt_normal_sprite_set(cmdt);
		break;
	case VT_KIND_SCALED:
		vdp1_cmdt_scaled_sprite_set(cmdt);
		break;
	case VT_KIND_ZOOMED:
		vdp1_cmdt_scaled_sprite_set(cmdt);
		vdp1_cmdt_zoom_set(cmdt, VDP1_CMDT_ZOOM_POINT_UPPER_LEFT);
		break;
	case VT_KIND_DISTORTED:
		vdp1_cmdt_distorted_sprite_set(cmdt);
		break;
	case VT_KIND_LINE:
		vdp1_cmdt_line_set(cmdt);
		break;
	case VT_KIND_POLYLINE:
		vdp1_cmdt_polyline_set(cmdt);
		break;
	default:
		return;
	}

	vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
	vdp1_cmdt_vtx_set(cmdt, shape);

	if (textured) {
		// CMDCOLR: the lookup table's address / 8 in mode 1, colour bank 0 in the others (main.c's _sprite_make).
		cmdt->cmd_colr = (c->color_mode == 1) ? (uint16_t)(LUT_OFFSET >> 3) : 0;
		vdp1_cmdt_char_base_set(cmdt, VDP1_VRAM(_char_offset_get(c->character)));
		#if VT_PARTS == 2
		// The shape's height, so that only the width is scaled (SCL_32 is the second disc's case, and scales both).
		vdp1_cmdt_char_size_set(cmdt, c->char_side, (c->shape == VT_SHAPE_32) ? c->char_side :
		    (uint16_t)(shape[3].y - shape[0].y + 1));
#else
		vdp1_cmdt_char_size_set(cmdt, c->char_side, c->char_side);
#endif
	} else {
		vdp1_cmdt_color_set(cmdt, color);
	}
	if ((c->pmod & VT_PMOD_GOURAUD) == VT_PMOD_GOURAUD) {
		vdp1_cmdt_gouraud_base_set(cmdt, VDP1_VRAM(GOURAUD_OFFSET));
	}
}

// ---------- The frame buffer ----------
// TVMR's TVM (ST-013-R3 4.1, p. 36) and FBCR's DIE, bit 3, and DIL, bit 2 (4.2, p. 39).
#define TVM_8			0x0001
#define TVM_ROT_16		0x0002
#define TVM_ROT_8		0x0003
#define FBCR_DIE		0x0008
#define FBCR_DIL		0x0004

uint16_t
parts_tvmr_get(uint8_t buffer)
{
	switch (buffer) {
	case VT_BUFFER_8:
		return TVM_8;
	case VT_BUFFER_ROT_16:
		return TVM_ROT_16;
	case VT_BUFFER_ROT_8:
		return TVM_ROT_8;
	default:
		return 0;
	}
}

uint16_t
parts_fbcr_get(uint8_t buffer)
{
	switch (buffer) {
	case VT_BUFFER_DIE_EVEN:
		return FBCR_DIE;
	case VT_BUFFER_DIE_ODD:
		return FBCR_DIE | FBCR_DIL;
	default:
		return 0;
	}
}

// The frame buffer being drawn, the only one the CPU sees (VDP1_FB): 1024 bytes a line, 512 in the 512 x 512 mode.
#define LINE_BYTES		1024
#define LINE_BYTES_ROT_8	512
#define SCREEN_WIDTH		(SCREEN_LAST_X + 1)
#define SCREEN_HEIGHT		(SCREEN_LAST_Y + 1)

static bool
_is_8bpp(uint8_t buffer)
{
	return (buffer == VT_BUFFER_8) || (buffer == VT_BUFFER_ROT_8);
}

static volatile uint16_t *
_line_get(uint8_t buffer, uint32_t y)
{
	const uint32_t bytes = (buffer == VT_BUFFER_ROT_8) ? LINE_BYTES_ROT_8 : LINE_BYTES;

	return (volatile uint16_t *)VDP1_FB(y * bytes);
}

static uint32_t
_line_words(uint8_t buffer)
{
	return _is_8bpp(buffer) ? (SCREEN_WIDTH / 2) : SCREEN_WIDTH;
}

void
parts_dots_clear(uint8_t buffer)
{
	const uint32_t words = _line_words(buffer);

	for (uint32_t y = 0; y < SCREEN_HEIGHT; y++) {
		volatile uint16_t * const line = _line_get(buffer, y);

		for (uint32_t x = 0; x < words; x++) {
			line[x] = 0;
		}
	}
}

uint32_t
parts_dots_count(uint8_t buffer)
{
	const uint32_t words = _line_words(buffer);
	const bool two_dots = _is_8bpp(buffer);
	uint32_t dots = 0;

	for (uint32_t y = 0; y < SCREEN_HEIGHT; y++) {
		volatile uint16_t * const line = _line_get(buffer, y);

		for (uint32_t x = 0; x < words; x++) {
			const uint16_t word = line[x];

			if (two_dots) {
				dots += ((word & 0xFF00) != 0) ? 1 : 0;
				dots += ((word & 0x00FF) != 0) ? 1 : 0;
			} else {
				dots += (word != 0) ? 1 : 0;
			}
		}
	}

	return dots;
}
