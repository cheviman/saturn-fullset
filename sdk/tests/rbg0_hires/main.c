/*
 *    Name:         main.c
 *    Description:  Does the VDP2 compute RBG0 once per output dot at 640 and 704 dots, and step the coefficient address
 *                  once per dot and per line (cheviman/saturn-chevoz#258)? Rotation parameter A is the identity over a
 *                  512 x 256 bit map of 256 colours: bands 64 dots wide, a 2 dot white column every 64th, a red one at
 *                  dot 256. Three pictures at each of HRESO 0-3 (320, 352, 640, 704) times LSMD 0 and 3: A the map
 *                  alone (the red column's x), B a coefficient table stepped by dKAx = 1.0 whose entries from 256 are
 *                  transparent (the column the back screen starts at), C the same stepped by dKAst = 1.0 transparent
 *                  from entry 112 (the line). A full rate gives x 256 and line 112 (224 in double density if the
 *                  address steps once per field line); a half rate x 512. 320 and 352 non-interlace are the control:
 *                  one dot per dot clock, x 256 and line 112. First a quick pass with "rbg shown <n>" on the SCI for
 *                  the script, then each picture for 6 s, over and over: film it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"RBG0 HIRES 0.1.0"
#define HOLD_FIELDS		360
#define QUICK_FIELDS		20

#define BITMAP			VDP2_VRAM_ADDR(0, 0x00000)	// A0
#define COEFFS			VDP2_VRAM_ADDR(1, 0x00000)	// A1
#define PARAMS			VDP2_VRAM_ADDR(2, 0x00000)	// B0
#define BACK			VDP2_VRAM_ADDR(2, 0x1FFFE)
#define COEFF_ENTRIES		1024
#define OFF_X			256	// case B: entries from here on are transparent
#define OFF_Y			112	// case C
#define ONE			0x00010000UL

// RBG0's colours at colour RAM 100H (CRAOFB R0CAOS 1).
#define CRAM_RBG0		((volatile uint16_t *)(0x25F00000UL + (0x100 * 2)))

enum { C_MAP, C_DOTS, C_LINES, C_CASES };

static const char * const _case_names[C_CASES] = {"A map", "B dKAx", "C dKAst"};
static const vdp2_tvmd_horz_t _horz[4] = {
	VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_HORZ_HIRESO_B
};
static const uint16_t _widths[4] = {320, 352, 640, 704};

#define PICTURES		(4 * 2 * C_CASES)

static void
_bitmap_make(void)
{
	volatile uint16_t * const vram = (volatile uint16_t *)BITMAP;

	for (uint32_t y = 0; y < 256; y++) {
		for (uint32_t x = 0; x < 512; x += 2) {
			uint8_t c;

			if (y < 40) {
				c = 1;		// the text's band
			} else if (x == 256) {
				c = 5;
			} else if ((x % 64) == 0) {
				c = 4;
			} else {
				c = ((x / 64) & 1) ? 3 : 2;
			}
			vram[((y * 512) + x) / 2] = (uint16_t)((c << 8) | c);
		}
	}
	CRAM_RBG0[1] = RGB1555(1, 0, 0, 0).raw;
	CRAM_RBG0[2] = RGB1555(1, 0, 0, 16).raw;
	CRAM_RBG0[3] = RGB1555(1, 12, 12, 12).raw;
	CRAM_RBG0[4] = RGB1555(1, 31, 31, 31).raw;
	CRAM_RBG0[5] = RGB1555(1, 31, 0, 0).raw;
}

// One word, mode 0 (kx and ky): bit 15 transparent, else 1.0 = 0400H (ST-058-R2 Figure 6.7).
static void
_coeffs_make(uint32_t off_from)
{
	volatile uint16_t * const t = (volatile uint16_t *)COEFFS;

	for (uint32_t i = 0; i < COEFF_ENTRIES; i++) {
		t[i] = (i < off_from) ? 0x0400 : 0x8400;
	}
}

// Parameter A, the identity (Figure 6.3).
static void
_params_make(uint32_t which)
{
	volatile uint32_t * const p = (volatile uint32_t *)PARAMS;

	for (uint32_t i = 0; i < (0x60 / 4); i++) {
		p[i] = 0;
	}
	p[0x10 / 4] = ONE;	// dYst
	p[0x14 / 4] = ONE;	// dX
	p[0x1C / 4] = ONE;	// A
	p[0x2C / 4] = ONE;	// E
	p[0x4C / 4] = ONE;	// kx
	p[0x50 / 4] = ONE;	// ky
	p[0x54 / 4] = 0;	// KAst: the table starts the A1 bank
	p[0x58 / 4] = (which == C_LINES) ? ONE : 0;
	p[0x5C / 4] = (which == C_DOTS) ? ONE : 0;
}

static void
_rbg_registers(uint32_t which)
{
	vdp2_ioregs_t * const r = vdp2_regs_get();

	// RAMCTL: A0 RBG0's bit map (11B), A1 its coefficient table (01B), both banks divided (p. 149).
	r->ramctl = (uint16_t)((r->ramctl & 0x3000) | 0x0300 | 0x0007);
	r->bgon = 0x0018;			// R0ON, N3ON
	r->chctlb = (uint16_t)((r->chctlb & 0x00FF) | 0x1200);	// R0: 256 colours, a 512 x 256 bit map
	r->bmpnb = 0;
	r->plsz &= 0x00FF;			// RA screen over: repeat
	r->mpofr = 0;				// bit map at 00000H
	r->rpmd = 0;
	r->rprctl = 0;
	// RAKTE and one word entries; the table's address is (RAKTAOS:KAst) * 2 (p. 165): A1 is RAKTAOS 1.
	r->ktctl = (which == C_MAP) ? 0 : 0x0003;
	r->ktaof = 0x0001;
	r->rptau = (uint16_t)((0x40000 >> 1) >> 16);
	r->rptal = (uint16_t)((0x40000 >> 1) & 0xFFFF);
	r->craofb = 0x0001;
	r->prir = 0x0001;
	r->wctlc = 0;
	r->wctld = 0;
}

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_picture(uint32_t n, uint32_t fields)
{
	const uint32_t which = n % C_CASES;
	const uint32_t hreso = (n / C_CASES) % 4;
	const uint32_t lsmd = (n / C_CASES) / 4;

	vdp2_tvmd_display_res_set((lsmd == 0) ? VDP2_TVMD_INTERLACE_NONE : VDP2_TVMD_INTERLACE_DOUBLE, _horz[hreso],
	    VDP2_TVMD_VERT_224);
	_coeffs_make((which == C_LINES) ? OFF_Y : OFF_X);
	_params_make(which);
	_rbg_registers(which);
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION " %lu/%d", (unsigned long)(n + 1), PICTURES);
	dbgio_printf("\x1b[2;1H%u dots, LSMD %lu: %s", _widths[hreso], (unsigned long)((lsmd == 0) ? 0 : 3),
	    _case_names[which]);
	dbgio_printf("\x1b[3;1Hfull rate: %s", (which == C_LINES) ? "back from line 112" :
	    ((which == C_DOTS) ? "back from x 256" : "red at x 256"));
	dbgio_printf("\x1b[4;1Hhalf rate: %s", (which == C_LINES) ? "from line 224" :
	    ((which == C_DOTS) ? "from x 512" : "red at x 512"));
	_show();
	vdp2_tvmd_vblank_in_next_wait(fields);
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_scrn_back_color_set(BACK, RGB1555(1, 0, 31, 0));
	_bitmap_make();

	for (uint32_t n = 0; n < PICTURES; n++) {
		_picture(n, QUICK_FIELDS);
		(void)printf("rbg shown %02lu\n", (unsigned long)n);
		vdp2_tvmd_vblank_in_next_wait(4);
	}
	for (;;) {
		for (uint32_t n = 0; n < PICTURES; n++) {
			_picture(n, HOLD_FIELDS);
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
