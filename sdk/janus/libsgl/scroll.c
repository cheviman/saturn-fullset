/**
 *    Name:         scroll.c
 *    Description:  SGL's scroll module (#18): the scroll screens' registers, from spec/sgl/scroll.md
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Every function changes SGL's copy of VDP2's registers (sgl_internal.h), which the frame writes to VDP2
 *    after V-blank-in: round 2's "When" for each of them. Each rule is the one that gives every record of its
 *    section, round 1's and round 2's, which sdk/tests/sgl_registers.py checks register by register. The
 *    functions' first drafts are the local worker's, against that check.
 *
 *    //? Not here (#250): the functions whose records call them with the probe's own buffers, whose addresses
 *    spec/ doesn't give (#270: sl16MapRA, sl16MapRB, sl1MapRA, sl1MapRB, slBitMapNbg0, slBitMapNbg1,
 *    slBitMapRbg0, slMapNbg0, slMapNbg1, slMapNbg2, slMapNbg3, slPageNbg0, slPageNbg1, slPageNbg2, slPageRbg0), the ones whose records give a table's first
 *    bytes only (slMakeKtable, slScrMatSet, slScrMatConv), and the ones without a record (slCurRpara,
 *    slRparaInitSet).
 */

#include <stdint.h>

#include "sgl_internal.h"

#define SLCHARNBG0_MASK		0x00FF	/* CHCTLA's low byte, NBG0's (ST-058-R2, CHCTLA) */

/* The two arguments ORed into NBG0's byte of CHCTLA: round 2's bits 0 and 2 to 7 of the first and 1 to 7 of
 * the second each move the same CHCTLA bit, and (1, 2) gives 1003. */
void
slCharNbg0(uint16_t type, uint16_t size)
{
	uint16_t * const chctla = _sgl_vdp2_reg(CHCTLA);

	*chctla = (*chctla & ~SLCHARNBG0_MASK) | ((type | size) & SLCHARNBG0_MASK);
}

#define SLCHARRBG0_MASK		0xFF00	/* CHCTLB's high byte, RBG0's (ST-058-R2, CHCTLB) */

/* The two arguments ORed into RBG0's byte of CHCTLB: round 2's bits 1 to 7 of each argument move the same CHCTLB
 * bits, and (1, 1) gives 0100. */
void
slCharRbg0(uint16_t a0, uint16_t a1)
{
	uint16_t * const chctlb = _sgl_vdp2_reg(CHCTLB);

	*chctlb = (*chctlb & ~SLCHARRBG0_MASK) | (((a0 | a1) << 8) & SLCHARRBG0_MASK);
}
#define SLCOLOFFSETA_MASK		0xFFFF	/* full 16-bit width of COAR/COAG/COAB (ST-058-R2) */

/* Writes the three arguments into SGL's copy of VDP2's COAR, COAG, and COAB: round 2's sweep of each argument
 * from 0 to 0x7FFF and -1 to -100 maps directly to the register value (e.g. 10 -> 000A, -100 -> FF9C). */
void
slColOffsetA(int16_t a0, int16_t a1, int16_t a2)
{
	uint16_t * const coar = _sgl_vdp2_reg(COAR);
	uint16_t * const coag = _sgl_vdp2_reg(COAG);
	uint16_t * const coab = _sgl_vdp2_reg(COAB);

	*coar = (uint16_t)a0;
	*coag = (uint16_t)a1;
	*coab = (uint16_t)a2;
}
#define SLCOLOFFSETAUSE_CLOFEN_MASK		0xFFFF	/* CLOFEN's full 16-bit field (round 2, 0x8000 to FFFF) */
#define SLCOLOFFSETAUSE_NONZERO_MASK		0xFFFE	/* CLOFEN bits 1 to 15, the bits the argument controls (round 2, bit 0 does nothing) */
#define SLCOLOFFSETAUSE_BASE			0x0001	/* CLOFEN when no argument bit above 0 is set (round 2, arg 0 to 0001) */
#define SLCOLOFFSETAUSE_ONE			1	/* unit shift and compare */

