/**
 *    Name:         main.c
 *    Description:  SGL's CDC functions on libsgl (#935): the calls of spec/sgl/records/cdc.txt, in its order, each between
 *                  two marks, with what they returned and the drive's state after them; with STATES_DISC, the plays and
 *                  seeks of spec/sgl/records/cdc_states.txt, with the states each goes through. sdk/tests/sgl_cdc.py
 *                  compares both
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.2.0: the record's waits from the call, as it was measured on the console's drive, and the
 *                  disc of the states, #1109)
 *    Author:       Sebastian Toyos
 *
 *    The marks are reads of the SCU's version register (SCU User's Manual: VER at 25FE00C8H), as sgl_smpc's. A control
 *    (CONTROL_<name>) replaces one function by nothing: its lines must differ then.
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>
#include <sega_cdc.h>

#ifdef CONTROL_CDC_CdInit
#define CDC_CdInit(a, b, c, d)	((void)(a), (void)(b), (void)(c), (void)(d), 0)
#endif
#ifdef CONTROL_CDC_CdPlay
#define CDC_CdPlay(p)		((void)(p), 0)
#endif
#ifdef CONTROL_CDC_CdSeek
#define CDC_CdSeek(p)		((void)(p), 0)
#endif
#ifdef CONTROL_CDC_TgetToc
#define CDC_TgetToc(t)		((void)(t), 0)
#endif

#define TEST_TV_320X224		0x0000
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))
#define FILL			0x5A
#define TOC_LONGWORDS		104
#define TEXT_SIZE		4096
/* The frames from a call to its status, the record's program's (cdc.txt's header): FRAMES after most calls, 60 of a play
 * being 75 sectors; HALF after the first two CDC_CdInit and the seek that stops the drive; SHORT before 60 sectors end,
 * and PASS a pass and a half of them. */
#define FRAMES			60
#define HALF			30
#define SHORT			20
#define PASS			100
/* The most frames waited for a drive to get somewhere: 10 s, past the longest wait here, about 3 s of data track. */
#define WAIT_FRAMES		600
/* The play from the disc's start reads track 1 first, which is the program and so longer here than on the record's disc:
 * it waits for track 2 and then these frames, 42 sectors at 75 a second, to be where the record's was (FAD 384). */
#define TRACK_2_FRAMES		34
/* Track 2's index 1 plus 10 and 60 sectors from it, the record's; and places past the disc's end. */
#define FAD_FROM_TRACK		10
#define FAD_SECTORS		60
#define FAD_FAR			75000
#define FAD_FAR_SECTORS		70000
#define FAD_SHIFT(fad)		(_track_fad + ((fad) - 342))

#define DFL			{ .ptype = CDC_PTYPE_DFL }
#define END			{ .ptype = CDC_PTYPE_END }
#define NOCHG			{ .ptype = CDC_PTYPE_NOCHG }
#define FAD(f)			{ .ptype = CDC_PTYPE_FAD, .pbody.fad = (f) }
#define TNO(t, i)		{ .ptype = CDC_PTYPE_TNO, .pbody.trkidx = { .tno = (t), .idx = (i) } }

static uint32_t _toc[TOC_LONGWORDS];
static int32_t _track_fad;
static char _text[TEXT_SIZE];
static int _text_length;

/* The lines are kept and sent at the end: the SCI's characters would take the frames of a play. */
static void
say(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	_text_length += vsnprintf(&_text[_text_length], sizeof(_text) - (size_t)_text_length, format, args);
	va_end(args);
}

static void
wait(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		slSynch();
	}
}

#ifndef STATES_DISC
static void
status_print(uint32_t frames)
{
	CdcStat stat;

	wait(frames);
	(void)memset(&stat, FILL, sizeof(stat));

	const int32_t ret = CDC_GetCurStat(&stat);

	/* The record's fields, one after another. */
	say("status %ld %u %u %u %u %u %ld\n", (long)ret, stat.status, stat.report.flgrep, stat.report.ctladr,
	    stat.report.tno, stat.report.idx, (long)stat.report.fad);
}

static void
init(int32_t flags, int32_t standby, int32_t ecc, int32_t retry, uint32_t frames)
{
	TEST_MARK();

	const int32_t ret = CDC_CdInit(flags, standby, ecc, retry);

	TEST_MARK();
	say("call %ld\n", (long)ret);
	status_print(frames);
}

