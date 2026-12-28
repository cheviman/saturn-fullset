/**
 *    Name:         picture.c
 *    Description:  The frame a VDP2 shows, composed on the PC from its registers, VRAM and color RAM (#1090)
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The emulator has a compositor (saturn-chevoz's vdp2.cpp), and it isn't built in here: it is GPL v2 or later and janus
 *    is MIT (docs/decisions.md), and it is a part of the whole machine, not a function of registers and memories. So this
 *    composes what samples/pc_link shows, the back screen and NBG3 in cells of 16 colors, and refuses by name whatever else
 *    a program sets: a wrong picture given as good is worse than none. sdk/tests/console_picture.py holds each of these
 *    against the emulator's frame.
 *
 *    Pages are ST-058-R2's. //? Nothing of this was compared with a console.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "picture.h"

/* The registers it reads (16.1, pp. 296-314). */
#define TVMD	0x000
#define EXTEN	0x002
#define VRSIZE	0x006
#define RAMCTL	0x00E
#define CYCA0L	0x010	/* then CYCA0U, CYCA1L, CYCA1U, CYCB0L, CYCB0U, CYCB1L, CYCB1U */
#define BGON	0x020
#define MZCTL	0x022
#define CHCTLB	0x02A
#define PNCN3	0x036
#define PLSZ	0x03A
#define MPOFN	0x03C
#define MPABN3	0x04C
#define MPCDN3	0x04E
#define SCXN3	0x094
#define SCYN3	0x096
#define BKTAU	0x0AC
#define BKTAL	0x0AE
#define WCTLB	0x0D2
#define CRAOFA	0x0E4
#define SFPRMD	0x0EA
#define CCCTL	0x0EC
#define PRISA	0x0F0	/* then PRISB, PRISC and PRISD: the sprite's priority numbers */
#define PRINB	0x0FA
#define CLOFEN	0x110

#define TVMD_DISP	0x8000	/* p. 16 */
#define TVMD_LSMD	0x00C0	/* interlace */
#define TVMD_VRESO_SHIFT 4
#define TVMD_HRESO	0x0007
#define BGON_N3ON	0x0008	/* p. 49 */
#define BGON_N3TPON	0x0800	/* dot 0 is a color like any other */
#define RAMCTL_VRAMD	0x0100	/* p. 45: VRAM-A in two banks */
#define RAMCTL_VRBMD	0x0200	/* and VRAM-B */
#define RAMCTL_CRMD_SHIFT 12
#define CHCTLB_N3CHSZ	0x0010	/* p. 60: characters of 2x2 cells */
#define CHCTLB_N3CHCN	0x0020	/* 256 colors */
#define PNCN_PNB	0x8000	/* p. 77: pattern names of 1 word */
#define PNCN_CNSM	0x4000	/* 12 bits of character number, no flips */

#define VRAM_BYTES	0x80000u
#define BANK_BYTES	0x20000u
#define CRAM_BYTES	0x1000u
/* A block of the console's memory read at once: a row of a page's names is 128 bytes, a character 32. */
#define BLOCK		0x400u
#define PAGE_BYTES	0x2000u	/* 64 x 64 names of 1 word (p. 83) */
#define PAGE_DOTS	512
#define MAP_DOTS	(2 * PAGE_DOTS)	/* planes A and B over C and D, of a page each (p. 84, figure 4.15) */
#define CELL_DOTS	8
#define CHARACTER_UNIT	0x20u	/* what a character number counts: a 16 color cell */
/* The reads of NBG3 in a VRAM cycle pattern's timings (p. 39). */
#define CYCLE_N3_NAMES	0x3
#define CYCLE_N3_DOTS	0x7

typedef struct {
	picture_read read;
	void *context;
	uint8_t *vram, *cram;
	uint8_t has_vram[VRAM_BYTES / BLOCK], has_cram[CRAM_BYTES / BLOCK];
	int failed;
} memory;

static uint16_t reg(const uint8_t *regs, uint32_t offset)
{
	return (uint16_t)(regs[offset] << 8 | regs[offset + 1]);
}

/* The word at an even address, its block read the first time. 0 after a read that failed. */
static uint16_t word(memory *m, uint32_t base, uint8_t *bytes, uint8_t *has, uint32_t at)
{
	if (!m->failed && !has[at / BLOCK]) {
		uint32_t from = at & ~(BLOCK - 1);
		if (!m->read(m->context, base + from, &bytes[from], BLOCK)) m->failed = 1;
		else has[at / BLOCK] = 1;
	}
	return m->failed ? 0 : (uint16_t)(bytes[at] << 8 | bytes[at + 1]);
}

static uint16_t vram_word(memory *m, uint32_t at)
{
	return word(m, PICTURE_VRAM, m->vram, m->has_vram, at & (VRAM_BYTES - 2));
}

