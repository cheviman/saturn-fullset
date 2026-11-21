/**
 *    Name:         main.c
 *    Description:  The SH-2 side of the 68000 test: stops the sound CPU, copies the 68000 program into sound
 *                  RAM and, unless it is the control, starts it with SMPC's SNDON.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built twice (CMakeLists.txt): with M68K_TEST_SNDON at 1, the 68000 runs and counts; at 0, the control,
 *    the same program and the same copy without SNDON, the 68000 stays stopped and the counter still.
 */

#include <janus.h>

// The 68000 program, put in this one by saturn_embed_m68k_program (sdk/cmake/saturn_m68k.cmake).
extern const uint8_t counter_m68k[];
extern const uint8_t counter_m68k_end[];

// Sound RAM as the SH-2 sees it: 0x05A00000, 512 KB (the emulator's bus, emu/src/system_bus/system_bus.cpp,
// window 0x05A00000-0x05AFFFFF with the mask 0x7FFFF), through the cache-through area 0x2xxxxxxx, as
// libjanus's map.h reaches the SCSP's registers at 0x25B00000 (SCSP()). libjanus has no macro for sound
// RAM itself.
#define SOUND_RAM(x)		(0x25A00000UL + (x))

#ifndef M68K_TEST_SNDON
#error "M68K_TEST_SNDON is set by CMakeLists.txt: 1 starts the 68000, 0 is the control"
#endif

void
main(void)
{
	// The 68000 stopped before its memory is written: whatever the BIOS left running there must not run
	// on half a copy, and the control must leave it stopped.
	smpc_smc_sndoff_call();

	//? In 16-bit words, the width of the 68000's own bus to sound RAM; whether the SH-2's byte and long
	//? writes reach sound RAM the same way is not checked here, so the copy doesn't depend on it. The
	//? link script ends the image on a word, so its size is even (m68k_counter.py checks).
	const uint16_t *src = (const uint16_t *)counter_m68k;
	const uint16_t *const end = (const uint16_t *)counter_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);

	while (src < end) {
		*dst++ = *src++;
	}

#if M68K_TEST_SNDON
	// The 68000 leaves reset, reads its stack pointer and program counter from sound RAM 0 and 4, and runs.
	smpc_smc_sndon_call();
#endif

	while (true) {
	}
}
