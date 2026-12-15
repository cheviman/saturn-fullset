/**
 *    Name:         main.c
 *    Description:  The SMEM test disc (#151): reads the SMPC's SMEM through INTBACK, writes its own bytes with
 *                  SETSMEM, reads them back through INTBACK, and leaves all three in VDP2 VRAM for
 *                  sdk/tests/smem_intback.py to read from the emulator's dump.
 *    Version:      0.1.0
 *    Created:      22-11-2026
 *    Modified:     22-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The program never calls input_init(), so Janus never sends its own INTBACK (its VBLANK-IN hook is a weak
 *    reference that only smpc_peripheral_init() links, libjanus/scu/bus/b/vdp/vdp_sync.c): the SMPC is this
 *    program's alone, and no peripheral phase can overwrite OREG12-15 before they are read.
 */

#include <janus.h>

#include "smem_test.h"

// INTBACK's parameters to acquire only the SMPC status (ST-169-R1 p.42, "Method for Acquiring Only SMPC
// Status"): IREG0 01H returns the elapsed time, cartridge and area codes, terminal status, SMEM, and reset
// button mode; IREG1 00H has PEN at 0, so no peripheral data follows and the command ends on its own; IREG2 is always F0H.
#define INTBACK_IREG0_STATUS	0x01
#define INTBACK_IREG1_NO_PERIPH	0x00
#define INTBACK_IREG2		0xF0

// OREG12-15 are SMEM 1-4 in INTBACK's result (ST-169-R1 p.41).
#define OREG_SMEM1		12
#define SMEM_BYTES		4	/* the SMPC's 4-byte battery-backed memory (ST-169-R1 p.44) */
#define OREG_ECHO		31	/* OREG31: the command code, every command's result (Table 2.2) */

#define RECORD			((volatile uint16_t *)(VDP2_VRAM_ADDR(0, 0) + SMEM_TEST_RECORD_OFFSET))

// Commands go out after VBLANK-OUT: the SMPC runs its own tasks for 300 us from VBLANK-IN, and no command may
// be issued then (ST-169-R1 p.17, "Command Issue Timing"). VBLANK-OUT is the whole blanking period later.
static void
_command_window_wait(void)
{
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

// SF to 1 first, then the parameters, then the command, then wait for SF to fall (ST-169-R1 section 2.2, as
// Janus's smpc_smc_hold does, #792): the result parameters are set when SF is 0 again, and the lock is kept until they
// are read, so no other command can begin and overwrite them (#757).
static uint8_t
_intback_status(uint8_t smem[SMEM_BYTES])
{
	static const uint8_t iregs[] = { INTBACK_IREG0_STATUS, INTBACK_IREG1_NO_PERIPH, INTBACK_IREG2 };

	_command_window_wait();
	const bool held = smpc_smc_hold(SMPC_SMC_INTBACK, iregs, sizeof(iregs));
	smpc_smc_wait();

	for (uint32_t i = 0; i < SMEM_BYTES; i++) {
		smem[i] = MEMORY_READ(8, OREG(OREG_SMEM1 + i));
	}

	const uint8_t echo = MEMORY_READ(8, OREG(OREG_ECHO));

	smpc_smc_release(held);

	return echo;
}

// SETSMEM: IREG0-3 are SMEM 1-4, all four set at once (ST-169-R1 p.44).
static uint8_t
_setsmem(const uint8_t smem[SMEM_BYTES])
{
	_command_window_wait();
	const bool held = smpc_smc_hold(SMPC_SMC_SETSMEM, smem, SMEM_BYTES);
	smpc_smc_wait();

	const uint8_t echo = MEMORY_READ(8, OREG(OREG_ECHO));

	smpc_smc_release(held);

	return echo;
}

static uint16_t
_pair(uint8_t hi, uint8_t lo)
{
	return (uint16_t)((hi << 8) | lo);
}

void
main(void)
{
	static const uint8_t set[SMEM_BYTES] = {
		SMEM_TEST_SET0, SMEM_TEST_SET1, SMEM_TEST_SET2, SMEM_TEST_SET3
	};
	uint8_t before[SMEM_BYTES];
	uint8_t after[SMEM_BYTES];

	// The display on, or VBLANK-OUT never comes: TVSTAT's VBLANK bit is only valid with TVMD's DISP at 1, and
	// with DISP at 0 it always reads 1 (ST-058-R2, TVSTAT 180004H, as system_bus.cpp's TVSTAT read quotes it).
	// Janus starts with DISP at 0 and sets it from its shadow registers at vdp2_sync().
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	const uint8_t echo_first = _intback_status(before);
	const uint8_t echo_set = _setsmem(set);
	const uint8_t echo_second = _intback_status(after);

	RECORD[0] = _pair(before[0], before[1]);
	RECORD[1] = _pair(before[2], before[3]);
	RECORD[2] = _pair(echo_first, echo_set);
	RECORD[3] = _pair(after[0], after[1]);
	RECORD[4] = _pair(after[2], after[3]);
	RECORD[5] = _pair(echo_second, 0);
	RECORD[6] = (uint16_t)(SMEM_TEST_DONE >> 16);
	RECORD[7] = (uint16_t)(SMEM_TEST_DONE & 0xFFFF);

	while (true) {
	}
}
