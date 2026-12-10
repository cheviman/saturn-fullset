/**
 *    Name:         late.c
 *    Description:  libsgl's list after a late frame with SynchConst 2 (#510): spec/sgl/system.md's run of "A slSynch
 *                  that returns at once" made again, which sgl_list.py runs on the native and judges
 *    Version:      0.2.1
 *    Created:      07-12-2026
 *    Modified:     08-12-2026 (0.2.0: the V-blank-ins counted with slIntFunction, as the spec's run, #547)
 *                  09-12-2026 (0.2.1: the V-blank-outs are the frame's, Janus's vdp_frame, #582)
 *    Author:       Sebastian Toyos
 *
 *    As the spec's run: slInitSystem with a frame count of 2 (SynchConst 2, where SynchCount goes on below 0), one
 *    slSetSprite in each of 40 frames, its color the frame's number, and two frames made late on purpose. After
 *    each slSynch: SynchCount, the V-blank-ins it took, and tables 3 and 4 of VDP1 VRAM. Table 3 is also read
 *    right before each slSynch, so a list that went to VRAM between two slSynch shows (system.md: the lists made
 *    since the last one sent "are never in VDP1 VRAM").
 *
 *    The readings are kept in work RAM and printed at the end: printing between frames takes V-blank-ins, and
 *    where SynchCount goes on below 0 that would make frames late that the run doesn't mean to.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#include "sgl_internal.h"

#define TEST_TV_320X224		0x0000
/* A positive frame count above 1: SynchConst 2, and SynchCount goes on below 0 (system.md, SynchCount). */
#define TEST_FRAME_COUNT	2
#define TEST_WARM_UP		8
#define TEST_FRAMES		40
/* The frames made late. //? The spec's run doesn't say which of its 40 were (its lists "10A, 10B and 10C" are
 * the late one and the two after it): two apart enough that each late one comes back to the usual pace first. */
#define TEST_LATE_FIRST		10
#define TEST_LATE_SECOND	25
/* How late: the spec's run left SynchCount at -1 after the late frame's slSynch and 1 after the next one; by the
 * rule (c below 0 leaves c + SynchConst), the late slSynch began with SynchCount at -3. The frame waits for that,
 * not for a count of V-blank-ins: the spec says its frame was "5 V-blank-ins late", without from where. */
#define TEST_LATE_COUNT		(-3)
/* The frame after the two that returned at once begins its slSynch with SynchCount at 0: the spec's waited one
 * V-blank-in, which by the rule is a slSynch with c at 0, so a V-blank-in, and its V-blank-out, came between the
 * second slSynch that returned at once and it. The frame waits for both before its slSynch. */
#define TEST_AFTER_COUNT	0

#define TABLE_WORDS		16
#define TABLE_SPRITE		3
#define TABLE_END		4
#define WORD_CTRL		0
#define WORD_COLOR		3
#define DMA_LEVEL		1

/* S(c, z) of records/list_sort.txt: texture 0 of this table, at z 200.0. */
static TEXTURE _textures[] = { { 16, 16, 0x4000, 0x0210 } };
#define SPRITE_Z		((FIXED)(200 * 65536))	/* 200.0 as a FIXED, 16.16 */
#define SPRITE_ATRB		0x00A8
#define SPRITE_SRCA		0x4000
#define SPRITE_SIZE		0x0210

typedef struct {
	int8_t count_before;		/* SynchCount right before slSynch */
	int8_t count_after;
	uint8_t vblank_ins;		/* during slSynch */
	uint16_t color_before;		/* table 3's CMDCOLR right before slSynch */
	uint16_t color_after;
	uint16_t end_after;		/* table 4's CMDCTRL */
} reading_t;

static reading_t _readings[TEST_FRAMES];

/* The V-blank-ins, counted by slIntFunction's function as the spec's run counted them (system.md: it is called in
 * every V-blank-in, slSynch or not). */
static volatile uint32_t _vblank_ins;

static void
_count_vblank_in(void)
{
	_vblank_ins++;
}

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return ((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + word];
}

/* Until SynchCount reaches count, a V-blank-in at a time (it only goes down between two slSynch). */
static void
_wait_count(int8_t count)
{
	while (*(volatile int8_t *)&SynchCount > count) {
	}
}

/* Until the V-blank-out after the last V-blank-in has run, and the transfer it started (if any) has ended. */
static void
_wait_vblank_out(void)
{
	const uint32_t out = _sgl_frame.vblank_outs;

	while (_sgl_frame.vblank_outs == out) {
	}
	scu_dma_level_wait(DMA_LEVEL);
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, _textures, TEST_FRAME_COUNT);
	slIntFunction(_count_vblank_in);
	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}

	for (uint32_t frame = 0; frame < TEST_FRAMES; frame++) {
		SPRITE sprite = { 0, 0, SPRITE_ATRB, (uint16_t)frame, SPRITE_SRCA, SPRITE_SIZE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		reading_t * const reading = &_readings[frame];

		slSetSprite(&sprite, SPRITE_Z);
		if ((frame == TEST_LATE_FIRST) || (frame == TEST_LATE_SECOND)) {
			_wait_count(TEST_LATE_COUNT);
		} else if ((frame == (TEST_LATE_FIRST + 2)) || (frame == (TEST_LATE_SECOND + 2))) {
			_wait_count(TEST_AFTER_COUNT);
			_wait_vblank_out();
		}

		reading->color_before = _word(TABLE_SPRITE, WORD_COLOR);
		reading->count_before = *(volatile int8_t *)&SynchCount;

		const uint32_t in = _vblank_ins;

		slSynch();
		scu_dma_level_wait(DMA_LEVEL);
		reading->vblank_ins = (uint8_t)(_vblank_ins - in);
		reading->count_after = *(volatile int8_t *)&SynchCount;
		reading->color_after = _word(TABLE_SPRITE, WORD_COLOR);
		reading->end_after = _word(TABLE_END, WORD_CTRL);
	}

	for (uint32_t frame = 0; frame < TEST_FRAMES; frame++) {
		const reading_t * const r = &_readings[frame];

		printf("LATE %u %d %d %u %04X %04X %04X\n", (unsigned)frame, (int)r->count_before, (int)r->count_after,
		    (unsigned)r->vblank_ins, (unsigned)r->color_before, (unsigned)r->color_after, (unsigned)r->end_after);
	}
	printf("done\n");

	while (true) {
		slSynch();
	}
}
