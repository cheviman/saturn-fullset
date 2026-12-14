/**
 *    Name:         main.c
 *    Description:  SYS_CheckTrack's and SYS_Exit's test (#561): one program, three discs (SGL_SYS_CASE): the check of
 *                  track 2, which the disc has as audio; the check of track 5, which it hasn't; SYS_Exit(0).
 *                  sdk/tests/sgl_sys.py reads the CD block's commands from the native's events between the two
 *                  marks and the line after the call over the SCI, against spec/sgl/system.md
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The marks are reads of the SCU's version register (SCU User's Manual: VER at 25FE00C8H), which no code of
 *    Janus's or libsgl's reads, as sgl_system's marks. SGL_SYS_CONTROL calls cd_block_cdda_track_cue() for track 5
 *    and returns, so the call that should leave for the CD player comes back.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sega_sys.h>
#include <sgl.h>

#ifndef SGL_SYS_CASE
#error "SGL_SYS_CASE is set by CMakeLists.txt: 1 track 2, 2 track 5, 3 SYS_Exit(0)"
#endif

/* system.md's runs: track 2 is on the disc (as audio), track 5 isn't; SYS_Exit with 0. */
#define TRACK_THERE		2
#define TRACK_ABSENT		5
#define EXIT_ARG		0

/* slInitSystem's TV_320x224: 0 (spec/sgl/system.md's tv bits; sgl_system's main.c names it so too, as libsgl's
 * headers leave SGL's mode macros out). */
#define TEST_TV_320X224		0x0000
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	printf("start\n");

	TEST_MARK();
#if SGL_SYS_CASE == 1
	SYS_CheckTrack(TRACK_THERE);
#elif SGL_SYS_CASE == 2
#ifdef SGL_SYS_CONTROL
	(void)cd_block_cdda_track_cue(TRACK_ABSENT);
#else
	SYS_CheckTrack(TRACK_ABSENT);
#endif
#else
	SYS_Exit(EXIT_ARG);
#endif
	TEST_MARK();
	printf("returned\n");

	while (true) {
		slSynch();
	}

	return 0;
}
