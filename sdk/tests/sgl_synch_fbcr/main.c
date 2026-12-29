/**
 *    Name:         main.c
 *    Description:  The programs of spec/sgl/records/synch_fbcr.txt's head made again on libsgl (#1206), one disc a
 *                  run, which sgl_synch_fbcr.py runs on the native to compare FBCR's writes with the record; and the
 *                  disc that shows a list longer than a field cut or whole (CUT), and the one that goes from the
 *                  1-cycle mode to the dynamic frame with such a list being drawn (HANG)
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    As the record's: slInitSystem(TEST_TV, NULL, ARG_N), 8 slSynch (none with TEST_START_AT_ONCE), what is done before
 *    frame 0, then the frames k, each the change of frame k if it has one, the load (that many slSetSprite of a polygon
 *    of the whole screen at 300.0), one slSetSprite at 200.0, a wait for as many V-blank-ins as the frame is late, and
 *    slSynch. Two reads of the SCU's VER in a row mark frame 0 in the native's events. "end" goes after the last frame.
 *
 *    CUT: the third argument is 2 and every frame's list takes the VDP1 more than one field and less than two: CUT_LOAD
 *    red polygons of the whole screen, and then a green one in the middle, the last drawn. A list cut at a field's
 *    change has no green.
 *
 *    HANG: slDynamicFrame(ON) right after the slSynch that sent a list longer than a field, with SynchConst 1, where
 *    the call reads EDSR's CEF still at 1 (SGL waits for ever there). libsgl's slSynch returns some 2400 cycles after
 *    the V-blank-out, when CEF already reads 0 and the call takes the other path, so the disc does what the call does
 *    with CEF at 1: the frame's rules of the dynamic frame and no write. Then HANG_FRAMES slSynch and "end".
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#include "sgl_internal.h"

/* The loads and the late frames of the record's runs (its head). */
#define LOAD_NONE		0
#define LOAD_M			1
#define LOAD_H			2
#define LOAD_12_012		3

#define LATE_NONE		0
#define LATE_M			1
#define LATE_X			2
#define LATE_ONE		3

/* What a run does before frame 0 or in one of its frames. */
#define DO_NONE			0
#define DO_CONST		1	/* SynchConst = the value */
#define DO_COUNT		2	/* SynchCount = the value */
#define DO_ON			3	/* slDynamicFrame(ON) */
#define DO_OFF			4	/* slDynamicFrame(OFF) */
#define DO_ON_OFF		5	/* both, in that order */

#define SLSYNCH_BEFORE		8
#define HANG_LOAD		40	/* polygons: 8 to 9 fields of the VDP1 (the record's head) */
#define HANG_FRAMES		3

#ifndef HANG
#define HANG			0
#endif

#define LOAD_Z			((FIXED)(300 * 65536))
#define SPRITE_Z		((FIXED)(200 * 65536))

#ifndef CUT_LOAD
#define CUT_LOAD		0
#endif
#define COLOR_RED		0x801F
#define COLOR_GREEN		0x83E0

static void
_polygon(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color, FIXED z)
{
	SPRITE polygon = { 0x0004, 0, 0x00C0, color, 0, 0, x0, y0, x1, y0, x1, y1, x0, y1, 0, 0 };

	slSetSprite(&polygon, z);
}

static void
_load(uint32_t polygons, uint16_t color)
{
	for (uint32_t i = 0; i < polygons; i++) {
		_polygon(-160, -112, 159, 111, color, LOAD_Z);
	}
}

#if CUT_LOAD == 0 && HANG == 0
static void
_wait_vblank_ins(uint32_t fields)
{
	for (uint32_t i = 0; i < fields; i++) {
		while (vdp2_tvmd_vblank_in()) {
		}
		while (!vdp2_tvmd_vblank_in()) {
		}
	}
}

static void
_do(uint32_t what, int32_t value)
{
	switch (what) {
	case DO_CONST:
		SynchConst = (uint8_t)value;
		break;
	case DO_COUNT:
		SynchCount = (int8_t)value;
		break;
	case DO_ON:
		slDynamicFrame(ON);
		break;
	case DO_OFF:
		slDynamicFrame(OFF);
		break;
	case DO_ON_OFF:
		slDynamicFrame(ON);
		slDynamicFrame(OFF);
		break;
	default:
		break;
	}
}

