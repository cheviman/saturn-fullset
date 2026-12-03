/**
 *    Name:         main.c
 *    Description:  A program outside Janus that calls abort(), linked with -specs=nosys.specs (#247): it says on the
 *                  Mednafen debug port that it reached abort, and would say it again if abort came back.
 *                  sdk/tests/nosys.py builds it with the toolchain alone, links it as SaturnRingLib links
 *                  (-m2 -nostartfiles, entry ___Start), and runs it on the native emulator, where abort ends in
 *                  nosys.specs' _exit: the master in its loop with the interrupt mask at 15.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdlib.h>

// The Mednafen debug port, a byte written there is captured by saturn_headless --mednafen-debug.
#define DEBUG_PORT	(*(volatile uint8_t *)0x22100001UL)

static void
_say(const char *text)
{
	while (*text != '\0') {
		DEBUG_PORT = (uint8_t)*text++;
	}
}

int
main(void)
{
	_say("before abort\n");

	abort();

	_say("after abort\n");

	return 0;
}
