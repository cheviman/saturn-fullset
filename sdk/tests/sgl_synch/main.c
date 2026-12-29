/**
 *    Name:         main.c
 *    Description:  libsgl's slSynch with a late frame (#550): the program of spec/sgl/records/synch_late.txt's head,
 *                  one disc a run, which sgl_synch.py runs on the native and compares with the record
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    As the record's: slInitSystem(TV_320x224, NULL, SYNCH_CONST), slIntFunction with a function that counts the
 *    V-blank-ins, then the frames 0 to 88, each a slSetSprite whose color is 100H plus the frame's number and a
 *    slSynch. Every 15 frames from 10 the frame is late: between its slSetSprite and its slSynch the program waits for
 *    LATE_INS V-blank-ins, and with LATE_LINE for line 60 of the display. After the late slSynch, one of the record's
 *    six cases (CASES, the run's order). A line, "M", goes for each of the record's: the frame, the moment (s after
 *    slSynch, c when table 3 changes during the wait, h after it), SynchCount, the V-blank-ins, the V-blank-outs of the
 *    wait, table 3's CMDCTRL and CMDCOLR. They are kept and printed at the end, since printing takes V-blanks.
 *
 *    The V-blank-outs are the frame's (_sgl_frame.vblank_outs), and after a slSynch that waited the record's program
 *    also counts the one it returned at in the cases that wait at once (1, 3 and 4): its V-blank-ins in run f1 show
 *    it, the blank not having ended when the wait began.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#include "sgl_internal.h"

#define TEST_TV_320X224		0x0000
#define TEST_FRAME_LAST		88
#define TEST_LATE_FIRST		10
#define TEST_LATE_EVERY		15
#define TEST_SHOWN_AFTER	3		/* the frames the record lists after a late one */
/* "A wait for V-blank-outs ends 60 lines after the last one", and line 60 of a run's late frame. */
#define TEST_LINE		60
#define TEST_LINES_SHOWN	224
#define TEST_COLOR		0x100
#define TEST_MARKS		128

#define TABLE_WORDS		16
#define TABLE_SPRITE		3
#define WORD_CTRL		0
#define WORD_COLOR		3
#define DMA_LEVEL		1

/* The record's sprite, whose color is the frame's number: { 0, 0, 0x00A8, 0x100 + k, 0x4000, 0x0210, 11 to 19, 0 }
 * at z 200.0. */
#define SPRITE_Z		((FIXED)(200 * 65536))
#define SPRITE_ATRB		0x00A8
#define SPRITE_SRCA		0x4000
#define SPRITE_SIZE		0x0210

typedef struct {
	uint8_t frame;
	char moment;
	int8_t count;
	uint8_t outs;
	uint16_t ins;
	uint16_t ctrl;
	uint16_t color;
} mark_t;

static mark_t _marks[TEST_MARKS];
static uint32_t _mark_count;

/* The V-blank-ins, counted by slIntFunction's function as the record's program counted them. */
static volatile uint32_t _vblank_ins;

static const uint8_t _cases[] = { CASES };

static void
_count_vblank_in(void)
{
	_vblank_ins++;
}

static uint16_t
_word(uint32_t word)
{
	scu_dma_level_wait(DMA_LEVEL);

	return ((volatile uint16_t *)VDP1_VRAM(0))[TABLE_SPRITE * TABLE_WORDS + word];
}

static void
_mark(uint32_t frame, char moment, uint32_t outs)
{
	if (_mark_count == TEST_MARKS) {
		return;
	}

	_marks[_mark_count++] = (mark_t){
		.frame = (uint8_t)frame,
		.moment = moment,
		.count = *(volatile int8_t *)&SynchCount,
		.outs = (uint8_t)outs,
		.ins = (uint16_t)_vblank_ins,
		.ctrl = _word(WORD_CTRL),
		.color = _word(WORD_COLOR)
	};
}

