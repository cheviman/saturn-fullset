/**
 *    Name:         main.c
 *    Description:  The cartridge code test disc (#156): reads OREG8 through INTBACK and the byte of the
 *                  cartridge's ID register on the A-bus, and leaves both in VDP2 VRAM for
 *                  sdk/tests/cart_intback.py to read from the emulator's dump.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The program never calls input_init(), so Janus never sends its own INTBACK (as the SMEM disc,
 *    sdk/tests/smem/main.c): the SMPC is this program's alone, and no peripheral phase overwrites OREG8 before
 *    it is read.
 */

#include <janus.h>

#include "cartcode_test.h"

// INTBACK's parameters to acquire only the SMPC status (ST-169-R1 p.42, "Method for Acquiring Only SMPC
// Status"): IREG0 01H returns the time, cartridge and area codes, terminal status, SMEM, and the reset
// button mode; IREG1 00H has PEN at 0, so no peripheral data follows and the command ends on its own; IREG2 is always F0H.
#define INTBACK_IREG0_STATUS	0x01
#define INTBACK_IREG1_NO_PERIPH	0x00
#define INTBACK_IREG2		0xF0

#define OREG_CARTRIDGE_CODE	8	/* OREG8: CTG1 and CTG0 in bits 1-0, bits 7-2 at 0 (ST-169-R1 p.39) */
#define OREG_ECHO		31	/* OREG31: the command code, every command's result (Table 2.2) */

// The cartridge's ID register: the last byte of the A-bus CS1 area (CS1 is 16 Mbyte at 0x04000000, SCU User's
// Manual, third version, Figure 1.3, p.4; Janus's CS1() is its cache-through address). Janus's own DRAM cart
// detection reads the same byte (libjanus/scu/bus/a/cs0/dram-cart).
//? That the ID sits at CS1's last byte is Yabause's and Mednafen's (emu/src/cart/cart.h, CART_ADDR_ID), not a
//? manual Sebas allows.
#define CART_ID_REGISTER_OFFSET	0x00FFFFFF

#define RECORD			((volatile uint16_t *)(VDP2_VRAM_ADDR(0, 0) + CARTCODE_TEST_RECORD_OFFSET))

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
// are read, so no other command can begin and write its own code to OREG31 (#757). Returns OREG31.
static uint8_t
_intback_status(uint8_t *cartridge_code)
{
	static const uint8_t iregs[] = { INTBACK_IREG0_STATUS, INTBACK_IREG1_NO_PERIPH, INTBACK_IREG2 };

	_command_window_wait();
	const bool held = smpc_smc_hold(SMPC_SMC_INTBACK, iregs, sizeof(iregs));
	smpc_smc_wait();

	*cartridge_code = MEMORY_READ(8, OREG(OREG_CARTRIDGE_CODE));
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
	uint8_t cartridge_code;

	// The display on, or VBLANK-OUT never comes: TVSTAT's VBLANK bit is only valid with TVMD's DISP at 1, and
	// with DISP at 0 it always reads 1 (ST-058-R2, TVSTAT 180004H). Janus starts with DISP at 0 and sets it from
	// its shadow registers at vdp2_sync().
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	const uint8_t echo = _intback_status(&cartridge_code);
	const uint8_t id = MEMORY_READ(8, CS1(CART_ID_REGISTER_OFFSET));

	RECORD[0] = _pair(cartridge_code, echo);
	RECORD[1] = _pair(id, 0);
	RECORD[2] = (uint16_t)(CARTCODE_TEST_DONE >> 16);
	RECORD[3] = (uint16_t)(CARTCODE_TEST_DONE & 0xFFFF);

	while (true) {
	}
}