static void
seek(CdcPos position, uint32_t frames)
{
	TEST_MARK();

	const int32_t ret = CDC_CdSeek(&position);

	TEST_MARK();
	say("call %ld\n", (long)ret);
	status_print(frames);
}

static void
play_call(CdcPos start, CdcPos end, uint8_t mode)
{
	CdcPly range = { .start = start, .end = end, .pmode = mode };

	TEST_MARK();

	const int32_t ret = CDC_CdPlay(&range);

	TEST_MARK();
	say("call %ld\n", (long)ret);
}

static void
play(CdcPos start, CdcPos end, uint8_t mode, uint32_t frames)
{
	play_call(start, end, mode);
	status_print(frames);
}

static void
play_from_disc_start(void)
{
	CdcStat stat;

	play_call((CdcPos)DFL, (CdcPos)DFL, 0);
	for (uint32_t i = 0; i < WAIT_FRAMES; i++) {
		wait(1);
		if ((CDC_GetCurStat(&stat) == 0) && (stat.report.tno == 2) && (stat.report.idx == 1)) {
			break;
		}
	}
	status_print(TRACK_2_FRAMES);
}

static void
calls_run(void)
{
	const CdcPos from = FAD(_track_fad + FAD_FROM_TRACK);

	init(0, 0, 5, 15, HALF);
	init(0, 0, 0, 0, HALF);
	init(0, 0, 5, 15, FRAMES);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(2, 1), 0, FRAMES);
	status_print(FRAMES);
	seek((CdcPos)DFL, HALF);
	play((CdcPos)TNO(3, 1), (CdcPos)TNO(3, 1), 0, FRAMES);
	seek((CdcPos)TNO(2, 1), FRAMES);
	seek((CdcPos)FAD(FAD_SHIFT(600)), FRAMES);
	play(from, (CdcPos)FAD(FAD_SECTORS), 0, SHORT);
	status_print(PASS);
	play(from, (CdcPos)FAD(FAD_SECTORS), 15, SHORT);
	status_print(PASS);
	status_print(PASS);
	play(from, (CdcPos)FAD(FAD_SECTORS), 1, SHORT);
	status_print(2 * PASS);
	play(from, (CdcPos)DFL, 0, FRAMES);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(3, 1), 0, FRAMES);
	play((CdcPos)NOCHG, (CdcPos)NOCHG, 0, FRAMES);
	play((CdcPos)TNO(9, 1), (CdcPos)TNO(9, 1), 0, FRAMES);
	seek((CdcPos)END, FRAMES);
	init(1, 2, 3, 4, FRAMES);
	init(0, 291, 5, 15, FRAMES);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(3, 99), 128, FRAMES);
	play((CdcPos)TNO(3, 2), (CdcPos)TNO(3, 1), 127, FRAMES);
	play_from_disc_start();
	/* Rejected: its state is the one of the play before it, a second further on in track 2. */
	play((CdcPos)FAD(FAD_SHIFT(700)), (CdcPos)TNO(3, 1), 0, FRAMES);
	play((CdcPos)FAD(FAD_FAR), (CdcPos)FAD(FAD_FAR_SECTORS), 0, FRAMES);
	seek((CdcPos)FAD(FAD_FAR), FRAMES);
	seek((CdcPos)NOCHG, FRAMES);

	CdcStat stat;

	TEST_MARK();

	const int32_t last = CDC_GetCurStat(&stat);

	TEST_MARK();
	say("call %ld\n", (long)last);
	status_print(1);
}
#else
/* The states' record's (cdc_states.txt): the most lines of a call, the V-blank-ins it may take, and where track 2 was on
 * its disc. Bit 7 of flgrep and BUSY reports are left out, as there. */
#define STATES_LINES		10
#define STATES_VBLANKS		900
#define STATES_TRACK_2		341
#define FLGREP_MASK		0x7F

static volatile uint32_t _vblanks;

static void
vblank_count(void)
{
	_vblanks++;
}