/* Sets CLOFEN to (1 << (highest set bit of a0 above bit 0) + 1) - 1, or 1 if a0 has no bits above 0:
 * round 2's 0 to 0001, 2 to 0003, 4 to 0007, …, 0x8000 to FFFF; bit 0 of a0 does nothing. */
void
slColOffsetAUse(uint16_t a0)
{
	uint16_t * const clofen = _sgl_vdp2_reg(CLOFEN);
	uint16_t m = a0 & SLCOLOFFSETAUSE_NONZERO_MASK;
	uint16_t val;

	if (m == 0) {
		val = SLCOLOFFSETAUSE_BASE;
	} else {
		uint16_t h = 0;
		while (m > SLCOLOFFSETAUSE_ONE) {
			m >>= SLCOLOFFSETAUSE_ONE;
			h += SLCOLOFFSETAUSE_ONE;
		}
		val = (SLCOLOFFSETAUSE_ONE << (h + SLCOLOFFSETAUSE_ONE)) - SLCOLOFFSETAUSE_ONE;
	}

	*clofen = (*clofen & ~SLCOLOFFSETAUSE_CLOFEN_MASK) | val;
}

#define SLCOLOFFSETB_MASK		0xFFFF	/* full 16-bit width of COBR, COBG, COBB (ST-058-R2) */

/* Each argument is written directly to its color offset register (COBR, COBG, COBB); round 2 shows a0 maps to
 * COBR, a1 to COBG, and a2 to COBB with no masking or arithmetic (e.g. a0=100 gives COBR 0064, a1=-50 gives
 * COBG FFCE, a2=200 gives COBB 00C8). */
void
slColOffsetB(int16_t a0, int16_t a1, int16_t a2)
{
	uint16_t * const cobr = _sgl_vdp2_reg(COBR);
	uint16_t * const cobg = _sgl_vdp2_reg(COBG);
	uint16_t * const cobb = _sgl_vdp2_reg(COBB);

	*cobr = (uint16_t)a0;
	*cobg = (uint16_t)a1;
	*cobb = (uint16_t)a2;
}
#define SLCOLOFFSETBUSE_CLOFEN_MASK	0xFFFF	/* CLOFEN's full 16 bits, round 2 shows every bit 0 to 15 set by the argument */
#define SLCOLOFFSETBUSE_CLOFSL_MASK	0xFFFF	/* CLOFSL's full 16 bits, round 2 shows every bit 0 to 15 set when a0 is nonzero */

/* CLOFEN always gets the argument; CLOFSL gets (a0 << 1) - 1 only when a0 is nonzero, otherwise it is left alone.
 * Round 2: a0=0 leaves CLOFSL at 0001 from the prior call; a0=1 gives CLOFSL 0001, a0=2 gives 0003, a0=0x8000 gives FFFF. */
void
slColOffsetBUse(uint16_t a0)
{
	uint16_t * const clofen = _sgl_vdp2_reg(CLOFEN);
	uint16_t * const clofsl = _sgl_vdp2_reg(CLOFSL);

	*clofen = (*clofen & ~SLCOLOFFSETBUSE_CLOFEN_MASK) | (a0 & SLCOLOFFSETBUSE_CLOFEN_MASK);
	if (a0)
		*clofsl = (*clofsl & ~SLCOLOFFSETBUSE_CLOFSL_MASK) | (((a0 << 1) - 1) & SLCOLOFFSETBUSE_CLOFSL_MASK);
}

#define SLCOLOFFSETON_MASK		0xFFFF	/* CLOFEN's full width, 16 bits (ST-058-R2, CLOFEN) */

/* slColOffsetOn sets CLOFEN to a0: round 2's bit-by-bit shows each argument bit maps to the same CLOFEN bit, and
 * (0x8000) gives 8000, so all 16 bits pass through. */
