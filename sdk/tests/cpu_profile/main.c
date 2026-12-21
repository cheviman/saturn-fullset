/**
 *    Name:         main.c
 *    Description:  The CPU profile disc (cheviman/saturn-chevoz#229 and #292): masks the interrupts and runs kernels
 *                  A, B and the thrash kernel forever on the master, counting its passes in VDP2 VRAM, for
 *                  sdk/tests/cpu_profile.py to profile a frame of it with the native emulator (cpu_profile_test.h).
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cpu_profile_test.h"

extern void cp_kernel_a(uint32_t iterations);
extern void cp_kernel_b(uint32_t iterations);
extern void cp_kernel_thrash(uint32_t passes);

// The level that masks every interrupt (SR's I3-I0, SH7604 manual 5.2, p. 84).
#define CP_MASK_ALL		15

void
main(void)
{
	volatile uint32_t *record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, CP_RECORD_OFFSET);

	// Nothing but the kernels and this loop runs on the master from here: no interrupt takes it elsewhere, so a
	// frame's profile holds only them.
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(CP_MASK_ALL);

	record[CP_W_CCR] = *(volatile uint8_t *)CP_CCR;
	record[CP_W_PASSES] = 0;
	record[CP_W_DONE] = CP_DONE;

	// The pass's write to VDP2 VRAM is also what keeps this loop from being an idle loop to an emulator: it writes.
	for (uint32_t passes = 1; ; passes++) {
		cp_kernel_a(CP_ITERATIONS);
		cp_kernel_b(CP_ITERATIONS);
		cp_kernel_thrash(CP_THRASH_PASSES);
		record[CP_W_PASSES] = passes;
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}
