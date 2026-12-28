/**
 *    Name:         main.c
 *    Description:  The SH-2 side of the copy's test (#1136): runs ring_test.c on the 68000 and says on the SCI
 *                  what it counted: "copy <cases> <wrong> <first> <control>", then "done".
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

#include "results.h"

// The 68000 program, put in this one by saturn_embed_m68k_program (sdk/cmake/saturn_m68k.cmake).
extern const uint8_t ring_test_m68k[];
extern const uint8_t ring_test_m68k_end[];

// Sound RAM as the SH-2 sees it, not cached, as libjanus's scsp-internal.h has it.
#define SOUND_RAM(address)	(0x25A00000UL + (address))

void
main(void)
{
	volatile uint16_t *const results = (volatile uint16_t *)SOUND_RAM(RESULTS_AT);

	smpc_smc_sndoff_call();

	const uint16_t *src = (const uint16_t *)ring_test_m68k;
	const uint16_t *const end = (const uint16_t *)ring_test_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);

	while (src < end) {
		*dst++ = *src++;
	}
	results[RESULT_DONE] = 0;

	smpc_smc_sndon_call();

	while (results[RESULT_DONE] != RESULTS_DONE) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	printf("copy %u %u %u %u\n", results[RESULT_CASES], results[RESULT_WRONG], results[RESULT_FIRST],
		results[RESULT_CONTROL]);
	printf("done\n");

	while (true) {
	}
}