void
slColOffsetOn(uint16_t a0)
{
	uint16_t * const clofen = _sgl_vdp2_reg(CLOFEN);

	*clofen = (*clofen & ~SLCOLOFFSETON_MASK) | (a0 & SLCOLOFFSETON_MASK);
}
#define SLCOLRAMMODE_MASK		0xF000	/* RAMCTL's high nibble, RAM size select (ST-058-R2, RAMCTL) */
#define SLCOLRAMMODE_SHIFT		12		/* High nibble of RAMCTL is bits 12 to 15 */
#define SLCOLRAMMODE_LOW3		0x0007	/* Argument bits 0 to 2 map directly to RAMCTL bits 12 to 14 */
#define SLCOLRAMMODE_HI_MASK	0xFFF8	/* Argument bits 3 to 15: any set forces the full nibble */
#define SLCOLRAMMODE_FULL		0x000C	/* Value written to RAMCTL's high nibble when any high bit is set */

/* Sets RAMCTL's high nibble from the argument: bits 0-2 map directly, any bit 3+ forces C: round 2's
 * 0x8 through 0x8000 all give C327, and the bit-by-bit sweep confirms bits 3-15 each give C000.
 * //? Not measured: arguments with bits 0-2 and 3+ set together (#250). */
void
slColRAMMode(uint16_t a0)
{
	uint16_t * const ramctl = _sgl_vdp2_reg(RAMCTL);
	uint16_t nibble;

	if (a0 & SLCOLRAMMODE_HI_MASK)
		nibble = SLCOLRAMMODE_FULL;
	else
		nibble = a0 & SLCOLRAMMODE_LOW3;

	*ramctl = (*ramctl & ~SLCOLRAMMODE_MASK) | (nibble << SLCOLRAMMODE_SHIFT);
}

#define SLCOLORCALC_LO_MASK		0x0FFF	/* CCCTL bits 0-11, 1:1 with the argument (round 2, bits 0-11) */
#define SLCOLORCALC_HI_SHIFT		12		/* CCCTL's top nibble starts at bit 12 (ST-058-R2, CCCTL) */
#define SLCOLORCALC_HI_MASK		0x000F	/* the top nibble of CCCTL (ST-058-R2, CCCTL) */
#define SLCOLORCALC_HI_PFX1		1		/* prefix OR step 1: propagate the MSB down one (round 2, bit 15 gives F000) */
#define SLCOLORCALC_HI_PFX2		2		/* prefix OR step 2: propagate down two (round 2, bit 14 gives 7000) */
#define SLCOLORCALC_HI_PFX4		4		/* prefix OR step 3: propagate down four (round 2, bit 13 gives 3000) */

/* The argument's bits 0-11 go to CCCTL unchanged; the top nibble is prefix-ORed so bit N sets bits 0..N:
 * round 2's bit 13 gives 3000, bit 14 gives 7000, bit 15 gives F000. */
void
slColorCalc(uint16_t a0)
{
	uint16_t * const ccctl = _sgl_vdp2_reg(CCCTL);
	uint16_t hi;

	hi = (a0 >> SLCOLORCALC_HI_SHIFT) & SLCOLORCALC_HI_MASK;
	hi |= hi >> SLCOLORCALC_HI_PFX1;
	hi |= hi >> SLCOLORCALC_HI_PFX2;
	hi |= hi >> SLCOLORCALC_HI_PFX4;
	*ccctl = (a0 & SLCOLORCALC_LO_MASK) | (hi << SLCOLORCALC_HI_SHIFT);
}

#define SLCOLORCALCON_MASK		0x00FF	/* CCCTL's low byte, the color calculation control field (ST-058-R2, CCCTL) */

/* The low byte of the argument is ORed into CCCTL: round 2's bits 0 to 7 of the argument each move the same CCCTL bit, and
 * (0x0001) gives 0001. */
void
slColorCalcOn(uint16_t a0)
{
	uint16_t * const ccctl = _sgl_vdp2_reg(CCCTL);

	*ccctl = (*ccctl & ~SLCOLORCALCON_MASK) | (a0 & SLCOLORCALCON_MASK);
}
#define SLOVERPATRA_MASK	0xFFFF	/* OVPNRA's full 16 bits, each argument bit maps to the same register bit (round 2, bits 0 to 15) */

