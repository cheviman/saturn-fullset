/**
 *    Name:         negative.c
 *    Description:  libsgl's frames with a negative frame count (#505): spec/sgl/system.md's run of "Frames with a
 *                  negative frame count" made again, on the PC and on the native, which sgl_list.py judges
 *    Version:      0.1.0
 *    Created:      07-12-2026
 *    Modified:     07-12-2026
 *    Author:       Sebastian Toyos
 *
 *    As the spec's run: VDP1 VRAM's first 0x400 bytes filled with a pattern before slInitSystem, then 16 frames of
 *    slSetSprite commands (z 200, each its own color), with slWindow(40, 30, 279, 193, 0x7FFF, 100, 80) at the head
 *    of the ninth, and the tables from 3 to END read after each slSynch. TEST_TV and TEST_FRAME_COUNT are
 *    slInitSystem's first and third arguments (sgl_list.py and CMakeLists.txt give them); on the PC, where
 *    slInitSystem doesn't run, TEST_WIDTH and TEST_HEIGHT are the display's size that mode gives.
 *
 *    The readings are kept and printed at the end, as late.c's: printing between frames would make them late.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <sgl.h>

#include "sgl_internal.h"
#include "list_internal.h"

#if !defined(TEST_TV) || !defined(TEST_FRAME_COUNT)
#error "TEST_TV and TEST_FRAME_COUNT are slInitSystem's arguments: sgl_list.py and CMakeLists.txt give them"
#endif

/* system.md's run (#505): 16 frames, the commands each draws, and slWindow at the head of the ninth. sgl_list.py
 * reads them from system.md and finds them in what this prints, so a number changed here fails there. */
#define TEST_FRAMES		16
static const uint8_t _sprites[TEST_FRAMES] = { 0, 1, 3, 0, 2, 5, 1, 0, 0, 2, 1, 4, 0, 3, 0, 1 };
#define TEST_WINDOW_FRAME	8
#define TEST_WINDOW_LEFT	40
#define TEST_WINDOW_TOP		30
#define TEST_WINDOW_RIGHT	279
#define TEST_WINDOW_BOTTOM	193
#define TEST_WINDOW_DEPTH	0x7FFF
#define TEST_WINDOW_CENTER_X	100
#define TEST_WINDOW_CENTER_Y	80
#define SPRITE_Z		((FIXED)(200 * 65536))	/* 200.0 as a FIXED, 16.16 */
/* Each command its own color: the frame's number above, the command's below. */
#define SPRITE_COLOR(f, k)	((uint16_t)((((f) + 1) << 8) | ((k) + 1)))

/* The pattern system.md's first run filled VDP1 VRAM's first 0x400 bytes with (its second used C3C3). */
#define TEST_FILL		0x5A5A
#define TEST_FILL_BYTES		0x400

#define TABLE_WORDS		16
#define TABLE_FIRST		3
#define TABLES_READ		8	/* tables 3 to 10: the clearing command, 5 commands and END at most, and one more */
#define CTRL_END		0x8000

static uint16_t _readings[TEST_FRAMES][TABLES_READ][TABLE_WORDS];

#ifdef SGL_HOST_TEST
#define VRAM_BYTES		0x80000
#define VRAM_START		0x25C00000UL
/* slInitSystem's screen distance with 320 dots across, 160.0 (system.md, MsScreenDist): z 200 is past the near
 * plane with it. */
#define TEST_SCREEN_DIST	((FIXED)(160 * 65536))

sgl_system_t _sgl_system;
FIXED MsScreenDist;
static uint16_t _vram[VRAM_BYTES / sizeof(uint16_t)];

void
_sgl_host_write16(uint32_t address, uint16_t value)
{
	if ((address < VRAM_START) || (address >= (VRAM_START + VRAM_BYTES))) {
		printf("DIFF a write to %08X, outside VDP1 VRAM\n", (unsigned)address);
		return;
	}
	_vram[(address - VRAM_START) / sizeof(uint16_t)] = value;
}

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return _vram[table * TABLE_WORDS + word];
}