static uint32_t
_load_of(uint32_t frame)
{
	switch (TEST_LOAD) {
	case LOAD_M:
		switch (frame % 20) {
		case 4:
			return 6;
		case 8:
			return 12;
		case 12:
			return 24;
		case 16:
			return 40;
		default:
			return 0;
		}
	case LOAD_H:
		return (frame == 10) ? 40 : 0;
	case LOAD_12_012:
		return (frame <= 2) ? 12 : 0;
	default:
		return 0;
	}
}

static uint32_t
_late_of(uint32_t frame)
{
	switch (TEST_LATE) {
	case LATE_M:
		switch (frame % 30) {
		case 4:
			return 1;
		case 8:
			return 2;
		case 12:
			return 3;
		case 17:
			return 5;
		case 23:
			return 9;
		default:
			return 0;
		}
	case LATE_X:
		switch (frame % 12) {
		case 3:
			return 5;
		case 6:
			return 9;
		case 9:
			return 12;
		default:
			return 0;
		}
	case LATE_ONE:
		return (frame == 1) ? 3 : 0;
	default:
		return 0;
	}
}
#endif /* CUT_LOAD == 0 && HANG == 0 */

int
main(void)
{
#if CUT_LOAD != 0
	slInitSystem(TEST_TV, NULL, ARG_N);
	slTVOn();

	while (true) {
		_load(CUT_LOAD, COLOR_RED);
		_polygon(-32, -32, 31, 31, COLOR_GREEN, SPRITE_Z);
		slSynch();
	}
#elif HANG != 0
	slInitSystem(TEST_TV, NULL, ARG_N);
	/* The events' mark, as frame 0's */
	(void)MEMORY_READ(32, SCU(VER));
	(void)MEMORY_READ(32, SCU(VER));
	_load(HANG_LOAD, COLOR_RED);
	slSynch();

	/* What slDynamicFrame(ON) does where it reads CEF at 1 */
	_sgl_frame.change = VDP_FRAME_CHANGE_DRAWN;
	_sgl_frame.late = VDP_FRAME_LATE_KEPT;

	for (uint32_t i = 0; i < HANG_FRAMES; i++) {
		slSynch();
	}
	printf("end\n");

	while (true) {
	}
#else
	slInitSystem(TEST_TV, NULL, ARG_N);

	if (TEST_START_AT_ONCE) {
		/* The record's slInitSystem returns at a V-blank-out, so frame 0 has a whole field before the next one;
		 * libsgl's returns anywhere in the field */
		_wait_vblank_ins(1);
		while (vdp2_tvmd_vblank_in()) {
		}
		/* That V-blank-out took one from the count, which the record's call returns with at SynchConst - 1 */
		SynchCount = (int8_t)(SynchConst - 1);
	} else {
		for (uint32_t i = 0; i < SLSYNCH_BEFORE; i++) {
			slSynch();
		}
	}
	_wait_vblank_ins(TEST_WAIT_BEFORE);
	_do(BEFORE_DO, BEFORE_VALUE);

	/* Frame 0's mark in the native's events: two reads in a row */
	(void)MEMORY_READ(32, SCU(VER));
	(void)MEMORY_READ(32, SCU(VER));

	for (uint32_t frame = 0; frame < TEST_FRAMES; frame++) {
		if (frame == AT_FRAME) {
			_do(AT_DO, AT_VALUE);
		}
		_load(_load_of(frame), 0x801F);

		SPRITE sprite = { 0, 0, 0x00A8, (uint16_t)(0x100 + frame), 0x4000, 0x0210, 11, 12, 13, 14, 15, 16, 17, 18,
		    19, 0 };

		slSetSprite(&sprite, SPRITE_Z);
		_wait_vblank_ins(_late_of(frame));
		slSynch();
	}

	printf("end\n");

	while (true) {
	}
#endif /* CUT_LOAD != 0 */
}