/* The argument is written to OVPNRA: round 2's bit-by-bit sweep shows each argument bit sets the same bit in OVPNRA, and
 * round 1's 9ABC confirms the full value is stored. */
void
slOverPatRA(uint16_t a0)
{
	uint16_t * const ovpnra = _sgl_vdp2_reg(OVPNRA);

	*ovpnra = a0 & SLOVERPATRA_MASK;
}
#define SLOVERPATRB_OVPNRB_MASK		0xFFFF	/* OVPNRB is 16 bits (ST-058-R2, OVPNRB) */

/* Argument 1, bit by bit against 0: each bit of the argument moves the same bit of OVPNRB; round 2's
 * slOverPatRB(0) leaves no register changed. */
void
slOverPatRB(uint16_t a0)
{
	uint16_t * const ovpnrb = _sgl_vdp2_reg(OVPNRB);

	*ovpnrb = (*ovpnrb & ~SLOVERPATRB_OVPNRB_MASK) | (a0 & SLOVERPATRB_OVPNRB_MASK);
}
#define SLOVERRB_PLSZ_MASK		0x8000	/* PLSZ's bit 15, the "no priority" bit (ST-058-R2, PLSZ) */
#define SLOVERRB_PLSZ_VALUE		0x4000	/* PLSZ's bit 14, the "semi-transparent" bit (ST-058-R2, PLSZ) */

/* slOverRB sets PLSZ's bit 14 if argument bit 0 is set, and bit 15 if argument bit 1 is set; round 2's bit-by-bit
 * sweep shows bit 0 moves PLSZ to 4000 and bit 1 to 8000, and round 1's (3) gives C000. */
void
slOverRB(uint16_t a0)
{
	uint16_t * const plsz = _sgl_vdp2_reg(PLSZ);
	uint16_t change = 0;

	if (a0 & 1)
		change |= SLOVERRB_PLSZ_VALUE;
	if (a0 & 2)
		change |= SLOVERRB_PLSZ_MASK;

	*plsz = (*plsz & ~(SLOVERRB_PLSZ_MASK | SLOVERRB_PLSZ_VALUE)) | change;
}

#define SLPLANERA_PLSZ_HI_MASK		0xFF00	/* PLSZ bits 8 to 15, the high byte (ST-058-R2, PLSZ) */
#define SLPLANERA_PLSZ_LO_MASK		0x00FF	/* PLSZ bits 0 to 7, the low byte, not owned by this call (ST-058-R2, PLSZ) */
#define SLPLANERA_PLSZ_SHIFT		8			/* PLSZ high byte offset (ST-058-R2, PLSZ) */
#define SLPLANERA_ARG_HI_MASK		0xFF80	/* Argument bits 7 to 15, all saturate the high byte to FC (round 2, bits 7 to 15) */
#define SLPLANERA_ARG_BIT6			0x0040	/* Argument bit 6 (round 2) */
#define SLPLANERA_ARG_BIT5			0x0020	/* Argument bit 5 (round 2) */
#define SLPLANERA_ARG_BIT4			0x0010	/* Argument bit 4 (round 2) */
#define SLPLANERA_ARG_BIT3			0x0008	/* Argument bit 3 (round 2) */
#define SLPLANERA_ARG_BIT2			0x0004	/* Argument bit 2 (round 2) */
#define SLPLANERA_ARG_BIT1			0x0002	/* Argument bit 1 (round 2) */
#define SLPLANERA_PLSZ_HI_7			0xFC	/* PLSZ high byte when argument bit 7 or above is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_6			0x7C	/* PLSZ high byte when argument bit 6 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_5			0x3C	/* PLSZ high byte when argument bit 5 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_4			0x1C	/* PLSZ high byte when argument bit 4 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_3			0x0C	/* PLSZ high byte when argument bit 3 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_2			0x04	/* PLSZ high byte when argument bit 2 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_1			0x02	/* PLSZ high byte when argument bit 1 is the highest set (round 2) */
#define SLPLANERA_PLSZ_HI_0			0x01	/* PLSZ high byte when argument bit 0 is the highest set (round 2) */

