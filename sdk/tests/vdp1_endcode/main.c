/**
 *    Name:         main.c
 *    Description:  The console probe of #283: where the VDP1 ends a sprite's line on an end code in the 64 and
 *                  128-colour modes and with horizontal inversion, which ST-013-R3 shows only in pictures (pp.86-88,
 *                  Figure 6.10). Every case is a one-row character of 16 dots, 1 2 V 3 4 V 5 6 ... E: the value V
 *                  twice, at dots 2 and 5. The VDP1 draws all of them once over a background polygon (PTMR 01B,
 *                  manual mode with no change, so the drawn bank stays the one the CPU reads), the CPU reads the
 *                  frame buffer back and prints, for each case, which of the character's 16 dots were drawn (a mask,
 *                  the character's dot 0 at bit 15, the same for an inverted sprite) and the value the first V left.
 *                  D800 is "the first V transparent, the second ends the line" in the character's order; FFFF is
 *                  "V a colour"; 1BFF is the end codes met from the character's right end. The controls: the
 *                  16-colour end code FH with ECD 0 and 1 (the ECD rows, p.147), the background left where nothing
 *                  draws, and a second drawing that reads back the same. It checks nothing else: the console is
 *                  the reference.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define VERSION			"vdp1_endcode 0.1.0 (#283)"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define CLEAR_LINE		"\x1b[2K"
#define ROW_COL_AT		"\x1b[%lu;%luH"

// ---------- The VDP1's registers (ST-013-R3, chapter 4) ----------
// TVMR 0: 16 bits a dot, no rotation, NTSC/PAL, VBE 0 (4.1, Table 4.2, p.35).
#define TVMR_16BPP		0x0000
// FBCR: FCM 1, FCT 0, manual mode (erase): the display bank is erased in the next field and the banks never change,
// so the back screen accepts character drawing until a change is specified (4.2, pp.38-39). Only the bank being drawn
// can be accessed by the CPU (4.2, p.38), so the one drawn here is the one read back.
#define FBCR_MANUAL_ERASE	0x0002
// PTMR: 00B idle, 01B "starts drawing when 01B is written" (4.3, p.45).
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
// EDSR's CEF, bit 1: the draw end command was fetched (4.6, pp.52-53).
#define EDSR_CEF		0x0002

// The frame buffer at 16 bits a dot is 512 dots by 256 lines (Table 4.2, p.35), a word a dot.
#define FB_LINE_WORDS		512

// ---------- The cases ----------
// A character of 16 dots by one row: dots 0-15 hold 1 2 V 3 4 V 5 6 7 8 9 A B C D E.
#define CHAR_DOTS		16
#define CHAR_ROWS		1
#define V_FIRST			2
#define V_SECOND		5
static const uint8_t _char_dots[CHAR_DOTS] = { 1, 2, 0, 3, 4, 0, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 };

// The masks the disc names, the character's dot 0 at bit 15.
// The first V transparent, the second ends the line, in the character's order: dots 0, 1, 3 and 4.
#define MASK_END_IN_ORDER	0xD800
// Every dot drawn: V is a colour.
#define MASK_ALL		0xFFFF

// The colour bank of every case: bit 8, above the dot's bits in every bank mode (modes 0, 2, 3 and 4 keep CMDCOLR's
// bits 15-4, 15-6, 15-7 and 15-8, Mode 0-4, pp.89-91), so every drawn dot reads 01xxH.
#define BANK			0x0100
// The background the polygon leaves: no drawn dot can read it (they all have the bank's bit 8).
#define BACKGROUND		0x0003
// The dot's bits each colour mode writes (Mode 0-4, pp.89-91: in modes 2 and 3 the top 2 bits are dropped, and in
// mode 3 the top 1 bit too).
#define DOT_MASK_4BIT		0x0F
#define DOT_MASK_64		0x3F
#define DOT_MASK_128		0x7F
#define DOT_MASK_256		0xFF

#define CASE_CONTROL		0x01
#define CASE_FLIP		0x02
#define CASE_ECD		0x04

struct endcode_case {
	char name[9];
	uint8_t mode;		// CMDPMOD's colour mode, bits 5-3 (p.89)
	uint8_t value;		// V
	uint8_t flags;
	uint16_t expected;	// a control's mask
};

static const struct endcode_case _cases[] = {
	// 16 colours, colour bank (mode 0) and lookup table (mode 1): FH is the end code (p.147's ECD rows)
	{ "0 F  e0 ", VDP1_CMDT_CM_CB_16,     0x0F, CASE_CONTROL,            MASK_END_IN_ORDER },
	{ "0 F  e0h", VDP1_CMDT_CM_CB_16,     0x0F, CASE_FLIP,               0 },
	{ "0 F  e1 ", VDP1_CMDT_CM_CB_16,     0x0F, CASE_CONTROL | CASE_ECD, MASK_ALL },
	{ "1 F  e0 ", VDP1_CMDT_CM_CLUT_16,   0x0F, 0,                       0 },
	{ "1 F  e0h", VDP1_CMDT_CM_CLUT_16,   0x0F, CASE_FLIP,               0 },
	{ "1 F  e1 ", VDP1_CMDT_CM_CLUT_16,   0x0F, CASE_ECD,                0 },
	// 64 colours (mode 2)
	{ "2 3F e0 ", VDP1_CMDT_CM_CB_64,     0x3F, 0,                       0 },
	{ "2 7F e0 ", VDP1_CMDT_CM_CB_64,     0x7F, 0,                       0 },
	{ "2 BF e0 ", VDP1_CMDT_CM_CB_64,     0xBF, 0,                       0 },
	{ "2 FF e0 ", VDP1_CMDT_CM_CB_64,     0xFF, 0,                       0 },
	{ "2 FF e0h", VDP1_CMDT_CM_CB_64,     0xFF, CASE_FLIP,               0 },
	{ "2 3F e1 ", VDP1_CMDT_CM_CB_64,     0x3F, CASE_ECD,                0 },
	{ "2 7F e1 ", VDP1_CMDT_CM_CB_64,     0x7F, CASE_ECD,                0 },
	{ "2 BF e1 ", VDP1_CMDT_CM_CB_64,     0xBF, CASE_ECD,                0 },
	{ "2 FF e1 ", VDP1_CMDT_CM_CB_64,     0xFF, CASE_ECD,                0 },
	// 128 colours (mode 3)
	{ "3 3F e0 ", VDP1_CMDT_CM_CB_128,    0x3F, 0,                       0 },
	{ "3 7F e0 ", VDP1_CMDT_CM_CB_128,    0x7F, 0,                       0 },
	{ "3 BF e0 ", VDP1_CMDT_CM_CB_128,    0xBF, 0,                       0 },
	{ "3 FF e0 ", VDP1_CMDT_CM_CB_128,    0xFF, 0,                       0 },
	{ "3 FF e0h", VDP1_CMDT_CM_CB_128,    0xFF, CASE_FLIP,               0 },
	{ "3 3F e1 ", VDP1_CMDT_CM_CB_128,    0x3F, CASE_ECD,                0 },
	{ "3 7F e1 ", VDP1_CMDT_CM_CB_128,    0x7F, CASE_ECD,                0 },
	{ "3 BF e1 ", VDP1_CMDT_CM_CB_128,    0xBF, CASE_ECD,                0 },
	{ "3 FF e1 ", VDP1_CMDT_CM_CB_128,    0xFF, CASE_ECD,                0 },
	// 256 colours (mode 4), beside them
	{ "4 FF e0 ", VDP1_CMDT_CM_CB_256,    0xFF, 0,                       0 },
	{ "4 FF e0h", VDP1_CMDT_CM_CB_256,    0xFF, CASE_FLIP,               0 },
	{ "4 FF e1 ", VDP1_CMDT_CM_CB_256,    0xFF, CASE_ECD,                0 },
	{ "4 7F e0 ", VDP1_CMDT_CM_CB_256,    0x7F, 0,                       0 },
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

// ---------- Where things are ----------
// VDP1 VRAM: the command tables from 0 (PTMR's drawing starts at the top of VRAM, 3.1, p.29), each case's character
// on a 20H-byte boundary from CHAR_VRAM, the lookup table of mode 1 at LUT_VRAM (CMDSRCA and CMDCOLR in units of 8
// bytes, pp.103-104).
#define CMDT_VRAM		0x00000
#define CHAR_VRAM		0x10000
#define CHAR_STRIDE		0x20
#define LUT_VRAM		0x18000
#define LUT_COLORS		16

// The drawing: each case on its own line, every other line from CASE_Y; the background polygon covers them all,
// the empty line after the last case (the clear control), and CHECK_DOTS past every sprite's right end.
#define CASE_X			8
#define CASE_Y			8
#define CASE_LINE_STEP		2
#define CLEAR_Y			(CASE_Y + (CASE_COUNT * CASE_LINE_STEP))
#define CHECK_DOTS		8
#define READ_DOTS		(CHAR_DOTS + CHECK_DOTS)
#define CLEAR_DOTS		40
#define BG_X0			0
#define BG_Y0			0
#define BG_X1			(CLEAR_DOTS - 1)
#define BG_Y1			(CLEAR_Y + 1)

// The VDP2's sprite priority registers, PRISA-PRISD's eight (ST-058-R2, sprite priority).
#define SPRITE_REGISTERS	8

#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224

// The list: the preamble's system clip, user clip and local coordinates, the background, one sprite a case, the end.
#define CMDT_PREAMBLE		3
#define CMDT_BACKGROUND		CMDT_PREAMBLE
#define CMDT_CASES		(CMDT_BACKGROUND + 1)
#define CMDT_END		(CMDT_CASES + CASE_COUNT)
#define CMDT_COUNT		(CMDT_END + 1)

static vdp1_cmdt_t _cmdts[CMDT_COUNT];

// ---------- The timing ----------
// FRT at the CPU clock / 32: 16 bits are 2.1 M cycles, over 4 fields at 26.8 MHz, so no wrap inside a wait.
// Every wait gives up past TIMEOUT_TICKS, ~4 fields: each one waits for at most one field or one drawing.
#define TIMEOUT_TICKS		60000
// The fields after FBCR's write before the first drawing: its change of mode is taken "at the time of a field
// change" (4.2, p.38), so two give it one whole field.
#define SETTLE_FIELDS		2
// The drawings: the second one's read back is compared with the first's (the control on the method).
#define DRAWINGS		2

// ---------- The screen ----------
#define STATUS_ROW		2
#define LEGEND_ROW		3
#define CASES_ROW		6
#define CASE_COLUMNS		2
#define CASE_COLUMN_WIDTH	20
#define CONTROLS_ROW		(CASES_ROW + ((CASE_COUNT + CASE_COLUMNS - 1) / CASE_COLUMNS) + 1)

// The words read back: each case's line from its sprite's left end, and the clear control's line.
static uint16_t _read[DRAWINGS][CASE_COUNT][READ_DOTS];
static uint16_t _read_clear[DRAWINGS][CLEAR_DOTS];

static const char *_timed_out = NULL;

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The step in progress, on the status row, before the step: a hang shows where it is.
static void
_status(const char *step)
{
	dbgio_printf(ROW_COL_AT CLEAR_LINE "%s", (unsigned long)STATUS_ROW, 1UL, step);
	_screen_show();
}

// Waits for TVSTAT's VBLANK (ST-058-R2 p.22) to read the level given, at most TIMEOUT_TICKS: whether it did. The
// step that timed out is kept and shown.
static bool
_vblank_level_wait(bool in, const char *step)
{
	cpu_frt_count_set(0);

	while (vdp2_tvmd_vblank_in() != in) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			_timed_out = step;
			return false;
		}
	}

	return true;
}

// V-BLANK-OUT's edge: in the blank first, then out of it. The manual asks for FCM and FCT right after it (4.2, p.38).
static bool
_vblank_out_wait(const char *step)
{
	return _vblank_level_wait(true, step) && _vblank_level_wait(false, step);
}

static void
_char_write(uint32_t index, const struct endcode_case *c)
{
	volatile uint16_t * const ch = (volatile uint16_t *)VDP1_VRAM(CHAR_VRAM + (index * CHAR_STRIDE));
	uint8_t dots[CHAR_DOTS];

	for (uint32_t i = 0; i < CHAR_DOTS; i++) {
		dots[i] = _char_dots[i];
	}
	dots[V_FIRST] = c->value;
	dots[V_SECOND] = c->value;

	if ((c->mode == VDP1_CMDT_CM_CB_16) || (c->mode == VDP1_CMDT_CM_CLUT_16)) {
		// 4 bits a dot, the leftmost in a word's top bits (p.89)
		for (uint32_t w = 0; w < (CHAR_DOTS / 4); w++) {
			ch[w] = (uint16_t)((dots[(w * 4) + 0] << 12) | (dots[(w * 4) + 1] << 8) |
			    (dots[(w * 4) + 2] << 4) | dots[(w * 4) + 3]);
		}
	} else {
		// 8 bits a dot, the leftmost in a word's top byte (p.90)
		for (uint32_t w = 0; w < (CHAR_DOTS / 2); w++) {
			ch[w] = (uint16_t)((dots[(w * 2) + 0] << 8) | dots[(w * 2) + 1]);
		}
	}
}

// Mode 1's table: dot d gives BANK | d, as the bank modes do, so every case reads alike.
static void
_lut_write(void)
{
	volatile uint16_t * const lut = (volatile uint16_t *)VDP1_VRAM(LUT_VRAM);

	for (uint32_t i = 0; i < LUT_COLORS; i++) {
		lut[i] = (uint16_t)(BANK | i);
	}
}

static void
_list_set(void)
{
	(void)memset(_cmdts, 0x00, sizeof(_cmdts));

	const vdp1_env_coords_t coords = {
		.system_clip = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.user_clip_ul = INT16_VEC2_INITIALIZER(0, 0),
		.user_clip_lr = INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1),
		.local = INT16_VEC2_INITIALIZER(0, 0)
	};

	// Its end table is overwritten by the background
	vdp1_env_preamble_populate(_cmdts, &coords);

	vdp1_cmdt_t * const bg = &_cmdts[CMDT_BACKGROUND];
	const vdp1_cmdt_draw_mode_t bg_mode = {
		.cc_mode = VDP1_CMDT_CC_REPLACE
	};

	(void)memset(bg, 0x00, sizeof(*bg));
	vdp1_cmdt_polygon_set(bg);
	vdp1_cmdt_draw_mode_set(bg, bg_mode);
	bg->cmd_colr = BACKGROUND;
	bg->cmd_xa = BG_X0;
	bg->cmd_ya = BG_Y0;
	bg->cmd_xb = BG_X1;
	bg->cmd_yb = BG_Y0;
	bg->cmd_xc = BG_X1;
	bg->cmd_yc = BG_Y1;
	bg->cmd_xd = BG_X0;
	bg->cmd_yd = BG_Y1;

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const struct endcode_case * const c = &_cases[i];
		vdp1_cmdt_t * const s = &_cmdts[CMDT_CASES + i];
		const vdp1_cmdt_draw_mode_t mode = {
			.end_code_disable = ((c->flags & CASE_ECD) != 0),
			.trans_pixel_disable = false,
			.color_mode = (vdp1_cmdt_cm_t)c->mode,
			.cc_mode = VDP1_CMDT_CC_REPLACE
		};

		vdp1_cmdt_normal_sprite_set(s);
		vdp1_cmdt_draw_mode_set(s, mode);
		vdp1_cmdt_char_flip_set(s, ((c->flags & CASE_FLIP) != 0) ? VDP1_CMDT_CHAR_FLIP_H : VDP1_CMDT_CHAR_FLIP_NONE);
		if (c->mode == VDP1_CMDT_CM_CLUT_16) {
			vdp1_cmdt_color_mode1_set(s, VDP1_VRAM(LUT_VRAM));
		} else {
			s->cmd_colr = BANK;
		}
		vdp1_cmdt_char_base_set(s, VDP1_VRAM(CHAR_VRAM + (i * CHAR_STRIDE)));
		vdp1_cmdt_char_size_set(s, CHAR_DOTS, CHAR_ROWS);
		s->cmd_xa = CASE_X;
		s->cmd_ya = (int16_t)(CASE_Y + (i * CASE_LINE_STEP));
	}

	vdp1_cmdt_end_set(&_cmdts[CMDT_END]);

	// To VRAM a word at a time: the VDP1 is idle (PTMR 00B)
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(CMDT_VRAM);
	const uint16_t * const src = (const uint16_t *)_cmdts;

	for (uint32_t w = 0; w < (sizeof(_cmdts) / (sizeof(uint16_t))); w++) {
		vram[w] = src[w];
	}
}

static uint16_t
_fb_get(uint32_t x, uint32_t y)
{
	const volatile uint16_t * const fb = (const volatile uint16_t *)VDP1_FB(0);

	return fb[(y * FB_LINE_WORDS) + x];
}

// One drawing: PTMR 01B after V-BLANK-OUT, CEF waited for, the lines read back. False if a wait timed out.
static bool
_draw_and_read(uint32_t d)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	if (!_vblank_out_wait((d == 0) ? "draw 1: vblank-out" : "draw 2: vblank-out")) {
		return false;
	}

	vdp1_ioregs->ptmr = PTMR_PLOT;

	cpu_frt_count_set(0);
	while ((vdp1_ioregs->edsr & EDSR_CEF) == 0) {
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			vdp1_ioregs->ptmr = PTMR_IDLE;
			_timed_out = (d == 0) ? "draw 1: CEF" : "draw 2: CEF";
			return false;
		}
	}

	vdp1_ioregs->ptmr = PTMR_IDLE;

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const uint32_t y = CASE_Y + (i * CASE_LINE_STEP);

		for (uint32_t x = 0; x < READ_DOTS; x++) {
			_read[d][i][x] = _fb_get(CASE_X + x, y);
		}
	}

	for (uint32_t x = 0; x < CLEAR_DOTS; x++) {
		_read_clear[d][x] = _fb_get(x, CLEAR_Y);
	}

	return true;
}

static uint8_t
_dot_mask(uint8_t mode)
{
	switch (mode) {
	case VDP1_CMDT_CM_CB_64:
		return DOT_MASK_64;
	case VDP1_CMDT_CM_CB_128:
		return DOT_MASK_128;
	case VDP1_CMDT_CM_CB_256:
		return DOT_MASK_256;
	default:
		return DOT_MASK_4BIT;
	}
}

// A case's word for the character's dot k: its screen column is k, or 15 - k when inverted
static uint16_t
_case_word(uint32_t d, uint32_t i, uint32_t k)
{
	const uint32_t x = ((_cases[i].flags & CASE_FLIP) != 0) ? ((CHAR_DOTS - 1) - k) : k;

	return _read[d][i][x];
}

// The drawn dots in the character's order (dot 0 at bit 15), and whether a drawn dot other than V read a word other
// than BANK | its dot, or the dots past the sprite weren't the background
static uint16_t
_case_mask(uint32_t i, bool *odd)
{
	uint16_t mask = 0;

	*odd = false;

	for (uint32_t k = 0; k < CHAR_DOTS; k++) {
		const uint16_t word = _case_word(0, i, k);

		if (word == BACKGROUND) {
			continue;
		}

		mask |= (uint16_t)(0x8000 >> k);

		if ((k != V_FIRST) && (k != V_SECOND) && (word != (BANK | (_char_dots[k] & _dot_mask(_cases[i].mode))))) {
			*odd = true;
		}
	}

	for (uint32_t x = CHAR_DOTS; x < READ_DOTS; x++) {
		if (_read[0][i][x] != BACKGROUND) {
			*odd = true;
		}
	}

	return mask;
}

static void
_page(void)
{
	bool controls_ok = true;

	dbgio_printf(ROW_COL_AT "mask: char dot 0 = bit 15", (unsigned long)LEGEND_ROW, 1UL);
	dbgio_printf(ROW_COL_AT "D800 2nd V ends  FFFF V colour", (unsigned long)(LEGEND_ROW + 1), 1UL);
	dbgio_printf(ROW_COL_AT "1BFF ends from right  ! odd word", (unsigned long)(LEGEND_ROW + 2), 1UL);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		bool odd;
		const uint16_t mask = _case_mask(i, &odd);
		const uint16_t v_word = _case_word(0, i, V_FIRST);
		const unsigned long row = CASES_ROW + (i / CASE_COLUMNS);
		const unsigned long col = 1 + ((i % CASE_COLUMNS) * CASE_COLUMN_WIDTH);

		if (v_word == BACKGROUND) {
			dbgio_printf(ROW_COL_AT "%s %04X --%s", row, col, _cases[i].name, mask, odd ? "!" : " ");
		} else {
			dbgio_printf(ROW_COL_AT "%s %04X %02X%s", row, col, _cases[i].name, mask, v_word & 0xFF,
			    odd ? "!" : " ");
		}

		if ((_cases[i].flags & CASE_CONTROL) != 0) {
			const bool ok = (mask == _cases[i].expected) && !odd;

			controls_ok = controls_ok && ok;
			dbgio_printf(ROW_COL_AT "control %s: %04X %s", (unsigned long)(CONTROLS_ROW + (i == 0 ? 0 : 1)),
			    1UL, _cases[i].name, mask, ok ? "ok" : "FAIL");
		}
	}

	bool clear_ok = true;

	for (uint32_t x = 0; x < CLEAR_DOTS; x++) {
		if (_read_clear[0][x] != BACKGROUND) {
			clear_ok = false;
		}
	}

	bool same = true;

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		for (uint32_t x = 0; x < READ_DOTS; x++) {
			if (_read[0][i][x] != _read[1][i][x]) {
				same = false;
			}
		}
	}
	for (uint32_t x = 0; x < CLEAR_DOTS; x++) {
		if (_read_clear[0][x] != _read_clear[1][x]) {
			same = false;
		}
	}

	controls_ok = controls_ok && clear_ok && same;

	dbgio_printf(ROW_COL_AT "control background %04X: %s", (unsigned long)(CONTROLS_ROW + 2), 1UL,
	    BACKGROUND, clear_ok ? "ok" : "FAIL");
	dbgio_printf(ROW_COL_AT "control 2nd drawing same: %s", (unsigned long)(CONTROLS_ROW + 3), 1UL,
	    same ? "ok" : "FAIL");
	dbgio_printf(ROW_COL_AT CLEAR_LINE "complete! controls %s", (unsigned long)STATUS_ROW, 1UL,
	    controls_ok ? "ok" : "FAIL");
}

void
main(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);

	// The sprite layer hidden: every sprite register at priority 0, which the VDP2 takes as transparent (ST-058-R2
	// p.224, as decisions.md's sprite window reads it), so the text stands on the black back screen.
	for (vdp2_sprite_register_t r = 0; r < SPRITE_REGISTERS; r++) {
		vdp2_sprite_priority_set(r, 0);
	}

	dbgio_printf(CLEAR AT(1, 1) VERSION);

	_status("vdp1 idle");
	vdp1_ioregs->ptmr = PTMR_IDLE;

	_status("vdp1 manual mode");
	if (_vblank_out_wait("manual mode: vblank-out")) {
		vdp1_ioregs->tvmr = TVMR_16BPP;
		vdp1_ioregs->fbcr = FBCR_MANUAL_ERASE;

		for (uint32_t f = 0; (f < SETTLE_FIELDS) && (_timed_out == NULL); f++) {
			(void)_vblank_out_wait("manual mode: settle");
		}
	}

	if (_timed_out == NULL) {
		_status("list");
		_lut_write();
		for (uint32_t i = 0; i < CASE_COUNT; i++) {
			_char_write(i, &_cases[i]);
		}
		_list_set();

		for (uint32_t d = 0; d < DRAWINGS; d++) {
			_status((d == 0) ? "draw 1" : "draw 2");
			if (!_draw_and_read(d)) {
				break;
			}
		}
	}

	if (_timed_out != NULL) {
		dbgio_printf(ROW_COL_AT CLEAR_LINE "timed out: %s", (unsigned long)STATUS_ROW, 1UL, _timed_out);
	} else {
		_page();
	}
	_screen_show();

	for (;;) {
		(void)_vblank_out_wait("idle");
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