/* Each call is made from the pause of a seek to track 2 index 1. */
static void
rest(void)
{
	CdcPos position = TNO(2, 1);
	CdcStat stat;

	(void)CDC_CdSeek(&position);
	for (uint32_t i = 0; i < WAIT_FRAMES; i++) {
		wait(1);
		if ((CDC_GetCurStat(&stat) == 0) && (stat.status == CD_STATUS_PAUSE) && (stat.report.tno == 2) &&
		    (stat.report.idx == 1)) {
			break;
		}
	}
}

/* A line for each report that differs from the one before in status, flgrep, ctladr, tno or idx, until a pause that
 * comes after another state, STATES_LINES lines or STATES_VBLANKS V-blank-ins. */
static void
states(int32_t ret)
{
	CdcStat stat;
	CdcStat last = { .status = 0 };
	uint32_t lines = 0;
	bool moved = false;

	say("call %ld\n", (long)ret);
	_vblanks = 0;
	while (_vblanks < STATES_VBLANKS) {
		if ((CDC_GetCurStat(&stat) != 0) || (stat.status == CD_STATUS_BUSY)) {
			continue;
		}
		stat.report.flgrep &= FLGREP_MASK;
		if ((lines != 0) && (stat.status == last.status) && (stat.report.flgrep == last.report.flgrep) &&
		    (stat.report.ctladr == last.report.ctladr) && (stat.report.tno == last.report.tno) &&
		    (stat.report.idx == last.report.idx)) {
			continue;
		}
		last = stat;
		say("state %u %X %02X %X %u %ld\n", stat.status, stat.report.flgrep, stat.report.ctladr, stat.report.tno,
		    stat.report.idx, (long)stat.report.fad);
		lines++;
		if (stat.status != CD_STATUS_PAUSE) {
			moved = true;
		} else if (moved) {
			break;
		}
		if (lines == STATES_LINES) {
			say("state ...\n");
			break;
		}
	}
}

static void
states_play(CdcPos start, CdcPos end, uint8_t mode)
{
	CdcPly range = { .start = start, .end = end, .pmode = mode };

	rest();
	states(CDC_CdPlay(&range));
}

static void
states_seek(CdcPos position)
{
	rest();
	states(CDC_CdSeek(&position));
}

static void
states_run(void)
{
	/* Addresses are the record's, counted from track 2; track 3 is the TOC's third longword. */
	const int32_t shift = _track_fad - STATES_TRACK_2;
	const int32_t track_3 = (int32_t)(_toc[2] & 0x00FFFFFFUL);
	const CdcPos from = FAD(_track_fad + FAD_FROM_TRACK);

	say("tracks %ld %ld\n", (long)_track_fad, (long)track_3);
	slIntFunction(vblank_count);
	states_play((CdcPos)TNO(2, 1), (CdcPos)TNO(2, 1), 0);
	states_play((CdcPos)TNO(3, 1), (CdcPos)TNO(3, 1), 0);
	states_play((CdcPos)TNO(2, 1), (CdcPos)TNO(3, 1), 0);
	states_play(from, (CdcPos)FAD(FAD_SECTORS), 0);
	states_play(from, (CdcPos)FAD(FAD_SECTORS), 1);
	states_play(from, (CdcPos)FAD(FAD_SECTORS), 15);
	states_play((CdcPos)FAD(700 + shift), (CdcPos)TNO(3, 1), 0);
	states_seek((CdcPos)FAD(600 + shift));
	states_seek((CdcPos)TNO(3, 1));
	states_seek((CdcPos)FAD(track_3 - 1));
}
#endif

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	wait(1);
	(void)fputs("start\n", stdout);
	(void)memset(_toc, FILL, sizeof(_toc));
	TEST_MARK();

	const int32_t ret = CDC_TgetToc(_toc);

	TEST_MARK();
	/* A longword of the TOC is the control and address byte and 24 bits of frame address. */
	_track_fad = (int32_t)(_toc[1] & 0x00FFFFFFUL);
#ifndef STATES_DISC
	say("call %ld\n", (long)ret);
	status_print(1);
	for (uint32_t i = 0; i < TOC_LONGWORDS; i = (i == 3) ? 98 : (i + 1)) {
		say("toc %08lX\n", (unsigned long)_toc[i]);
	}
	calls_run();
#else
	(void)ret;
	states_run();
#endif
	say("end\n");
	(void)fputs(_text, stdout);
	while (true) {
		slSynch();
	}
}