/* Sets PLSZ's high byte from the highest set bit of the argument (bits 7 to 15 saturate at FC), preserves
 * PLSZ's low byte: round 2's bit-by-bit lines 0x1 to 0x8000 give the eight values, and (0) leaves PLSZ 0000. */
void
slPlaneRA(uint16_t a0)
{
	uint16_t * const plsz = _sgl_vdp2_reg(PLSZ);
	uint16_t hi;

	if (a0 == 0)
		hi = 0;
	else if (a0 & SLPLANERA_ARG_HI_MASK)
		hi = SLPLANERA_PLSZ_HI_7;
	else if (a0 & SLPLANERA_ARG_BIT6)
		hi = SLPLANERA_PLSZ_HI_6;
	else if (a0 & SLPLANERA_ARG_BIT5)
		hi = SLPLANERA_PLSZ_HI_5;
	else if (a0 & SLPLANERA_ARG_BIT4)
		hi = SLPLANERA_PLSZ_HI_4;
	else if (a0 & SLPLANERA_ARG_BIT3)
		hi = SLPLANERA_PLSZ_HI_3;
	else if (a0 & SLPLANERA_ARG_BIT2)
		hi = SLPLANERA_PLSZ_HI_2;
	else if (a0 & SLPLANERA_ARG_BIT1)
		hi = SLPLANERA_PLSZ_HI_1;
	else
		hi = SLPLANERA_PLSZ_HI_0;

	//? Not measured: arguments with more than one bit set (round 2 swept each bit alone) (#250)
	*plsz = (*plsz & SLPLANERA_PLSZ_LO_MASK) | (hi << SLPLANERA_PLSZ_SHIFT);
}

#define SLRPARAMODE_MASK	0xFFFF	/* RPMD is 16 bits; the sweep covers bits 0 to 15 (round 2, all variants) */

/* The argument is the whole RPMD value: round 2's bit-by-bit sweep shows each argument bit moves the same RPMD bit,
 * and the variants give RPMD equal to the argument for every power of two from 0x1 to 0x8000. */
void
slRparaMode(uint16_t a0)
{
	uint16_t * const rpmd = _sgl_vdp2_reg(RPMD);

	*rpmd = a0 & SLRPARAMODE_MASK;
}

#define SLSCRPOSNBG2_SHIFT	16	/* FIXED's integer part is the high 16 bits (ST-058-R2, SCXN2) */

/* Sets NBG2's scroll position to the integer part of the arguments, stored in SCXN2 and SCYN2: round 1's 12.5 to
 * 000C and -3.0 to FFFD, round 2's -1.0 to FFFF and 1000.0 to 03E8. */
void
slScrPosNbg2(FIXED a0, FIXED a1)
{
	uint16_t * const scxn2 = _sgl_vdp2_reg(SCXN2);
	uint16_t * const scyn2 = _sgl_vdp2_reg(SCYN2);

	*scxn2 = (uint16_t)(a0 >> SLSCRPOSNBG2_SHIFT);
	*scyn2 = (uint16_t)(a1 >> SLSCRPOSNBG2_SHIFT);
}

#define SLSCRPOSNBG3_INT_SHIFT	16	/* FIXED's 16 fractional bits (SGL's FIXED format) */

/* Sets NBG3's scroll position, integer part only: round 2's x and y each move SCXN3 and SCYN3's whole value, and
 * (100, -100) gives 0064 and FF9C. */
void
slScrPosNbg3(FIXED a0, FIXED a1)
{
	uint16_t * const scxn3 = _sgl_vdp2_reg(SCXN3);
	uint16_t * const scyn3 = _sgl_vdp2_reg(SCYN3);

	*scxn3 = (uint16_t)(a0 >> SLSCRPOSNBG3_INT_SHIFT);
	*scyn3 = (uint16_t)(a1 >> SLSCRPOSNBG3_INT_SHIFT);
}