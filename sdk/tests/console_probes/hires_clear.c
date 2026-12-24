/**
 *    Name:         hires_clear.c
 *    Description:  Does a draw that clears the frame buffer work in 704 x 480? (#589) SGL starts each frame's list with
 *                  one in the other modes and not in TV_704x480, for a reason nobody knows. The frame buffer is filled
 *                  with red, the list that clears it is drawn (a scaled sprite of 8 x 1 dots of colour 0 over the
 *                  screen, SPD) and the dots left are counted, with the time to CEF: in 320 x 224 (the control), in
 *                  704 x 480 as SGL sets the VDP1 up there (16 bits a dot, one buffer for both fields) and with the
 *                  8-bit buffer of the high resolutions, each field's lines apart (DIE). The second control draws no
 *                  clear, and the red must stay. Then two live pages in 704 x 480, frames of two V blanks, a box
 *                  going across: one clears each frame, the other doesn't. The three pages go round.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include "probe.h"

#ifndef CONTROL
#define CONTROL			0
#endif

#define ALL_MASKED		15
#define PAGE_FIELDS		480
#define LIST_TABLES		5
// The clearing sprite's words, SGL's own (libsgl/list.c, its frame-clearing command): a scaled sprite whose zoom
// point is the character's upper left (7.5), SPD alone, colour bank 0, 8 x 1 dots.
#define CLEAR_CTRL		0x0501
#define CLEAR_PMOD		0x0040
#define CLEAR_SIZE		0x0101
#define CLEAR_CHAR		0x10000
#define CLEAR_CHAR_WORDS	2
#define BOX_SIDE		32
#define BOX_Y			100
#define BOX_STEP		4
// The screen shows 352 of the 16-bit buffer's words in 704 dots.
#define BOX_LAST_X		(352 - BOX_SIDE)
#define BOX_COLOR		RGB1555(1, 31, 31, 31)
#define SPRITE_PRIORITY		6
#define SPRITE_REGISTERS	8
// SPCTL as SGL has it in 704 x 480, sprite type CH (spec/sgl/system.md), over a buffer of 16 bits a dot. //? Whether the
// VDP2 then takes a word as one dot (the native) or as two of 8 bits is not known, so the colour RAM entries of both
// readings are written: the filling is red either way, and the box white.
#define SPCTL_TYPE_MASK		0x003F
#define SPCTL_TYPE_C		0x000C
#define FILL_COLOR		RGB1555(1, 24, 0, 0)
#define BOX_WORD		0xFFFF
#define CRAM_BYTE_MASK		0x00FF
#define CRAM_WORD_MASK		0x07FF
// What the frame buffer is filled with: a word with the same dot in its two bytes, shown in red.
#define FILL_WORD		0x1F1F
#define FB_WORDS_A_LINE		512
#define FB_LINES		256

// VDP1 User's Manual ST-013-R3: TVMR's 8 bits a dot (4.1, p. 36); FBCR's FCM and FCT, the buffers changed by hand
// at the next field, or not; DIE and DIL, the lines of one field alone (4.2, pp. 35 and 38); the erase's area, here
// its smallest, since a manual erase is what FCM 1 with FCT 0 asks for (4.4, p. 47).
#define TVMR_16BPP		0x0000
#define TVMR_8BPP		0x0001
#define FBCR_KEEP		0x0002
#define FBCR_CHANGE		0x0003
#define FBCR_DIL		0x0004
#define FBCR_DIE		0x0008
#define PTMR_IDLE		0x0000
#define PTMR_PLOT		0x0001
#define EDSR_CEF		0x0002
#define EWRR_SMALLEST		0x0200
#define SETTLE_FIELDS		2
// 4 fields of time: FRC at 1/32 of the CPU's clock wraps after 78 ms.
#define TIMEOUT_TICKS		62000
#define TICK_CYCLES		32

typedef struct clear_case {
	const char *name;
	bool high;
	uint16_t tvmr;
	uint16_t fbcr;
	uint16_t width;
	uint16_t height;
	uint16_t lines;		// the frame buffer's lines and words that the clear must reach
	uint16_t words;
	bool clears;
} clear_case_t;

static const clear_case_t _cases[] = {
	{ "320x224 clear", false, TVMR_16BPP, 0,                   320, 224, 224, 320, true  },
	{ "704x480 clear", true,  TVMR_16BPP, 0,                   704, 480, 256, 512, true  },
	{ "8bit field 0 ", true,  TVMR_8BPP,  FBCR_DIE,            704, 480, 240, 352, true  },
	{ "8bit field 1 ", true,  TVMR_8BPP,  FBCR_DIE | FBCR_DIL, 704, 480, 240, 352, true  },
	{ "704x480 none ", true,  TVMR_16BPP, 0,                   704, 480, 256, 512, false }
};

#define CASE_COUNT		(sizeof(_cases) / sizeof(_cases[0]))

typedef struct result {
	uint32_t left;
	uint32_t ticks;
} result_t;

static result_t _results[CASE_COUNT];

// The text page is 352 x 224 and not 320: 704's clock is 352's, so the clock, whose change resets the VDP1 and the VDP2
// (ST-169-R1, CKCHG352, p. 30), changes once, after the 320 case.
static void
_mode_set(bool high, vdp2_tvmd_horz_t low)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(0);
	vdp2_tvmd_display_res_set(high ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
	    high ? VDP2_TVMD_HORZ_HIRESO_B : low, high ? VDP2_TVMD_VERT_240 : VDP2_TVMD_VERT_224);
	vdp2_sync();
	vdp2_sync_wait();
	cpu_intc_mask_set(mask);
	// Janus's own erase area went with its handlers
	vdp1->ewdr = 0;
	vdp1->ewlr = 0;
	vdp1->ewrr = EWRR_SMALLEST;
}

static void
_blank_out_wait(void)
{
	while (!vdp2_tvmd_vblank_in()) {
	}
	while (vdp2_tvmd_vblank_in()) {
	}
}

// The buffers change up to an H blank after the V blank's end (#212), and the change cuts a drawing begun before it:
// a program that asked for one waits a few lines more (a line is 57 ticks) before it starts its list.
#define CHANGE_TICKS		300

static void
_change_wait(void)
{
	_blank_out_wait();
	cpu_frt_count_set(0);
	while (cpu_frt_count_get() < CHANGE_TICKS) {
	}
}

static void
_buffer_fill(void)
{
	volatile uint16_t * const buffer = (volatile uint16_t *)VDP1_FB(0);

	for (uint32_t i = 0; i < (FB_WORDS_A_LINE * FB_LINES); i++) {
		buffer[i] = FILL_WORD;
	}
}

// The list into VDP1 VRAM: the clip and the local coordinates, the clear, the box when there is one, the end.
static void
_list_write(uint16_t width, uint16_t height, bool clears, int32_t box_x)
{
	static vdp1_cmdt_t tables[LIST_TABLES];
	const int16_vec2_t clip = INT16_VEC2_INITIALIZER(width - 1, height - 1);
	const int16_vec2_t local = INT16_VEC2_INITIALIZER(0, 0);
	uint32_t n = 0;

	memset(tables, 0, sizeof(tables));
	vdp1_cmdt_system_clip_coord_set(&tables[n]);
	vdp1_cmdt_vtx_system_clip_coord_set(&tables[n++], clip);
	vdp1_cmdt_local_coord_set(&tables[n]);
	vdp1_cmdt_vtx_local_coord_set(&tables[n++], local);
	if (clears && !CONTROL) {
		tables[n].cmd_ctrl = CLEAR_CTRL;
		tables[n].cmd_pmod = CLEAR_PMOD;
		tables[n].cmd_srca = CLEAR_CHAR >> 3;
		tables[n].cmd_size = CLEAR_SIZE;
		// With a zoom point CMDXB and CMDYB are the size (7.5)
		tables[n].cmd_xb = width;
		tables[n].cmd_yb = height;
		n++;
	}
	if (box_x >= 0) {
		const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x00C0 };
		const int16_vec2_t points[] = {
			INT16_VEC2_INITIALIZER(box_x, BOX_Y),
			INT16_VEC2_INITIALIZER(box_x + BOX_SIDE - 1, BOX_Y),
			INT16_VEC2_INITIALIZER(box_x + BOX_SIDE - 1, BOX_Y + BOX_SIDE - 1),
			INT16_VEC2_INITIALIZER(box_x, BOX_Y + BOX_SIDE - 1)
		};

		vdp1_cmdt_polygon_set(&tables[n]);
		vdp1_cmdt_draw_mode_set(&tables[n], draw_mode);
		vdp1_cmdt_color_set(&tables[n], BOX_COLOR);
		vdp1_cmdt_vtx_set(&tables[n++], points);
	}
	vdp1_cmdt_end_set(&tables[n++]);

	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);
	const uint16_t * const words = (const uint16_t *)tables;

	for (uint32_t i = 0; i < ((n * sizeof(vdp1_cmdt_t)) / sizeof(uint16_t)); i++) {
		vram[i] = words[i];
	}
}

// Starts the list and waits for its end: the ticks, TIMEOUT_TICKS when it didn't come.
static uint16_t
_draw(void)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	uint16_t now;

	cpu_frt_count_set(0);
	vdp1->ptmr = PTMR_PLOT;
	do {
		now = cpu_frt_count_get();
	} while (((vdp1->edsr & EDSR_CEF) == 0) && (now < TIMEOUT_TICKS));
	vdp1->ptmr = PTMR_IDLE;

	return now;
}

static void
_case_run(uint32_t k)
{
	const clear_case_t * const c = &_cases[k];
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	const volatile uint16_t * const buffer = (const volatile uint16_t *)VDP1_FB(0);

	_mode_set(c->high, VDP2_TVMD_HORZ_NORMAL_A);
	_blank_out_wait();
	vdp1->tvmr = c->tvmr;
	// TVMR, DIE and DIL take effect when the buffers change (4.2, p. 35): one change with them
	vdp1->fbcr = c->fbcr | FBCR_CHANGE;
	_blank_out_wait();
	_blank_out_wait();
	vdp1->fbcr = c->fbcr | FBCR_KEEP;
	_blank_out_wait();
	_buffer_fill();
	_list_write(c->width, c->height, c->clears, -1);
	_results[k].ticks = _draw();

	uint32_t left = 0;

	for (uint32_t y = 0; y < c->lines; y++) {
		for (uint32_t x = 0; x < c->words; x++) {
			left += (buffer[(y * FB_WORDS_A_LINE) + x] != 0) ? 1 : 0;
		}
	}
	_results[k].left = left;
}

// Frames of two V blanks in 704 x 480 with the VDP1 as SGL has it there, for PAGE_FIELDS fields. FBCR is written once a
// change and left: FCT 0 with FCM 1 would ask for a manual erase, and nothing but the list may clear here.
static void
_live(bool clears)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	int32_t x = 0;

	_mode_set(true, VDP2_TVMD_HORZ_NORMAL_B);
	_blank_out_wait();
	vdp1->tvmr = TVMR_16BPP;
	for (uint32_t buffer = 0; buffer < 2; buffer++) {
		_buffer_fill();
		_blank_out_wait();
		vdp1->fbcr = FBCR_CHANGE;
		_change_wait();
	}
	for (uint32_t field = 0; field < PAGE_FIELDS; field += 2) {
		_list_write(_cases[1].width, _cases[1].height, clears, x);
		(void)_draw();
		_blank_out_wait();
		vdp1->fbcr = FBCR_CHANGE;
		_change_wait();
		x = (x < BOX_LAST_X) ? (x + BOX_STEP) : 0;
	}
}

int
main(void)
{
	volatile vdp1_ioregs_t * const vdp1 = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile uint16_t * const character = (volatile uint16_t *)VDP1_VRAM(CLEAR_CHAR);

	probe_begin("hires_clear 0.1.0 (#589)");
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	for (uint32_t i = 0; i < SPRITE_REGISTERS; i++) {
		vdp2_sprite_priority_set(i, SPRITE_PRIORITY);
	}
	vdp2_regs_shadow.spctl = (vdp2_regs_shadow.spctl & (uint16_t)~SPCTL_TYPE_MASK) | SPCTL_TYPE_C;

	volatile uint16_t * const colors = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	colors[FILL_WORD & CRAM_BYTE_MASK] = FILL_COLOR.raw;
	colors[FILL_WORD & CRAM_WORD_MASK] = FILL_COLOR.raw;
	colors[BOX_WORD & CRAM_BYTE_MASK] = BOX_COLOR.raw;
	colors[BOX_WORD & CRAM_WORD_MASK] = BOX_COLOR.raw;
	for (uint32_t i = 0; i < CLEAR_CHAR_WORDS; i++) {
		character[i] = 0;
	}
	// Janus's handlers would write FBCR: every wait here reads TVSTAT, with the interrupts masked
	cpu_intc_mask_set(ALL_MASKED);
	vdp1->ptmr = PTMR_IDLE;
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		_case_run(k);
	}
	_mode_set(false, VDP2_TVMD_HORZ_NORMAL_B);

	probe_line("words left on the frame buffer, cycles");
	for (uint32_t k = 0; k < CASE_COUNT; k++) {
		if (_results[k].ticks >= TIMEOUT_TICKS) {
			probe_line("%s left %6lu NO END", _cases[k].name, _results[k].left);
		} else {
			probe_line("%s left %6lu %7lu", _cases[k].name, _results[k].left, _results[k].ticks * TICK_CYCLES);
		}
	}

	const uint32_t whole = (uint32_t)_cases[CASE_COUNT - 1].lines * _cases[CASE_COUNT - 1].words;
	const bool controls = (_results[0].left == 0) && (_results[CASE_COUNT - 1].left == whole);

	probe_line(controls ? "controls ok" : "CONTROLS BAD: no figure counts");
	probe_line("then 8 s each, a white box going right:");
	probe_line("- clearing: no red, no trail");
	probe_line("- not clearing: red, a trail");
	vdp2_scrn_back_color_set(PROBE_BACK_VRAM, controls ? PROBE_BACK_DONE : PROBE_BACK_BAD);
	cpu_intc_mask_set(0);
	probe_show();
	cpu_intc_mask_set(ALL_MASKED);
	puts("probe: done");

	// The text is in VDP2 VRAM and shows over the live pages' first lines too; the box runs below it
	for (;;) {
		_mode_set(false, VDP2_TVMD_HORZ_NORMAL_B);
		for (uint32_t field = 0; field < PAGE_FIELDS; field++) {
			_blank_out_wait();
		}
		_live(true);
		_live(false);
	}
}

void
user_init(void)
{
	probe_video_init();
}