static void
_start(void)
{
	for (uint32_t k = 0; k < (TEST_FILL_BYTES / sizeof(uint16_t)); k++) {
		_vram[k] = TEST_FILL;
	}
	/* What slInitSystem keeps for the list (system.c). */
	_sgl_system.tv = TEST_TV;
	_sgl_system.frames = TEST_FRAME_COUNT;
	_sgl_system.width = TEST_WIDTH;
	_sgl_system.height = TEST_HEIGHT;
	_sgl_system.screen_dist = TEST_SCREEN_DIST;
	MsScreenDist = TEST_SCREEN_DIST;
	_sgl_list_init(TEST_WIDTH, TEST_HEIGHT);
}

static void
_frame(void)
{
	_sgl_list_close();
	_sgl_list_send();
	_sgl_list_upload();
}
#else
#include <janus.h>

#define DMA_LEVEL		1

/* S(c, z) of records/list_sort.txt: texture 0 of this table. */
static TEXTURE _textures[] = { { 16, 16, 0x4000, 0x0210 } };

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return ((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + word];
}

static void
_start(void)
{
	volatile uint16_t * const vram = (volatile uint16_t *)VDP1_VRAM(0);

	for (uint32_t k = 0; k < (TEST_FILL_BYTES / sizeof(uint16_t)); k++) {
		vram[k] = TEST_FILL;
	}
	slInitSystem(TEST_TV, _textures, TEST_FRAME_COUNT);
}

/* As replay.c's: the list is in VDP1 VRAM once the transfer the V-blank-out started has ended. */
static void
_frame(void)
{
	slSynch();
	scu_dma_level_wait(DMA_LEVEL);
}
#endif

#define SPRITE_ATRB		0x00A8
#define SPRITE_SRCA		0x4000
#define SPRITE_SIZE		0x0210

int
main(void)
{
	_start();

	for (uint32_t frame = 0; frame < TEST_FRAMES; frame++) {
		if (frame == TEST_WINDOW_FRAME) {
			slWindow(TEST_WINDOW_LEFT, TEST_WINDOW_TOP, TEST_WINDOW_RIGHT, TEST_WINDOW_BOTTOM, TEST_WINDOW_DEPTH,
			    TEST_WINDOW_CENTER_X, TEST_WINDOW_CENTER_Y);
		}
		for (uint32_t k = 0; k < _sprites[frame]; k++) {
			SPRITE sprite = { 0, 0, SPRITE_ATRB, SPRITE_COLOR(frame, k), SPRITE_SRCA, SPRITE_SIZE, 0, 0, 0, 0, 0, 0, 0,
			    0, 0, 0 };

			slSetSprite(&sprite, SPRITE_Z);
		}
		_frame();
		for (uint32_t t = 0; t < TABLES_READ; t++) {
			for (uint32_t w = 0; w < TABLE_WORDS; w++) {
				_readings[frame][t][w] = _word(TABLE_FIRST + t, w);
			}
		}
	}

	/* Each frame's tables from 3 to END, the first with CMDCTRL 8000, 16 words each. */
	printf("NEG fill %04X\n", (unsigned)TEST_FILL);
	for (uint32_t frame = 0; frame < TEST_FRAMES; frame++) {
		printf("NEG %u", (unsigned)frame);
		for (uint32_t t = 0; t < TABLES_READ; t++) {
			printf(" ");
			for (uint32_t w = 0; w < TABLE_WORDS; w++) {
				printf("%04X", (unsigned)_readings[frame][t][w]);
			}
			if (_readings[frame][t][0] == CTRL_END) {
				break;
			}
		}
		printf("\n");
	}
	printf("done\n");

#ifndef SGL_HOST_TEST
	while (true) {
		slSynch();
	}
#endif
	return 0;
}
