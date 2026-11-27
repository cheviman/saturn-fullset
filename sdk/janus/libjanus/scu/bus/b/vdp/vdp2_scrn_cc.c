/**
 *    Name:         vdp2_scrn_cc.c
 *    Description:  The VDP2's colour calculation setters (#69): each screen's enable bit, its ratio and the mode,
 *                  the extended calculation, the line colour screen's two, and the sprite's eight ratio
 *                  registers and its condition. Each writes its own bits of the shadow registers, which reach the
 *                  VDP2 at the next vdp2_sync.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <vdp2/scrn.h>
#include <vdp2/sprite.h>

#include "vdp-internal.h"

// CCCTL (1800ECH, ST-058-R2 pp. 240-241, appendix p. 311). There is no enable bit for the back screen: its ratio
// counts only as a second image's, under CCRTMD.
#define CCCTL_N0CCEN	0x0001
#define CCCTL_N1CCEN	0x0002
#define CCCTL_N2CCEN	0x0004
#define CCCTL_N3CCEN	0x0008
#define CCCTL_R0CCEN	0x0010
#define CCCTL_LCCCEN	0x0020
#define CCCTL_SPCCEN	0x0040
#define CCCTL_CCMD	0x0100
#define CCCTL_CCRTMD	0x0200
#define CCCTL_EXCCEN	0x0400

// A ratio is 5 bits, 0 to 31 (p. 234). CCRNA, CCRNB, CCRR and CCRLB (180108H to 18010EH, p. 243) and CCRSA to
// CCRSD (180100H to 180106H, p. 210) hold one in bits 4-0 and, but for CCRR, another in bits 12-8.
#define RATIO_MAX	31
#define RATIO_MASK	0x001F
#define RATIO_LOW	0
#define RATIO_HIGH	8

// The sprite's eight ratio registers, two to each of CCRSA to CCRSD: register 2n in bits 4-0, 2n + 1 in 12-8.
#define SPRITE_REGISTERS	8

// SPCTL (1800E0H, p. 207): SPCCCS bits 13-12, the condition; SPCCN bits 10-8, the condition number.
#define SPCTL_SPCCCS_SHIFT	12
#define SPCTL_SPCCCS_MASK	0x3000
#define SPCTL_SPCCN_SHIFT	8
#define SPCTL_SPCCN_MASK	0x0700
#define SPCCN_MAX		7

// TVMD (1800000H): HRESO bits 2-0; 0 and 1 are the normal resolutions, 320 and 352 dots, the only ones the extended
// calculation works in (p. 240); 2 to 7 are hi-res and the exclusive monitor's.
#define TVMD_HRESO_MASK		0x0007
#define TVMD_HRESO_NORMAL_MAX	1

// A screen's bit in CCCTL, or 0 for one that has none (the back screen) or isn't a screen.
static uint16_t
_ccctl_bit(vdp2_scrn_t scroll_screen)
{
	switch (scroll_screen) {
	case VDP2_SCRN_NBG0:
		return CCCTL_N0CCEN;
	case VDP2_SCRN_NBG1:
		return CCCTL_N1CCEN;
	case VDP2_SCRN_NBG2:
		return CCCTL_N2CCEN;
	case VDP2_SCRN_NBG3:
		return CCCTL_N3CCEN;
	case VDP2_SCRN_RBG0:
	case VDP2_SCRN_RBG0_PA:
	case VDP2_SCRN_RBG0_PB:
		return CCCTL_R0CCEN;
	case VDP2_SCRN_SPRITE:
		return CCCTL_SPCCEN;
	case VDP2_SCRN_BACK:
		assert(!"vdp2_scrn_cc: the back screen has no enable bit (CCCTL, ST-058-R2 p. 311)");
		return 0;
	default:
		assert(!"vdp2_scrn_cc: a screen it doesn't take");
		return 0;
	}
}

// A 5-bit ratio into its field of a register, the other field kept.
static void
_ratio_put(uint16_t *reg, uint16_t shift, uint8_t ratio)
{
	*reg = (uint16_t)((*reg & (uint16_t)~(RATIO_MASK << shift)) | ((uint16_t)ratio << shift));
}

// Turns a screen's colour calculation on: the VDP2 blends it with the second image when it is the top image.
void
vdp2_scrn_cc_set(vdp2_scrn_t scroll_screen)
{
	_state_vdp2()->shadow_regs.ccctl |= _ccctl_bit(scroll_screen);
}

void
vdp2_scrn_cc_unset(vdp2_scrn_t scroll_screen)
{
	_state_vdp2()->shadow_regs.ccctl &= (uint16_t)~_ccctl_bit(scroll_screen);
}

// A screen's ratio. The sprite has eight, which a dot's colour calculation bits pick: vdp2_sprite_cc_ratio_set.
void
vdp2_scrn_cc_ratio_set(vdp2_scrn_t scroll_screen, uint8_t ratio)
{
	assert((ratio <= RATIO_MAX) && "vdp2_scrn_cc: a ratio is 0 to 31");

	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	switch (scroll_screen) {
	case VDP2_SCRN_NBG0:
		_ratio_put(&regs->ccrna, RATIO_LOW, ratio);
		break;
	case VDP2_SCRN_NBG1:
		_ratio_put(&regs->ccrna, RATIO_HIGH, ratio);
		break;
	case VDP2_SCRN_NBG2:
		_ratio_put(&regs->ccrnb, RATIO_LOW, ratio);
		break;
	case VDP2_SCRN_NBG3:
		_ratio_put(&regs->ccrnb, RATIO_HIGH, ratio);
		break;
	case VDP2_SCRN_RBG0:
	case VDP2_SCRN_RBG0_PA:
	case VDP2_SCRN_RBG0_PB:
		_ratio_put(&regs->ccrr, RATIO_LOW, ratio);
		break;
	case VDP2_SCRN_BACK:
		_ratio_put(&regs->ccrlb, RATIO_HIGH, ratio);
		break;
	case VDP2_SCRN_SPRITE:
		assert(!"vdp2_scrn_cc: the sprite's ratios are vdp2_sprite_cc_ratio_set's");
		break;
	default:
		assert(!"vdp2_scrn_cc: a screen it doesn't take");
		break;
	}
}

// The mode: blend by the top image's ratio or the second image's, or add the two (pp. 240-241). The enum's values
// are CCMD and CCRTMD where they sit.
void
vdp2_scrn_cc_mode_set(vdp2_scrn_cc_mode_t mode)
{
	assert(((mode == VDP2_SCRN_CC_RATIO_TOP) || (mode == VDP2_SCRN_CC_RATIO_SECOND) || (mode == VDP2_SCRN_CC_ADD)) &&
	    "vdp2_scrn_cc: a mode vdp2_scrn_cc_mode_t doesn't name");

	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	regs->ccctl = (uint16_t)((regs->ccctl & (uint16_t)~(CCCTL_CCMD | CCCTL_CCRTMD)) | (uint16_t)mode);
}

// The extended calculation (EXCCEN): the third and fourth images blended too (pp. 236-237). Normal resolution only:
// it asserts in hi-res and on the exclusive monitor, by the TV mode in force (vdp2_tvmd_display_res_set).
void
vdp2_scrn_cc_extended_set(bool enable)
{
	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	if (enable) {
		assert(((regs->tvmd & TVMD_HRESO_MASK) <= TVMD_HRESO_NORMAL_MAX) &&
		    "vdp2_scrn_cc: extended colour calculation in normal resolution only (ST-058-R2 p. 240)");
		regs->ccctl |= CCCTL_EXCCEN;
	} else {
		regs->ccctl &= (uint16_t)~CCCTL_EXCCEN;
	}
}

// The line colour screen's colour calculation (LCCCEN) and its ratio (CCRLB bits 4-0).
void
vdp2_scrn_lncl_cc_set(bool enable)
{
	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	if (enable) {
		regs->ccctl |= CCCTL_LCCCEN;
	} else {
		regs->ccctl &= (uint16_t)~CCCTL_LCCCEN;
	}
}

void
vdp2_scrn_lncl_cc_ratio_set(uint8_t ratio)
{
	assert((ratio <= RATIO_MAX) && "vdp2_scrn_cc: a ratio is 0 to 31");

	_ratio_put(&_state_vdp2()->shadow_regs.ccrlb, RATIO_LOW, ratio);
}

// One of the sprite's eight ratio registers, which a sprite dot's colour calculation bits pick (p. 206).
void
vdp2_sprite_cc_ratio_set(vdp2_sprite_register_t sprite_register, uint8_t ratio)
{
	assert((sprite_register < SPRITE_REGISTERS) && "vdp2_sprite_cc: sprite registers are 0 to 7");
	assert((ratio <= RATIO_MAX) && "vdp2_sprite_cc: a ratio is 0 to 31");

	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;
	uint16_t * const pairs[SPRITE_REGISTERS / 2] = { &regs->ccrsa, &regs->ccrsb, &regs->ccrsc, &regs->ccrsd };

	_ratio_put(pairs[sprite_register >> 1], (sprite_register & 1) ? RATIO_HIGH : RATIO_LOW, ratio);
}

// Which sprite dots the colour calculation takes: by their priority number against the condition number, or by
// the colour data's MSB (p. 205).
void
vdp2_sprite_cc_condition_set(vdp2_sprite_cc_condition_t condition, uint8_t number)
{
	assert((condition <= VDP2_SPRITE_CC_MSB) && "vdp2_sprite_cc: a condition vdp2_sprite_cc_condition_t doesn't name");
	assert((number <= SPCCN_MAX) && "vdp2_sprite_cc: a condition number is 0 to 7");

	vdp2_ioregs_t * const regs = &_state_vdp2()->shadow_regs;

	regs->spctl = (uint16_t)((regs->spctl & (uint16_t)~(SPCTL_SPCCCS_MASK | SPCTL_SPCCN_MASK)) |
	    ((uint16_t)condition << SPCTL_SPCCCS_SHIFT) | ((uint16_t)number << SPCTL_SPCCN_SHIFT));
}
