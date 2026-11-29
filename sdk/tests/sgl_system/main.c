/**
 *    Name:         main.c
 *    Description:  libsgl's base state against spec/sgl/system.md (#18, #255): the records' control program,
 *                  slInitSystem, 8 frames, then slSynch in a loop, with nothing called; sgl_system.py dumps the
 *                  chips at frame 1200 and compares them with system.md's state for the disc's mode.
 *    Version:      0.2.0
 *    Created:      28-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    SGL_SYSTEM_TV is the mode (CMakeLists.txt builds one disc per mode system.md measured). The modes other
 *    than TV_320x224 pass a table of 100 zeroed TEXTUREs, as system.md's runs m240tex, m256 and m704 do.
 *    SGL_SYSTEM_PRE stops the program at main, before slInitSystem: system.md's run pre224 (#269).
 */

#include <stdint.h>

#include <janus.h>

#include <sgl.h>

#ifndef SGL_SYSTEM_TV
#error "SGL_SYSTEM_TV is set by CMakeLists.txt: the mode of slInitSystem's first argument"
#endif

/* The runs' arguments (system.md): 100 textures, a frame count of 1, 8 frames before the loop. */
#define TEST_TEXTURES		100
#define TEST_FRAMES		1
#define TEST_WARM_UP		8
#define TEST_TV_320X224		0x0000

/* Four-aligned: SGL reads the table 32 bits at a time (system.md, "The texture table"). */
static TEXTURE _textures[TEST_TEXTURES] __aligned(4);

int
main(void)
{
#ifdef SGL_SYSTEM_PRE
	/* system.md's run pre224: stopped before slInitSystem, every interrupt still masked as SGL's start leaves them
	 * (sgl_start.sx), so its dump holds what the BIOS and libsgl's start left when main started (#269). */
	while (true) {
	}
#endif

	slInitSystem(SGL_SYSTEM_TV, (SGL_SYSTEM_TV == TEST_TV_320X224) ? NULL : _textures, TEST_FRAMES);

	for (uint32_t i = 0; i < TEST_WARM_UP; i++) {
		slSynch();
	}

	while (true) {
		slSynch();
	}

	return 0;
}
