/**
 *    Name:         main.c
 *    Description:  SGL's CDC functions on libsgl (#935): the calls of spec/sgl/records/cdc.txt, in its order, each between
 *                  two marks, with what they returned and the drive's state after them. sdk/tests/sgl_cdc.py compares
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.1.1: a play's frames counted from the drive's own start of it)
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
/* The frames from a call to its status, and for a play from the drive's start of it: 60 of them are 75 sectors, the
 * record's. SHORT is before 60 sectors end, and PASS is a pass and a half of them. */
#define FRAMES			60
#define SHORT			20
#define PASS			100
/* The most frames waited for a play's seek: 5 s, past the 0.7 s of the longest one here. */
#define SEEK_FRAMES		300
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

/* Returns the frame address. */
static int32_t
status_print(uint32_t frames)
{
	CdcStat stat;

	wait(frames);
	(void)memset(&stat, FILL, sizeof(stat));

	const int32_t ret = CDC_GetCurStat(&stat);

	/* The record's fields, one after another. */
	say("status %ld %u %u %u %u %u %ld\n", (long)ret, stat.status, stat.report.flgrep, stat.report.ctladr,
	    stat.report.tno, stat.report.idx, (long)stat.report.fad);
	return stat.report.fad;
}

static void
init(int32_t flags, int32_t standby, int32_t ecc, int32_t retry)
{
	TEST_MARK();

	const int32_t ret = CDC_CdInit(flags, standby, ecc, retry);

	TEST_MARK();
	say("call %ld\n", (long)ret);
	status_print(FRAMES);
}

static void
seek(CdcPos position)
{
	TEST_MARK();

	const int32_t ret = CDC_CdSeek(&position);

	TEST_MARK();
	say("call %ld\n", (long)ret);
	status_print(FRAMES);
}

/* The drive takes a play and seeks to it first, a frame or most of a second by where it was: the record's emulator took
 * a step for any distance, and the console, which the native follows since cheviman/saturn-chevoz#284, does not. The
 * status is asked for from the frame after the call, as the one before the drive answers is the old play's. Returns the
 * frames left to wait. */
static uint32_t
play_wait(uint32_t frames)
{
	CdcStat stat;

	for (uint32_t i = 0; i < SEEK_FRAMES; i++) {
		wait(1);
		if ((CDC_GetCurStat(&stat) == 0) && (stat.status != CD_STATUS_BUSY) &&
		    (stat.status != CD_STATUS_SEEK)) {
			break;
		}
	}
	return (frames - 1);
}

static int32_t
play(CdcPos start, CdcPos end, uint8_t mode, uint32_t frames)
{
	CdcPly range = { .start = start, .end = end, .pmode = mode };

	TEST_MARK();

	const int32_t ret = CDC_CdPlay(&range);

	TEST_MARK();
	say("call %ld\n", (long)ret);
	return status_print(play_wait(frames));
}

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
	say("call %ld\n", (long)ret);
	status_print(1);
	for (uint32_t i = 0; i < TOC_LONGWORDS; i = (i == 3) ? 98 : (i + 1)) {
		say("toc %08lX\n", (unsigned long)_toc[i]);
	}

	const CdcPos from = FAD(_track_fad + FAD_FROM_TRACK);

	init(0, 0, 5, 15);
	init(0, 0, 0, 0);
	init(0, 0, 5, 15);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(2, 1), 0, FRAMES);
	status_print(FRAMES);
	seek((CdcPos)DFL);
	play((CdcPos)TNO(3, 1), (CdcPos)TNO(3, 1), 0, FRAMES);
	seek((CdcPos)TNO(2, 1));
	seek((CdcPos)FAD(FAD_SHIFT(600)));
	play(from, (CdcPos)FAD(FAD_SECTORS), 0, SHORT);
	status_print(FRAMES);
	play(from, (CdcPos)FAD(FAD_SECTORS), 15, SHORT);
	status_print(PASS);
	status_print(PASS);
	play(from, (CdcPos)FAD(FAD_SECTORS), 1, SHORT);
	status_print(2 * PASS);
	play(from, (CdcPos)DFL, 0, FRAMES);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(3, 1), 0, FRAMES);
	play((CdcPos)NOCHG, (CdcPos)NOCHG, 0, FRAMES);
	play((CdcPos)TNO(9, 1), (CdcPos)TNO(9, 1), 0, FRAMES);
	seek((CdcPos)END);
	init(1, 2, 3, 4);
	init(0, 291, 5, 15);
	play((CdcPos)TNO(2, 1), (CdcPos)TNO(3, 99), 128, FRAMES);
	play((CdcPos)TNO(3, 2), (CdcPos)TNO(3, 1), 127, FRAMES);

	/* The rejected play's state is the one of the play before it, by then at the record's place in track 2: from the
	 * disc's start that's over track 1, longer here. 150 sectors a second of data and 75 of audio. */
	const int32_t left = _track_fad - play((CdcPos)DFL, (CdcPos)DFL, 0, FRAMES);

	play((CdcPos)FAD(FAD_SHIFT(700)), (CdcPos)TNO(3, 1), 0,
	    ((left > 0) ? ((uint32_t)left * 60 / 150) : 0) + ((395 - 342) * 60 / 75));
	play((CdcPos)FAD(FAD_FAR), (CdcPos)FAD(FAD_FAR_SECTORS), 0, FRAMES);
	seek((CdcPos)FAD(FAD_FAR));
	seek((CdcPos)NOCHG);

	CdcStat stat;

	TEST_MARK();

	const int32_t last = CDC_GetCurStat(&stat);

	TEST_MARK();
	say("call %ld\n", (long)last);
	status_print(1);
	say("end\n");
	(void)fputs(_text, stdout);
	while (true) {
		slSynch();
	}
}
