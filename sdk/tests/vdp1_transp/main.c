/**
 *    Name:         main.c
 *    Description:  The console probe of #282: what the VDP1 writes for a non-textured part whose CMDCOLR the
 *                  native once took as transparent, for an MSB-on polygon of colour 0000H, and for the words of an
 *                  RGB sprite without the MSB. The frame buffers are held in manual mode (no change), the CPU
 *                  fills every case's dots with a colour bank word, the VDP1 draws one list, and the CPU reads the
 *                  dots back: a word still the fill was not drawn. The controls are the cases the manual answers
 *                  (a colour with its low bits set, the MSB-on rule of p. 97, RGB 0000H, a case nothing draws).
 *                  It draws and prints; it checks nothing: the console is the reference.
 *                  A second RGB sprite (cheviman/saturn-chevoz#177) has the words with bit 13 and not bit 14, and
 *                  their neighbours: 2000H, 3000H, 3FFFH against 4000H, 5FFFH, 6000H, and 0FFFH, 1FFFH below.
 *    Version:      0.2.0
 *    Created:      04-12-2026
 *    Modified:     26-12-2026 (0.2.0: the second sprite, #177), 04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <string.h>

#define VERSION			"vdp1_transp 0.2.0 (#282, #177)"

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
// The pages are redrawn this often, so a frozen counter says the program stopped.
#define REDRAW_FIELDS		60

// ---------- The VDP1 (ST-013-R3) ----------
// TVMR 0: 16 bits a dot, no rotation, no HDTV, VBE 0 (4.1, p. 36).
#define TVMR_16BPP		0x0000
// FBCR FCM 1, FCT 0, "Manual mode (erase)" (4.2, p. 38): the frame buffers are never changed, so the one drawn
// stays the one the CPU reaches (only the portion currently being drawn is accessible, p. 38). Its erase is the
// displayed buffer's ("the display frame buffer is cleared", p. 39), not the drawn one's.
#define FBCR_MANUAL_ERASE	0x0002
// FBCR's FCM and FCT take effect on a field change (p. 38): two fields after the write, the manual
// mode is in force whichever field the write fell in.
#define SETTLE_FIELDS		2
// PTMR (4.3, p. 45): 00B idle, 01B starts the drawing on the write.
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
// EDSR's CEF, bit 1: the draw end command has been fetched (4.6, p. 52).
#define EDSR_CEF		0x0002
//? How soon after the PTMR write CEF drops the last list's 1 is not in the manual (vdp1_timing's //?), so a CEF
//? seen at once may be the BIOS's list: the read back waits these fields after CEF too, far more than one list
//? of eleven 16-dot parts takes, and the screen shows the first EDSR read.
#define DRAW_SETTLE_FIELDS	2
// The erase/write area (EWLR, EWRR, p. 46): X1 in bits 14-9 and X3 in bits 15-9, in 8-dot units at 16 bits a dot,
// Y in bits 8-0. Put at dots 384-391, lines 250-251, away from every case, so even an erase of the drawn buffer
// leaves the cases alone; its fill EWDR is a word no case writes, so an erase where it isn't expected shows.
#define ERASE_X1_UNITS		48
#define ERASE_Y1		250
#define ERASE_X3_UNITS		49
#define ERASE_Y3		251
#define EWLR_VALUE		((ERASE_X1_UNITS << 9) | ERASE_Y1)
#define EWRR_VALUE		((ERASE_X3_UNITS << 9) | ERASE_Y3)
#define EWDR_VALUE		0x0456
// The frame buffer at 16 bits a dot is 512 x 256 dots (Table 4.1, p. 37): a line is 512 words.
#define FB_LINE_WORDS		512

// The CPU's interrupt mask: nothing comes in from the frame buffer freeze to the read back, so no handler of the
// SDK's (its V-Blank ones write FBCR and PTMR) touches the VDP1 meanwhile.
#define MASK_ALL		15

// The draw's timeout on the master's FRT at clock / 8: 0x40000 ticks, about 0.37 s at 28.6 MHz, far more than
// one list of eleven 16-dot parts takes.
#define DRAW_TIMEOUT_TICKS	0x40000UL

// ---------- The cases ----------
// The word the CPU writes under every case before the draw: a colour bank word (MSB 0) no case draws.
#define FILL_WORD		0x0123

// Every case is 8 x 2 dots at column CASE_X, on its own lines CASE_STEP apart from CASE_Y.
#define CASE_X			16
#define CASE_Y			8
#define CASE_STEP		4
#define CASE_W			8
#define CASE_H			2

// The RGB sprite's character: 8 x 2 dots at 16 bits (mode 5), both lines the same words, at VDP1 VRAM 40000H
// (past the command tables, on a 20H boundary, ST-013-R3 3.3).
#define CHAR_OFFSET		0x40000

// The polygons' and sprites' CMDCOLR and words.
#define RGB_BLACK		0x8000
#define RGB_BLUE		0xFC00
#define RGB_RED			0x801F
#define WORD_ZERO		0x0000
// The frame buffer word's MSB, which MSB on sets (CMDPMOD bit 15, p. 79 and p. 97).
#define FB_MSB			0x8000
// The VDP2's eight sprite priority registers (PRISA-PRISD, ST-058-R2).
#define SPRITE_REGISTERS	8

enum {
	KIND_POLYGON,
	KIND_SPRITE,
	KIND_SPRITE_BIT13,
	KIND_NONE
};

typedef struct case_desc {
	uint8_t kind;
	uint8_t spd;
	uint8_t msb;
	uint8_t control;
	uint16_t colr;
	// The control's answer from the manual; 0 for the cases it doesn't answer.
	uint16_t expect;
} case_desc_t;

// Polygons in colour mode 000 (p. 89 asks it of non-textured parts), the MSB-on polygons over the fill, the RGB
// sprite with SPD 0 and 1, and a case nothing draws.
static const case_desc_t _cases[] = {
	{ KIND_POLYGON, 0, 0, 0, RGB_BLACK, 0 },
	{ KIND_POLYGON, 1, 0, 0, RGB_BLACK, 0 },
	{ KIND_POLYGON, 0, 0, 0, RGB_BLUE, 0 },
	{ KIND_POLYGON, 1, 0, 0, RGB_BLUE, 0 },
	{ KIND_POLYGON, 0, 0, 0, WORD_ZERO, 0 },
	{ KIND_POLYGON, 1, 0, 0, WORD_ZERO, 0 },
	// Low bits set: drawn under every reading, "the color data is written as is" for a polygon.
	{ KIND_POLYGON, 0, 0, 1, RGB_RED, RGB_RED },
	{ KIND_POLYGON, 0, 1, 0, WORD_ZERO, 0 },
	{ KIND_POLYGON, 1, 1, 0, WORD_ZERO, 0 },
	// MSB on with a colour the native never took as transparent: the fill with its MSB set, where
	// the non-textured colour does not appear in the rendered output (p. 97).
	{ KIND_POLYGON, 0, 1, 1, RGB_RED, (uint16_t)(FILL_WORD | FB_MSB) },
	{ KIND_SPRITE, 0, 0, 0, 0, 0 },
	{ KIND_SPRITE, 1, 0, 0, 0, 0 },
	{ KIND_SPRITE_BIT13, 0, 0, 0, 0, 0 },
	{ KIND_SPRITE_BIT13, 1, 0, 0, 0, 0 },
	// Nothing draws here: the read back sees the fill.
	{ KIND_NONE, 0, 0, 1, 0, FILL_WORD }
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

// The RGB sprite's words: 0000H, the manual's transparent code, is its control (left with SPD 0, written with SPD
// 1); 8000H, FC00H and 801FH have the MSB and are drawn whatever the answer; 0001H, 1234H, 7FFEH and 4210H are
// the question. 7FFFH, mode 5's end code, is left out (#283's).
static const uint16_t _rgb_words[CASE_W] = {
	WORD_ZERO, 0x0001, 0x1234, 0x7FFE, 0x4210, RGB_BLACK, RGB_BLUE, RGB_RED
};

// The list: system clip, local coordinates, one command a drawn case, the draw end.
// The second sprite's words (cheviman/saturn-chevoz#177): is a word with bit 13 and not bit 14 transparent with
// SPD 0? 0FFFH and 1FFFH are below bit 13 and 4000H and over have bit 14: the neighbours on both sides.
static const uint16_t _bit13_words[CASE_W] = {
	0x0FFF, 0x1FFF, 0x2000, 0x3000, 0x3FFF, 0x4000, 0x5FFF, 0x6000
};

// The second character, on the next 20H boundary after the first's 32 bytes.
#define CHAR2_OFFSET		(CHAR_OFFSET + 0x40)

#define PREAMBLE_TABLES		2
#define MAX_TABLES		(PREAMBLE_TABLES + CASE_COUNT + 1)
#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223

static vdp1_cmdt_t _cmdts[MAX_TABLES];
static uint16_t _read[CASE_COUNT][CASE_H][CASE_W];
static uint32_t _draw_ticks;
static uint16_t _last_edsr;
static uint16_t _first_edsr;
static uint32_t _edsr_reads;
static bool _timed_out;

// ---------- The draw ----------

static int16_t
_case_y(uint32_t k)
{
	return (int16_t)(CASE_Y + (k * CASE_STEP));
}

static volatile uint16_t *
_fb_dot(int32_t x, int32_t y)
{
	return (volatile uint16_t *)VDP1_FB(((uint32_t)y * FB_LINE_WORDS + (uint32_t)x) * 2);
}

static vdp1_cmdt_draw_mode_t
_draw_mode(const case_desc_t *c, vdp1_cmdt_cm_t color_mode)
{
	vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0 };

	draw_mode.msb_enable = c->msb;
	draw_mode.end_code_disable = 1;
	draw_mode.trans_pixel_disable = c->spd;
	draw_mode.color_mode = color_mode;
	draw_mode.cc_mode = VDP1_CMDT_CC_REPLACE;

	return draw_mode;
}

static void
_polygon_make(vdp1_cmdt_t *cmdt, const case_desc_t *c, int16_t y)
{
	const int16_t right = (int16_t)(CASE_X + CASE_W - 1);
	const int16_t bottom = (int16_t)(y + CASE_H - 1);
	const int16_vec2_t points[] = {
		INT16_VEC2_INITIALIZER(CASE_X, y),
		INT16_VEC2_INITIALIZER(right, y),
		INT16_VEC2_INITIALIZER(right, bottom),
		INT16_VEC2_INITIALIZER(CASE_X, bottom)
	};

	vdp1_cmdt_polygon_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, _draw_mode(c, VDP1_CMDT_CM_CB_16));
	cmdt->cmd_colr = c->colr;
	vdp1_cmdt_vtx_set(cmdt, points);
}

static void
_sprite_make(vdp1_cmdt_t *cmdt, const case_desc_t *c, int16_t y)
{
	vdp1_cmdt_normal_sprite_set(cmdt);
	vdp1_cmdt_draw_mode_set(cmdt, _draw_mode(c, VDP1_CMDT_CM_RGB_32768));
	cmdt->cmd_colr = 0;
	vdp1_cmdt_char_base_set(cmdt,
	    VDP1_VRAM((c->kind == KIND_SPRITE_BIT13) ? CHAR2_OFFSET : CHAR_OFFSET));
	vdp1_cmdt_char_size_set(cmdt, CASE_W, CASE_H);
	cmdt->cmd_xa = CASE_X;
	cmdt->cmd_ya = y;
}

static uint32_t
_list_make(void)
{
	uint32_t n = 0;

	(void)memset(_cmdts, 0, sizeof(_cmdts));

	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);

	vdp1_cmdt_system_clip_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_cmdts[n], clip);
	n++;
	vdp1_cmdt_local_coord_set(&_cmdts[n]);
	vdp1_cmdt_vtx_local_coord_set(&_cmdts[n], local);
	n++;

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const case_desc_t * const c = &_cases[k];

		if (c->kind == KIND_POLYGON) {
			_polygon_make(&_cmdts[n++], c, _case_y(k));
		} else if ((c->kind == KIND_SPRITE) || (c->kind == KIND_SPRITE_BIT13)) {
			_sprite_make(&_cmdts[n++], c, _case_y(k));
		}
	}

	vdp1_cmdt_end_set(&_cmdts[n]);
	n++;

	return n;
}

// The list and the character into VDP1 VRAM a word at a time.
static void
_vram_write(uint32_t tables)
{
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const src = (const uint16_t *)_cmdts;

	for (uint32_t i = 0; i < (tables * sizeof(vdp1_cmdt_t)) / 2; i++) {
		vram[i] = src[i];
	}

	volatile uint16_t * const chr = (volatile uint16_t *)VDP1_VRAM(CHAR_OFFSET);

	for (uint32_t line = 0; line < CASE_H; line++) {
		for (uint32_t x = 0; x < CASE_W; x++) {
			chr[(line * CASE_W) + x] = _rgb_words[x];
			chr[((CHAR2_OFFSET - CHAR_OFFSET) / 2) + (line * CASE_W) + x] = _bit13_words[x];
		}
	}
}

static void
_fields_wait(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}
}

static void
_cases_fill(void)
{
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		for (int32_t line = 0; line < CASE_H; line++) {
			for (int32_t x = 0; x < CASE_W; x++) {
				*_fb_dot(CASE_X + x, _case_y(k) + line) = FILL_WORD;
			}
		}
	}
}

static void
_cases_read(void)
{
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		for (int32_t line = 0; line < CASE_H; line++) {
			for (int32_t x = 0; x < CASE_W; x++) {
				_read[k][line][x] = *_fb_dot(CASE_X + x, _case_y(k) + line);
			}
		}
	}
}

// The draw: FRC from 0, the PTMR write, EDSR read until CEF or the timeout.
static void
_draw(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	uint32_t high = 0;
	uint16_t before = 0;

	_timed_out = true;
	_edsr_reads = 0;
	cpu_frt_count_set(0);
	vdp1_ioregs->ptmr = PTMR_PLOT;

	for (;;) {
		const uint16_t frc = cpu_frt_count_get();

		if (frc < before) {
			high += 0x10000;
		}
		before = frc;
		_draw_ticks = high | frc;
		_last_edsr = vdp1_ioregs->edsr;
		if (_edsr_reads == 0) {
			_first_edsr = _last_edsr;
		}
		_edsr_reads++;

		if ((_last_edsr & EDSR_CEF) == EDSR_CEF) {
			_timed_out = false;
			break;
		}
		if (_draw_ticks >= DRAW_TIMEOUT_TICKS) {
			break;
		}
	}

	vdp1_ioregs->ptmr = PTMR_IDLE;
}

static void
_measure(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	_vram_write(_list_make());

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);

	// FBCR right after a V-Blank-OUT, as the manual asks (p. 38), then the fields it needs to take.
	_fields_wait(1);
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->ewdr = EWDR_VALUE;
	vdp1_ioregs->ewlr = EWLR_VALUE;
	vdp1_ioregs->ewrr = EWRR_VALUE;
	vdp1_ioregs->fbcr = FBCR_MANUAL_ERASE;
	_fields_wait(SETTLE_FIELDS);

	_cases_fill();
	_draw();
	_fields_wait(DRAW_SETTLE_FIELDS);
	_cases_read();

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

// ---------- The page ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// A case's mark: '=' all its dots read the same, '*' they don't (a partial draw).
static char
_uniform(uint32_t k)
{
	for (uint32_t line = 0; line < CASE_H; line++) {
		for (uint32_t x = 0; x < CASE_W; x++) {
			if (_read[k][line][x] != _read[k][0][0]) {
				return '*';
			}
		}
	}

	return '=';
}

// For the sprites: '=' both lines read the same, '*' they don't.
static char
_lines_same(uint32_t k)
{
	for (uint32_t x = 0; x < CASE_W; x++) {
		if (_read[k][1][x] != _read[k][0][x]) {
			return '*';
		}
	}

	return '=';
}

static void
_page(uint32_t frame)
{
	uint32_t row = 3;

	dbgio_printf(CLEAR AT(1, 1) VERSION);

	dbgio_printf(ROW_AT "polygon cm0: colr spd msb -> fb", (unsigned long)row++);

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const case_desc_t * const c = &_cases[k];

		if ((c->kind == KIND_SPRITE) || (c->kind == KIND_SPRITE_BIT13)) {
			continue;
		}

		if (c->kind == KIND_NONE) {
			dbgio_printf(ROW_AT " no draw      -> %04x%c", (unsigned long)row++,
			    (unsigned int)_read[k][0][0], _uniform(k));
		} else {
			dbgio_printf(ROW_AT " %04x %u %u -> %04x%c", (unsigned long)row++,
			    (unsigned int)c->colr, (unsigned int)c->spd, (unsigned int)c->msb,
			    (unsigned int)_read[k][0][0], _uniform(k));
		}

		if (c->control) {
			dbgio_printf(" ctl %04x", (unsigned int)c->expect);
		}
	}

	dbgio_printf(ROW_AT "RGB sprite (mode 5) words:", (unsigned long)row++);
	dbgio_printf(ROW_AT, (unsigned long)row++);
	for (uint32_t x = 0; x < CASE_W; x++) {
		dbgio_printf("%04x ", (unsigned int)_rgb_words[x]);
	}

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		const case_desc_t * const c = &_cases[k];

		if (c->kind != KIND_SPRITE) {
			continue;
		}

		dbgio_printf(ROW_AT "spd %u -> fb (lines %c)", (unsigned long)row++, (unsigned int)c->spd,
		    _lines_same(k));
		dbgio_printf(ROW_AT, (unsigned long)row++);
		for (uint32_t x = 0; x < CASE_W; x++) {
			dbgio_printf("%04x ", (unsigned int)_read[k][0][x]);
		}
	}

	dbgio_printf(ROW_AT "bit 13 words (#177):", (unsigned long)row++);
	dbgio_printf(ROW_AT, (unsigned long)row++);
	for (uint32_t x = 0; x < CASE_W; x++) {
		dbgio_printf("%04x ", (unsigned int)_bit13_words[x]);
	}

	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		if (_cases[k].kind != KIND_SPRITE_BIT13) {
			continue;
		}

		dbgio_printf(ROW_AT "spd %u (lines %c)", (unsigned long)row++, (unsigned int)_cases[k].spd,
		    _lines_same(k));
		dbgio_printf(ROW_AT, (unsigned long)row++);
		for (uint32_t x = 0; x < CASE_W; x++) {
			dbgio_printf("%04x ", (unsigned int)_read[k][0][x]);
		}
	}

	dbgio_printf(ROW_AT "ctl: 0000 spd0 %04x, spd1 0000", (unsigned long)row++, FILL_WORD);

	// The draw's status on the second line: the 28 lines have no room for it below (#177's rows).
	if (_timed_out) {
		dbgio_printf(AT(2, 1) "TIMEOUT: draw (CEF) EDSR %04x      ", (unsigned int)_last_edsr);
	} else {
		dbgio_printf(AT(2, 1) "fill %04x CEF %lutk EDSR1 %04x f%lu", FILL_WORD, (unsigned long)_draw_ticks,
		    (unsigned int)_first_edsr, (unsigned long)frame);
	}
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	// The sprite layer is not shown: in manual mode its displayed buffer is never drawn, and the text is on black.
	for (vdp2_sprite_register_t r = 0; r < SPRITE_REGISTERS; r++) {
		vdp2_sprite_priority_set(r, 0);
	}

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "step: draw and read back...");
	_screen_show();

	_measure();

	for (uint32_t frame = 0; ; frame++) {
		_page(frame);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(REDRAW_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
