/**
 *    Name:         scsp_dsp.c
 *    Description:  scsp_dsp_stop(): the SCSP's DSP left with no program (scsp.h, #973), for scsp_sound_init(),
 *                  scsp_init() and a program that takes a DSP program of its own out again.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    It was scsp_sound_init()'s own (scsp_sound.c, #106), and scsp_init() left the DSP running. In a file of its own:
 *    scsp_sound.o doesn't link without the driver's image (janus_sound_driver_m68k), which a program that calls
 *    scsp_init() doesn't have.
 */

#include <stdint.h>

#include <scsp.h>
#include <scu/map.h>

// The DSP's microprogram: 128 steps of 64 bits at $800-$BFF (ST-077-R2 p. 32), as 512 words.
#define SCSP_DSP_MPRO 0x800
#define SCSP_DSP_MPRO_WORDS (128 * 4)

void
scsp_dsp_stop(void)
{
	// The DSP doesn't stop with the 68000: it goes on running the program the BIOS left, and its ring buffer
	// is in sound RAM, where samples go. Measured (23-11-2026, BIOS 1.00a (U), the native emulator): the BIOS
	// leaves 100 steps of program and RBP at 0x30000, and between frames 400 and 600 65,375 bytes of
	// 0x30000-0x3FFFF changed; with the program cleared, none changed in 700 frames. A step of zeros writes
	// nothing (its MWT is 0: the emulator's _decodeDsp; ST-077-R2's text doesn't give the step's format).
	volatile uint16_t *const mpro = (volatile uint16_t *)SCSP(SCSP_DSP_MPRO);

	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		mpro[i] = 0;
	}
}
