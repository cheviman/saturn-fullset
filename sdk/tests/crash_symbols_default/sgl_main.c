/**
 *    Name:         sgl_main.c
 *    Description:  The program on the SGL face crash_symbols_default.py builds under Ninja Multi-Config (#433): it
 *                  only has to link against libsgl, its start file and libjanus of each configuration.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <sgl.h>

/* slInitSystem's first argument for TV_320x224, system.md's m224 run (spec/sgl/system.md): the value
 * sdk/tests/sgl_system's TEST_TV_320X224 passes for that run. */
#define SGL_PLAIN_TV_320X224	0x0000
/* m224's third argument (system.md). */
#define SGL_PLAIN_FRAMES	1

int
main(void)
{
	slInitSystem(SGL_PLAIN_TV_320X224, NULL, SGL_PLAIN_FRAMES);

	for (;;) {
		slSynch();
	}
}
