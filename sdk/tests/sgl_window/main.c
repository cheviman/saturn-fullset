/**
 *    Name:         main.c
 *    Description:  libsgl's windows in VDP1 VRAM (#509): the frame's first slWindow in tables 1 and 2 with that frame's
 *                  commands, and a second window's two tables word by word, which sdk/tests/sgl_window.py checks
 *                  against spec/sgl/sprite.md
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Part one, LAG_FRAMES frames: each opens with a slWindow of its own (its left edge LAG_LEFT plus the frame's
 *    number) and has one sprite whose color is the frame's number. After its slSynch, which returns after the
 *    V-blank-out that sent the list (system.md, slSynch), and the transfer's end, table 1's CMDXA and table 3's CMDCOLR
 *    are read from VDP1 VRAM: sprite.md has the frame's first slWindow replace tables 1 and 2's window in the list of
 *    that frame, so both come from the same frame. #509's judge found libsgl's tables 1 and 2 one frame behind SGL's.
 *    Part two, SECOND_FRAMES frames: a first slWindow P, a sprite, a second slWindow W, a sprite; after the slSynch,
 *    words 2 to 14 of tables 4 and 5 (the second window's user clipping and local coordinates commands, after table
 *    3's sprite), which sprite.md gives word by word. The readings are kept and printed at the end, as late.c does:
 *    printing between frames takes V-blank-ins.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits), as sgl_system's main.c names it. */
#define TEST_TV_320X224		0x0000
#define TEST_FRAME_COUNT	1

#define LAG_FRAMES		8
#define SECOND_FRAMES		4

/* Part one's windows: frame k's is LAG_LEFT + k, LAG_TOP + k, LAG_RIGHT - k, LAG_BOTTOM - k, LAG_DEPTH, the center
 * LAG_CX + k, LAG_CY + k (inside the 320x224 screen, the sprite at its center inside each). */
#define LAG_LEFT		1
#define LAG_TOP			2
#define LAG_RIGHT		300
#define LAG_BOTTOM		200
#define LAG_DEPTH		1000
#define LAG_CX			160
#define LAG_CY			112

/* Part two's: P is P_LEFT + j, P_TOP + j, P_RIGHT - j, P_BOTTOM - j, P_DEPTH + j, P_CX + j, P_CY + j and W is
 * W_LEFT + 2j, W_TOP + 2j, W_RIGHT - 2j, W_BOTTOM - 2j, W_DEPTH + j, W_CX - j, W_CY - j in frame j. sgl_window.py
 * has the same numbers. */
#define P_LEFT			10
#define P_TOP			20
#define P_RIGHT			300
#define P_BOTTOM		200
#define P_DEPTH			1000
#define P_CX			150
#define P_CY			100
#define W_LEFT			40
#define W_TOP			30
#define W_RIGHT			250
#define W_BOTTOM		180
#define W_DEPTH			500
#define W_CX			140
#define W_CY			90

#define TABLE_WORDS		16
#define TABLE_USER_CLIP		1
#define TABLE_SPRITE		3
#define TABLE_SECOND_CLIP	4
#define TABLE_SECOND_LOCAL	5
#define WORD_COLOR		3
#define WORD_XA			6
#define WORD_FIRST		2
#define WORD_LAST		14
#define WORDS_READ		(WORD_LAST - WORD_FIRST + 1)
/* The level of libsgl's list transfer (late.c's). */
#define DMA_LEVEL		1

/* S(c, z) of records/list_sort.txt: texture 0 of this table, at z 200.0 (late.c's). */
static TEXTURE _textures[] = { { 16, 16, 0x4000, 0x0210 } };
#define SPRITE_Z		((FIXED)(200 * 65536))	/* 200.0 as a FIXED, 16.16 */
#define SPRITE_ATRB		0x00A8
#define SPRITE_SRCA		0x4000
#define SPRITE_SIZE		0x0210

typedef struct {
	uint16_t xa;
	uint16_t color;
} lag_reading_t;

typedef struct {
	uint16_t clip[WORDS_READ];
	uint16_t local[WORDS_READ];
} second_reading_t;

static lag_reading_t _lag[LAG_FRAMES];
static second_reading_t _second[SECOND_FRAMES];

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return ((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + word];
}

static void
_sprite(uint16_t color)
{
	SPRITE sprite = { 0, 0, SPRITE_ATRB, color, SPRITE_SRCA, SPRITE_SIZE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

	slSetSprite(&sprite, SPRITE_Z);
}

static void
_synch(void)
{
	slSynch();
	scu_dma_level_wait(DMA_LEVEL);
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, _textures, TEST_FRAME_COUNT);

	for (int16_t k = 0; k < LAG_FRAMES; k++) {
		(void)slWindow(LAG_LEFT + k, LAG_TOP + k, LAG_RIGHT - k, LAG_BOTTOM - k, LAG_DEPTH, LAG_CX + k, LAG_CY + k);
		_sprite((uint16_t)k);
		_synch();
		_lag[k].xa = _word(TABLE_USER_CLIP, WORD_XA);
		_lag[k].color = _word(TABLE_SPRITE, WORD_COLOR);
	}

	for (int16_t j = 0; j < SECOND_FRAMES; j++) {
		(void)slWindow(P_LEFT + j, P_TOP + j, P_RIGHT - j, P_BOTTOM - j, P_DEPTH + j, P_CX + j, P_CY + j);
		_sprite((uint16_t)j);
		(void)slWindow(W_LEFT + 2 * j, W_TOP + 2 * j, W_RIGHT - 2 * j, W_BOTTOM - 2 * j, W_DEPTH + j, W_CX - j,
		    W_CY - j);
		_sprite((uint16_t)j);
		_synch();
		for (uint32_t w = 0; w < WORDS_READ; w++) {
			_second[j].clip[w] = _word(TABLE_SECOND_CLIP, WORD_FIRST + w);
			_second[j].local[w] = _word(TABLE_SECOND_LOCAL, WORD_FIRST + w);
		}
	}

	for (uint32_t k = 0; k < LAG_FRAMES; k++) {
		printf("lag %lu xa=%04x color=%04x\n", (unsigned long)k, (unsigned)_lag[k].xa, (unsigned)_lag[k].color);
	}
	for (uint32_t j = 0; j < SECOND_FRAMES; j++) {
		printf("clip %lu", (unsigned long)j);
		for (uint32_t w = 0; w < WORDS_READ; w++) {
			printf(" %04x", (unsigned)_second[j].clip[w]);
		}
		printf("\nlocal %lu", (unsigned long)j);
		for (uint32_t w = 0; w < WORDS_READ; w++) {
			printf(" %04x", (unsigned)_second[j].local[w]);
		}
		printf("\n");
	}
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
