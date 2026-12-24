/**
 *    Name:         srca_align.c
 *    Description:  Which characters does the VDP1 draw wrong off a 32-byte boundary? (#965) A character of 32 x 4 dots
 *                  at +0, +8, +16 and +24 bytes past a multiple of 32, in 4 bits a dot through a colour bank and
 *                  through a lookup table, in 8 and in 16 bits, as a normal sprite and as a scaled one twice as wide.
 *                  Every 8 bytes of VDP1 VRAM say which they are, so each drawn dot, read back from the frame buffer,
 *                  says where it was read from: a row of the screen says ok or bad, and a bad one's first line shows
 *                  how many units of 8 bytes away each of its units came from. +0 is the control.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

#define SCREEN_LAST_X		319
#define SCREEN_LAST_Y		223
#define WIDTH			32
#define HEIGHT			4
#define SCALE			2
#define SPRITE_X		32
#define SPRITE_Y		32
#define UNIT_BYTES		8
#define UNIT_WORDS		(UNIT_BYTES / 2)
// The characters' memory: its units before and after the biggest one (32 x 4 dots of 16 bits) are numbered too.
#define UNITS			64
#define FIRST_UNIT		8
#define CHAR_VRAM		0x10000
// A lookup table's address is a multiple of 20H, its colours 8000H and its own number.
#define LUT_VRAM		0x18000
#define LUT_COLORS		16
#define LUT_RGB			0x8000
#define OFFSETS			4
#define DETAILS_MAX		14
#define UNITS_A_LINE_MAX	8
#define ALL_MASKED		15
#define FB_UNDRAWN		0x7777
#define FB_LINE_DOTS		512

// VDP1 User's Manual ST-013-R3, as list_clear.c's: 16 bits a dot, buffers changed by hand, start on the write.
#define TVMR_16BPP		0x0000
#define FBCR_MANUAL		0x0002
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
#define EDSR_CEF		0x0002
#define SETTLE_FIELDS		2
#define TIMEOUT_TICKS		48000
// CMDPMOD: ECD and SPD, every dot drawn, and the colour mode in bits 5 to 3 (6.3, p. 79).
#define PMOD_EVERY_DOT		0x00C0
#define PMOD_MODE_SHIFT		3

typedef struct dot_mode {
	const char *name;
	uint8_t bits;
	uint8_t color_mode;	// CMDPMOD's
	uint16_t color;		// CMDCOLR
	uint16_t base;		// what the frame buffer holds over the dot's own code
} dot_mode_t;

static const dot_mode_t _modes[] = {
	{ "4bank", 4,  0, 0,             0       },
	{ "4lut",  4,  1, LUT_VRAM >> 3, LUT_RGB },
	{ "8bank", 8,  4, 0,             0       },
	{ "16rgb", 16, 5, 0,             0       }
};

#define MODE_COUNT		(sizeof(_modes) / sizeof(_modes[0]))
// A unit's 16 codes in 4 bits a dot are the dot plus 5 units' steps: 5 has no factor in common with 16, so the first
// code tells the unit apart from the 15 on either side.
#define NIBBLE_STEP		5

#define TABLE_WORDS		(sizeof(vdp1_cmdt_t) / sizeof(uint16_t))

static vdp1_cmdt_t _tables[4];
static char _details[DETAILS_MAX][PROBE_LINE_BYTES];
static uint32_t _detail_count;

// The code of dot `dot` of unit `unit`.
static uint16_t
_code(const dot_mode_t *mode, uint32_t unit, uint32_t dot)
{
	switch (mode->bits) {
	case 4:
		return (dot + (unit * NIBBLE_STEP)) & 0xF;
	case 8:
		return ((unit * 8) + dot) & 0xFF;
	default:
		return LUT_RGB | ((unit * 4) + dot);
	}
}

static void
_character_write(const dot_mode_t *mode)
{
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(CHAR_VRAM);
	const uint32_t dots = 16 / mode->bits;

	for (uint32_t unit = 0; unit < UNITS; unit++) {
#if CONTROL
		// The control: two neighbours change places, so what is drawn is not what is expected at any offset
		const uint32_t written = unit ^ 1;
#else
		const uint32_t written = unit;
#endif

		for (uint32_t w = 0; w < UNIT_WORDS; w++) {
			uint32_t word = 0;

			for (uint32_t d = 0; d < dots; d++) {
				word = (word << (mode->bits & 15)) | _code(mode, written, (w * dots) + d);
			}
			vram[(unit * UNIT_WORDS) + w] = word;
		}
	}
}

static bool
_sprite_draw(const dot_mode_t *mode, uint32_t offset, bool scaled)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile uint16_t * const buffer = (volatile uint16_t *)VDP1_FB(0);
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_LAST_X, SCREEN_LAST_Y);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);
	const vdp1_cmdt_draw_mode_t draw_mode = { .raw = PMOD_EVERY_DOT | (mode->color_mode << PMOD_MODE_SHIFT) };
	vdp1_cmdt_t * const sprite = &_tables[2];

	for (uint32_t y = 0; y < (HEIGHT * SCALE); y++) {
		for (uint32_t x = 0; x < (WIDTH * SCALE); x++) {
			buffer[((SPRITE_Y + y) * FB_LINE_DOTS) + SPRITE_X + x] = FB_UNDRAWN;
		}
	}
	memset(_tables, 0, sizeof(_tables));
	vdp1_cmdt_system_clip_coord_set(&_tables[0]);
	vdp1_cmdt_vtx_system_clip_coord_set(&_tables[0], clip);
	vdp1_cmdt_local_coord_set(&_tables[1]);
	vdp1_cmdt_vtx_local_coord_set(&_tables[1], local);
	if (scaled) {
		vdp1_cmdt_scaled_sprite_set(sprite);
		sprite->cmd_xc = SPRITE_X + (WIDTH * SCALE) - 1;
		sprite->cmd_yc = SPRITE_Y + (HEIGHT * SCALE) - 1;
	} else {
		vdp1_cmdt_normal_sprite_set(sprite);
	}
	vdp1_cmdt_draw_mode_set(sprite, draw_mode);
	sprite->cmd_colr = mode->color;
	sprite->cmd_srca = (CHAR_VRAM + ((FIRST_UNIT + offset) * UNIT_BYTES)) >> 3;
	vdp1_cmdt_char_size_set(sprite, WIDTH, HEIGHT);
	sprite->cmd_xa = SPRITE_X;
	sprite->cmd_ya = SPRITE_Y;
	vdp1_cmdt_end_set(&_tables[3]);

	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const words = (const uint16_t *)_tables;

	for (uint32_t i = 0; i < (sizeof(_tables) / sizeof(_tables[0])) * TABLE_WORDS; i++) {
		vram[i] = words[i];
	}

	uint16_t now;

	cpu_frt_count_set(0);
	vdp1->ptmr = PTMR_PLOT;
	do {
		now = cpu_frt_count_get();
	} while (((vdp1->edsr & EDSR_CEF) == 0) && (now < TIMEOUT_TICKS));
	vdp1->ptmr = PTMR_IDLE;

	return now < TIMEOUT_TICKS;
}

// The dot drawn for the character's (x, y): a scaled sprite's first of its SCALE.
static uint16_t
_drawn(uint32_t x, uint32_t y, bool scaled)
{
	const volatile uint16_t * const buffer = (const volatile uint16_t *)VDP1_FB(0);
	const uint32_t scale = scaled ? SCALE : 1;

	return buffer[((SPRITE_Y + (y * scale)) * FB_LINE_DOTS) + SPRITE_X + (x * scale)];
}

// How many units away from its place a drawn unit was read, by its first dot: '?' when no unit has that code there.
static void
_unit_describe(char *text, size_t size, const dot_mode_t *mode, uint32_t unit, uint16_t drawn)
{
	for (int32_t away = 0; away < (int32_t)FIRST_UNIT; away++) {
		for (int32_t sign = -1; sign <= 1; sign += 2) {
			const int32_t from = (int32_t)unit + (away * sign);

			if ((from >= 0) && (from < UNITS) && (drawn == (mode->base | _code(mode, from, 0)))) {
				(void)snprintf(text, size, (away == 0) ? " 0" : "%+ld", away * sign);
				return;
			}
		}
	}
	(void)snprintf(text, size, " ?");
}

static uint32_t
_case_probe(const dot_mode_t *mode, uint32_t offset, bool scaled)
{
	const uint32_t unit_dots = (UNIT_BYTES * 8) / mode->bits;
	const uint32_t line_units = WIDTH / unit_dots;
	uint32_t bad = 0;

	if (!_sprite_draw(mode, offset, scaled)) {
		return WIDTH * HEIGHT;
	}
	for (uint32_t y = 0; y < HEIGHT; y++) {
		for (uint32_t x = 0; x < WIDTH; x++) {
			const uint32_t unit = FIRST_UNIT + offset + (y * line_units) + (x / unit_dots);

			bad += (_drawn(x, y, scaled) != (mode->base | _code(mode, unit, x % unit_dots))) ? 1 : 0;
		}
	}
	if ((bad != 0) && (_detail_count < DETAILS_MAX)) {
		char * const line = _details[_detail_count++];
		size_t length = (size_t)snprintf(line, PROBE_LINE_BYTES, "%s %s +%-2lu:", mode->name, scaled ? "scl" : "nrm",
		    offset * UNIT_BYTES);

		for (uint32_t u = 0; (u < line_units) && (u < UNITS_A_LINE_MAX); u++) {
			_unit_describe(&line[length], PROBE_LINE_BYTES - length, mode, FIRST_UNIT + offset + u,
			    _drawn(u * unit_dots, 0, scaled));
			length += strlen(&line[length]);
		}
	}

	return bad;
}

int
main(void)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile uint16_t * const lut = (volatile uint16_t *)VDP1_VRAM(LUT_VRAM);

	probe_begin("srca_align 0.1.0 (#965)");
	probe_line("bad dots of %u, by bytes past 32", WIDTH * HEIGHT);
	probe_line("            +0  +8 +16 +24");
	cpu_frt_init(PROBE_FRT_DIV);
	for (uint32_t i = 0; i < LUT_COLORS; i++) {
		lut[i] = LUT_RGB | i;
	}
	vdp1->ptmr = PTMR_IDLE;
	vdp1->tvmr = TVMR_16BPP;
	vdp1->fbcr = FBCR_MANUAL;
	for (uint32_t i = 0; i < SETTLE_FIELDS; i++) {
		vdp2_tvmd_vblank_in_wait();
		vdp2_tvmd_vblank_out_wait();
	}

	bool ok = true;

	for (uint32_t m = 0; m < MODE_COUNT; m++) {
		_character_write(&_modes[m]);
		for (uint32_t scaled = 0; scaled < 2; scaled++) {
			uint32_t bad[OFFSETS];
			const uint8_t mask = cpu_intc_mask_get();

			cpu_intc_mask_set(ALL_MASKED);
			for (uint32_t offset = 0; offset < OFFSETS; offset++) {
				bad[offset] = _case_probe(&_modes[m], offset, scaled != 0);
			}
			cpu_intc_mask_set(mask);
			ok = ok && (bad[0] == 0);
			probe_line("%-5s %s  %3lu %3lu %3lu %3lu", _modes[m].name, (scaled != 0) ? "scl" : "nrm", bad[0], bad[1],
			    bad[2], bad[3]);
		}
	}
	if (_detail_count != 0) {
		probe_line("a bad one's units: read how many away");
	}
	for (uint32_t i = 0; i < _detail_count; i++) {
		probe_line("%s", _details[i]);
	}
	probe_end(ok);
}

void
user_init(void)
{
	probe_video_init();
}