/* Until line 60 of the display: out of the V blank first. */
static void
_wait_line(void)
{
	do {
		vdp2_tvmd_extern_latch();
	} while (vdp2_tvmd_vblank_in() || (vdp2_tvmd_vcount_get() < TEST_LINE) ||
	    (vdp2_tvmd_vcount_get() >= TEST_LINES_SHOWN));
}

/* A wait for outs V-blank-outs, or with in for the next V-blank-in, seen of the V-blank-outs counted already. Table 3
 * changing after a V-blank-out is a line of the record's. */
static void
_wait(uint32_t frame, bool in, uint32_t outs, uint32_t seen)
{
	const uint32_t in_target = _vblank_ins + 1;
	uint32_t last = _sgl_frame.vblank_outs;
	uint16_t color = _word(WORD_COLOR);

	while (in ? (_vblank_ins < in_target) : (seen < outs)) {
		if (_sgl_frame.vblank_outs != last) {
			last++;

			const uint16_t now = _word(WORD_COLOR);

			if (now != color) {
				color = now;
				_mark(frame, 'c', seen);
			}
			seen++;
		}
	}

	if (!in) {
		_wait_line();
	}
	_mark(frame, 'h', seen);
}

static bool
_listed(uint32_t frame)
{
	for (uint32_t late = TEST_LATE_FIRST; late < TEST_FRAME_LAST; late += TEST_LATE_EVERY) {
		if (((frame + 1) >= late) && (frame <= (late + TEST_SHOWN_AFTER))) {
			return true;
		}
	}

	return false;
}

static void
_sprite_set(uint32_t frame)
{
	SPRITE sprite = { 0, 0, SPRITE_ATRB, (uint16_t)(TEST_COLOR + frame), SPRITE_SRCA, SPRITE_SIZE, 11, 12, 13, 14, 15,
	    16, 17, 18, 19, 0 };

	slSetSprite(&sprite, SPRITE_Z);
}

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, SYNCH_CONST);
	/* In the active display, so that the first V-blank counted is a V-blank-in, with the count the frame starts at,
	 * whatever slInitSystem left the V-blanks at. */
	_wait_line();
	SynchCount = SYNCH_CONST - 1;
	slIntFunction(_count_vblank_in);

	bool drawn = false;

	for (uint32_t frame = 0; frame <= TEST_FRAME_LAST; frame++) {
		const bool late = (frame >= TEST_LATE_FIRST) && (((frame - TEST_LATE_FIRST) % TEST_LATE_EVERY) == 0);

		if (!drawn) {
			_sprite_set(frame);
		}
		drawn = false;

		if (late) {
			const uint32_t target = _vblank_ins + LATE_INS;

			while (_vblank_ins < target) {
			}
			if (LATE_LINE) {
				_wait_line();
			}
		}

		const bool waits = (*(volatile int8_t *)&SynchCount >= 0);

		slSynch();

		if (_listed(frame)) {
			_mark(frame, 's', 0);
		}

		if (!late) {
			continue;
		}

		const uint8_t run_case = _cases[(frame - TEST_LATE_FIRST) / TEST_LATE_EVERY];

		if (run_case == 0) {
			continue;
		}
		if ((run_case == 2) || (run_case == 5)) {
			_sprite_set(frame + 1);
			drawn = true;
		}
		_wait(frame, run_case == 3, ((run_case == 4) || (run_case == 5)) ? 2 : 1,
		    (waits && !drawn) ? 1 : 0);
	}

	for (uint32_t i = 0; i < _mark_count; i++) {
		const mark_t * const m = &_marks[i];

		printf("M %u %c %d %u %u %04X %04X\n", (unsigned)m->frame, m->moment, (int)m->count, (unsigned)m->ins,
		    (unsigned)m->outs, (unsigned)m->ctrl, (unsigned)m->color);
	}
	printf("end\n");

	while (true) {
		slSynch();
	}
}
