/**
 *    Name:         gradation.c
 *    Description:  The gradation calculation (#308): BOKEN and BOKN in CCCTL, written to Janus's VDP2 register
 *                  shadow (vdp2_regs_get), with the refusals of ST-058-R2 12.2 (pp. 238-239) as asserts.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <vdp.h>
#include <vdp2/map.h>

#include "gradation.h"

// CCCTL (1800ECH, p. 240): BOKEN bit 15 turns the gradation calculation on, BOKN bits 14-12 names the screen.
#define GRADATION_CCCTL_BOKEN 0x8000
#define GRADATION_CCCTL_BOKN_SHIFT 12
#define GRADATION_CCCTL_BOKN_MASK 0x7000
// BOKN's values (p. 240): 000 the sprite, 001 RBG0, 010 NBG0 or RBG1, 100 NBG1 or EXBG, 101 NBG2, 110 NBG3; 011
// and 111 are invalid.
#define GRADATION_BOKN_SPRITE 0
#define GRADATION_BOKN_RBG0 1
#define GRADATION_BOKN_NBG0 2
#define GRADATION_BOKN_NBG1 4
#define GRADATION_BOKN_NBG2 5
#define GRADATION_BOKN_NBG3 6

// TVMD's HRESO2-0 (bits 2-0, p. 16): 0 and 1 are the normal modes, 320 and 352 dots; 2 and 3 hi-res, 4 to 7 the
// exclusive monitor's. The manual gives the gradation to the Normal TV screen modes only (p. 238).
#define GRADATION_TVMD_HRESO_MASK 0x0007
#define GRADATION_HRESO_NORMAL_MAX 1
// RAMCTL's CRMD1-0 (bits 13-12, p. 45): "... and the color RAM mode is mode 0" (p. 238).
#define GRADATION_RAMCTL_CRMD_MASK 0x3000
// LNCLEN (1800E8H, p. 231): the six insertion bits, NBG0 to RBG0 in bits 4-0 and the sprite's in bit 5. "If the
// gradation calculation function is used, it is not possible to insert the line color screen" (p. 239).
#define GRADATION_LNCLEN_MASK 0x003F

static uint16_t
_bokn(vdp2_scrn_t screen)
{
	switch (screen) {
	case VDP2_SCRN_SPRITE:
		//? The native emulator does not shade the sprite: the sprite is not one of the VDP2's images there (#294).
		return GRADATION_BOKN_SPRITE;
	case VDP2_SCRN_RBG0:
	case VDP2_SCRN_RBG0_PA:
	case VDP2_SCRN_RBG0_PB:
		return GRADATION_BOKN_RBG0;
	case VDP2_SCRN_NBG0:
		return GRADATION_BOKN_NBG0;
	case VDP2_SCRN_NBG1:
		return GRADATION_BOKN_NBG1;
	case VDP2_SCRN_NBG2:
		return GRADATION_BOKN_NBG2;
	case VDP2_SCRN_NBG3:
		return GRADATION_BOKN_NBG3;
	default:
		assert(!"gradation: a screen BOKN doesn't name (CCCTL, ST-058-R2 p. 240)");
		return GRADATION_BOKN_NBG0;
	}
}

void
gradation_set(vdp2_scrn_t screen)
{
	vdp2_ioregs_t * const regs = vdp2_regs_get();

	assert(((regs->tvmd & GRADATION_TVMD_HRESO_MASK) <= GRADATION_HRESO_NORMAL_MAX) &&
	    "gradation: normal TV modes only, not hi-res nor the exclusive monitor (ST-058-R2 p. 238)");
	assert(((regs->ramctl & GRADATION_RAMCTL_CRMD_MASK) == 0) &&
	    "gradation: colour RAM mode 0 only, not 1 or 2 (ST-058-R2 p. 238)");
	assert(((regs->lnclen & GRADATION_LNCLEN_MASK) == 0) &&
	    "gradation: the line colour screen can't be inserted with it (ST-058-R2 p. 239)");
	//? The asserts read the modes in force now: a TV mode, colour RAM mode or LNCLEN changed after this call is
	//? not caught, and what the chip does then is not in the manual.
	//? Transparent dots of the screen, at its edges or inside it, make the calculation wrong "by that boundary"
	//? (p. 239), and the line's first two dots have no two dots to their left: what the chip blends there is not
	//? in the manual. The native emulator repeats the nearest dot of the screen on the right (vdp2.cpp, #293).

	const uint16_t bokn = _bokn(screen);

	regs->ccctl = (uint16_t)((regs->ccctl & (uint16_t)~GRADATION_CCCTL_BOKN_MASK) |
	    GRADATION_CCCTL_BOKEN | (uint16_t)(bokn << GRADATION_CCCTL_BOKN_SHIFT));
}

void
gradation_clear(void)
{
	vdp2_regs_get()->ccctl &= (uint16_t)~GRADATION_CCCTL_BOKEN;
}
