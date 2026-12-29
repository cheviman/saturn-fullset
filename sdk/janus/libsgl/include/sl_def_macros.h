/**
 *    Name:         sl_def_macros.h
 *    Description:  The macros of sl_def.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.2
 *    Created:      28-11-2026
 *    Modified:     15-12-2026 (0.1.2: DEGtoANG, #546);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sl_def.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SL_DEF_MACROS_H_
#define _JANUS_SGL_SL_DEF_MACROS_H_

/* The null pointer constant is provided by <stddef.h>, which sl_def.h includes. */

/** SPR_ATTRIBUTE's d: bits 0 to 5 and 8 to 11 are the direction kept in dir, bits 30 and 31 go to atrb's
 * bits 6 and 7 (interface.json's sentence), so d moves right by 24 and keeps bits 6 and 7. */
#define SPR_ATTR_DIR_MASK 0x0F3F
/** Number of bits d is shifted right to reach atrb's bits 6 and 7, used by SPR_ATTRIBUTE. */
#define SPR_ATTR_ATRB_SHIFT 24
/** The bits of d's shifted value that land in atrb, bits 6 and 7, used by SPR_ATTRIBUTE. */
#define SPR_ATTR_ATRB_MASK 0xC0

/** An initializer for a SPR_ATTR, in its members' order (texno, atrb, colno, gstb, dir), from texture number t,
 * color c, Gouraud table g, attribute a and direction d. Each field is cast to uint16_t: SaturnRingLib uses
 * it from C++, where an int narrowing inside braces is an error. d's bits 30 and 31 are ORed into atrb:
 * every bit of a stays (interface.json, #258). */
#define SPR_ATTRIBUTE(t, c, g, a, d) \
	{ \
		(uint16_t)(t), \
		(uint16_t)((a) | (((d) >> SPR_ATTR_ATRB_SHIFT) & SPR_ATTR_ATRB_MASK)), \
		(uint16_t)(c), \
		(uint16_t)(g), \
		(uint16_t)((d) & SPR_ATTR_DIR_MASK) \
	}

/** An ANGLE from degrees d (interface.json, DEGtoANG, #546): d times 65536 divided by 360, worked out in double
 * whatever d's type, then converted to ANGLE, which cuts toward zero; a constant expression with a constant d. Only
 * -180 degrees up to but not including 180 give a value ANGLE holds. In that range it is
 * gamemath's DEG2ANGLE's arithmetic (gamemath/angle.h, the same product and quotient in double, cut to a signed 16-bit
 * angle_t), which wraps past it (#1159). Written out here because sl_def.h is included with no Janus header. */
#define DEGtoANG(d) ((ANGLE)((d) * 65536.0 / 360.0))

/** Sets the palette for NBG0. */
#define slBMPaletteNbg0(p) slBMPalette(bmNBG0, (p))

/** Sets the palette for NBG1. */
#define slBMPaletteNbg1(p) slBMPalette(bmNBG1, (p))

/** Sets the palette for RBG0. */
#define slBMPaletteRbg0(p) slBMPalette(bmRBG0, (p))

/** Requests the SMPC status command without waiting. */
#define slGetStatus() slRequestCommand(SMPC_GETSTS, SMPC_NO_WAIT)

/** Requests the SMPC sound off command and waits. */
#define slSoundOffWait() slRequestCommand(SMPC_SNDOFF, SMPC_WAIT)

/** Requests the SMPC sound on command and waits. */
#define slSoundOnWait() slRequestCommand(SMPC_SNDON, SMPC_WAIT)

/** Sets NBG0's reduction (zoom-out) mode. */
#define slZoomModeNbg0(m) slZoomMode(scnNBG0, (m))

/** Sets NBG1's reduction (zoom-out) mode. */
#define slZoomModeNbg1(m) slZoomMode(scnNBG1, (m))

#endif /* _JANUS_SGL_SL_DEF_MACROS_H_ */