/* An RGB555 color as the output takes it: each channel's 5 bits and 3 of 0 (figure 3.9, p. 44). */
static void color_put(uint8_t *rgba, uint16_t color)
{
	rgba[0] = (uint8_t)((color & 0x1F) << 3);
	rgba[1] = (uint8_t)((color >> 5 & 0x1F) << 3);
	rgba[2] = (uint8_t)((color >> 10 & 0x1F) << 3);
	rgba[3] = 0xFF;
}

static int refuse(char *why, size_t why_size, const char *what, uint16_t value)
{
	snprintf(why, why_size, "the picture isn't composed: %s (%04X). Only the back screen and NBG3 in cells of 16 colors are; "
		"for this program, the emulator's screenshot of the same disc", what, value);
	return 0;
}

/* Whether bank's cycle pattern has the read code. A half of VRAM that isn't divided has its first bank's (p. 31). */
static int cycle_has(const uint8_t *regs, uint32_t address, unsigned code)
{
	unsigned bank = (address & (VRAM_BYTES - 1)) / BANK_BYTES;
	if ((bank == 1 && !(reg(regs, RAMCTL) & RAMCTL_VRAMD)) || (bank == 3 && !(reg(regs, RAMCTL) & RAMCTL_VRBMD))) bank--;
	uint32_t pattern = (uint32_t)reg(regs, CYCA0L + bank * 4) << 16 | reg(regs, CYCA0L + bank * 4 + 2);
	for (int i = 0; i < 8; i++)
		if ((pattern >> (4 * i) & 0xF) == code) return 1;
	return 0;
}

/* What is set that this doesn't compose. n3: whether NBG3 is on the screen. */
static int modes_check(const uint8_t *regs, int n3, char *why, size_t why_size)
{
	static const char *const SCREENS[] = { "NBG0 is on", "NBG1 is on", "NBG2 is on", NULL, "RBG0 is on", "RBG1 is on" };
	uint16_t tvmd = reg(regs, TVMD), bgon = reg(regs, BGON), value;
	if (!(tvmd & TVMD_DISP)) return refuse(why, why_size, "the display is off", tvmd);
	if (tvmd & TVMD_LSMD) return refuse(why, why_size, "an interlaced screen", tvmd);
	if ((tvmd & TVMD_HRESO) > 1) return refuse(why, why_size, "a screen of 640 or 704 dots, or the exclusive monitor", tvmd);
	if ((tvmd >> TVMD_VRESO_SHIFT & 3) == 3) return refuse(why, why_size, "no vertical resolution", tvmd);
	if (reg(regs, EXTEN) & 1) return refuse(why, why_size, "the external screen", reg(regs, EXTEN));
	if (reg(regs, VRSIZE) & 0x8000) return refuse(why, why_size, "VRAM of 8 Mbits", reg(regs, VRSIZE));
	if ((reg(regs, RAMCTL) >> RAMCTL_CRMD_SHIFT & 3) > 1) return refuse(why, why_size, "color RAM of 24 bit colors", reg(regs, RAMCTL));
	for (int i = 0; i < 6; i++)
		if (SCREENS[i] && (bgon & 1u << i)) return refuse(why, why_size, SCREENS[i], bgon);
	/* A priority of 0 shows nothing (p. 224), so with all eight at 0 the frame buffer isn't part of the picture. */
	for (int i = 0; i < 4; i++)
		if ((value = reg(regs, PRISA + 2 * i)) != 0) return refuse(why, why_size, "the sprite layer has a priority", value);
	if ((value = reg(regs, CLOFEN) & (n3 ? 0x28 : 0x20)) != 0) return refuse(why, why_size, "a color offset", value);
	if (!n3) return 1;
	if ((value = reg(regs, CHCTLB)) & CHCTLB_N3CHCN) return refuse(why, why_size, "NBG3 in 256 colors", value);
	if (value & CHCTLB_N3CHSZ) return refuse(why, why_size, "NBG3 in characters of 2x2 cells", value);
	if (!((value = reg(regs, PNCN3)) & PNCN_PNB)) return refuse(why, why_size, "NBG3 in pattern names of 2 words", value);
	if ((value = reg(regs, PLSZ)) & 0x00C0) return refuse(why, why_size, "NBG3 in planes of more than a page", value);
	if ((value = reg(regs, MZCTL)) & 0x0008) return refuse(why, why_size, "NBG3 with a mosaic", value);
	/* W0E, W1E and SWE of NBG3's byte (p. 191). */
	if ((value = reg(regs, WCTLB)) & 0x2A00) return refuse(why, why_size, "NBG3 in a window", value);
	if ((value = reg(regs, SFPRMD)) & 0x00C0) return refuse(why, why_size, "NBG3 with a special priority", value);
	value = reg(regs, CCCTL);
	if (value & (0x8000 | 0x0008)) return refuse(why, why_size, "color calculation", value);
	return 1;
}

int picture_compose(const uint8_t *regs, picture_read read, void *context, uint8_t **rgba, int *width, int *height,
	char *why, size_t why_size)
{
	uint16_t bgon = reg(regs, BGON), tvmd = reg(regs, TVMD), pncn = reg(regs, PNCN3);
	int n3 = (bgon & BGON_N3ON) && (reg(regs, PRINB) >> 8 & 7) != 0;
	*rgba = NULL;
	if (!modes_check(regs, n3, why, why_size)) return 0;

	int w = (tvmd & TVMD_HRESO) ? 352 : 320, h = 224 + 16 * (tvmd >> TVMD_VRESO_SHIFT & 3);
	uint32_t color_offset = (uint32_t)(reg(regs, CRAOFA) >> 12 & 7) << 8;
	uint16_t back_high = reg(regs, BKTAU);
	/* A word address, and with BKCLMD a color a line (p. 171). */
	uint32_t back = ((uint32_t)(back_high & 7) << 16 | reg(regs, BKTAL)) * 2;
	int scroll_x = reg(regs, SCXN3) & (MAP_DOTS - 1), scroll_y = reg(regs, SCYN3) & (MAP_DOTS - 1);
	uint32_t map_offset = (uint32_t)(reg(regs, MPOFN) >> 12 & 7) << 6;

	uint8_t *out = (uint8_t *)malloc((size_t)w * h * 4);
	memory *m = (memory *)calloc(1, sizeof(*m));
	if (m) {
		m->read = read;
		m->context = context;
		m->vram = (uint8_t *)malloc(VRAM_BYTES);
		m->cram = (uint8_t *)malloc(CRAM_BYTES);
	}
	int good = 1;
	if (!out || !m || !m->vram || !m->cram) {
		snprintf(why, why_size, "no memory");
		good = 0;
	}
	for (int y = 0; good && !m->failed && y < h; y++) {
		uint16_t back_color = vram_word(m, back + ((back_high & 0x8000) ? 2u * y : 0));
		for (int x = 0; good && !m->failed && x < w; x++) {
			uint8_t *dot = &out[4 * ((size_t)y * w + x)];
			color_put(dot, back_color);
			if (!n3) continue;
			int mx = (x + scroll_x) & (MAP_DOTS - 1), my = (y + scroll_y) & (MAP_DOTS - 1);
			int plane = (mx >= PAGE_DOTS) + 2 * (my >= PAGE_DOTS);
			uint16_t planes = reg(regs, plane < 2 ? MPABN3 : MPCDN3);
			uint32_t page = ((map_offset | (planes >> (8 * (plane & 1)) & 0x3F)) * PAGE_BYTES) & (VRAM_BYTES - 1);
			uint32_t name_at = page + 2u * ((uint32_t)(my % PAGE_DOTS / CELL_DOTS) * 64 + mx % PAGE_DOTS / CELL_DOTS);
			if (!cycle_has(regs, name_at, CYCLE_N3_NAMES)) {
				good = refuse(why, why_size, "NBG3's cycle pattern has no read of its pattern names", (uint16_t)(name_at >> 4));
				break;
			}
			uint16_t name = vram_word(m, name_at);
			uint32_t character, row = my % CELL_DOTS, column = mx % CELL_DOTS;
			if (pncn & PNCN_CNSM) {
				character = (uint32_t)(pncn >> 2 & 7) << 12 | (name & 0x0FFF);
			} else {
				character = (uint32_t)(pncn & 0x1F) << 10 | (name & 0x03FF);
				if (name & 0x0800) row = CELL_DOTS - 1 - row;
				if (name & 0x0400) column = CELL_DOTS - 1 - column;
			}
			uint32_t dots_at = (character * CHARACTER_UNIT + row * 4 + column / 2) & (VRAM_BYTES - 1);
			if (!cycle_has(regs, dots_at, CYCLE_N3_DOTS)) {
				good = refuse(why, why_size, "NBG3's cycle pattern has no read of its characters", (uint16_t)(dots_at >> 4));
				break;
			}
			uint16_t two = vram_word(m, dots_at & ~1u);
			unsigned code = two >> (4 * (3 - ((dots_at & 1) * 2 + (column & 1)))) & 0xF;
			if (code == 0 && !(bgon & BGON_N3TPON)) continue;
			/* 16 colors: the pattern name's four bits of palette under the supplement's three (table 4.6, p. 80). */
			//? In color RAM mode 0, 1024 colors, what an index past 1023 reads isn't known: the whole 11 bits are taken, as
			// the emulator does, which is the same color when the program wrote the palettes in that mode (both halves).
			uint32_t index = (color_offset + ((uint32_t)(pncn >> 5 & 7) << 4 | name >> 12) * 16 + code) & (CRAM_BYTES / 2 - 1);
			color_put(dot, word(m, PICTURE_CRAM, m->cram, m->has_cram, 2 * index));
		}
	}
	int result = m && m->failed ? -1 : good;
	if (m) {
		free(m->vram);
		free(m->cram);
	}
	free(m);
	if (result == 1) {
		*rgba = out;
		*width = w;
		*height = h;
	} else {
		free(out);
	}
	return result;
}
