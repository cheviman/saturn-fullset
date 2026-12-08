/**
 *    Name:         fields.h
 *    Description:  Where the VDP2 keeps what in its registers and its rotation parameter table, and how an
 *                  address becomes the numbers its registers hold (#484, #521): the hardware's rules alone, from
 *                  ST-058-R2, as pure functions of values, so any face of the SDK can compute a register's value
 *                  and keep it where it wants (Janus's shadow, liblayer2d's state, libsgl's copy of SGL's).
 *    Version:      0.2.0
 *    Created:      07-12-2026
 *    Modified:     08-12-2026 (0.2.0: the color count, bit map, reduction and VRAM mode bits, #531)
 *    Author:       Sebastian Toyos
 *
 *    Nothing here keeps state, writes a register or checks what it is given: a value out of a field's range
 *    keeps its bits past the field, and what to do with them is the caller's (libsgl ORs them in, as SGL does,
 *    #380). Only <stdint.h> and <stdbool.h> are included, so the PC builds it too (sdk/tests/sgl_registers.py
 *    compiles libsgl's scroll module against it).
 */

#ifndef _JANUS_VDP2_FIELDS_H_
#define _JANUS_VDP2_FIELDS_H_

#include <stdbool.h>
#include <stdint.h>

/// @defgroup VDP2_FIELDS VDP2 register fields and the rotation parameter table
/// @{

/* -- VRAM banks -- */

/// VDP2 VRAM is 512 KB in four banks of 128 KB, A0, A1, B0 and B1, so an address's bank is its bits 18 and 17
/// (ST-058-R2 3.1, Figure 3.1; RAMCTL's VRAM bank partition bits).
#define VDP2_FIELDS_BANK_SHIFT		17
#define VDP2_FIELDS_BANK_MASK		0x3

/// RAMCTL's rotation data bank select fields, two bits for each bank from bit 0: A0 in bits 1 and 0, A1 in 3 and 2,
/// B0 in 5 and 4, B1 in 7 and 6 (ST-058-R2, RAM Control Register, RDBSA0 to RDBSB1, p.167).
#define VDP2_FIELDS_RDBS_BITS		2
#define VDP2_FIELDS_RDBS_MASK		0x3
/// What a bank holds for RBG0 (the same register): not used, the coefficient table, pattern names, character
/// patterns or a bit map.
#define VDP2_FIELDS_RDBS_UNUSED		0
#define VDP2_FIELDS_RDBS_COEFFICIENT	1
#define VDP2_FIELDS_RDBS_PATTERN_NAME	2
#define VDP2_FIELDS_RDBS_CHARACTER	3
#define VDP2_FIELDS_BANK_COUNT		4

static inline uint32_t
vdp2_fields_vram_bank(uint32_t address)
{
	return (address >> VDP2_FIELDS_BANK_SHIFT) & VDP2_FIELDS_BANK_MASK;
}

/// What RAMCTL says bank holds for RBG0.
static inline uint32_t
vdp2_fields_rdbs_get(uint16_t ramctl, uint32_t bank)
{
	return ((uint32_t)ramctl >> ((bank & VDP2_FIELDS_BANK_MASK) * VDP2_FIELDS_RDBS_BITS)) & VDP2_FIELDS_RDBS_MASK;
}

/// RAMCTL with bank's field holding use, and every other bit as it was.
static inline uint16_t
vdp2_fields_rdbs_set(uint16_t ramctl, uint32_t bank, uint32_t use)
{
	const uint32_t shift = (bank & VDP2_FIELDS_BANK_MASK) * VDP2_FIELDS_RDBS_BITS;

	return (uint16_t)((ramctl & ~(VDP2_FIELDS_RDBS_MASK << shift)) | ((use & VDP2_FIELDS_RDBS_MASK) << shift));
}

/* -- Pages, planes and maps -- */

/// A page (pattern name table) is 64 by 64 cells: 2000H bytes with one-word pattern names and 1 by 1 character
/// cells, twice that with two-word names, a quarter with 2 by 2 cells (ST-058-R2 4.7, Table 4.8: 2000H, 800H, 4000H
/// and 1000H). As a shift: 13, 11, 14 and 12.
#define VDP2_FIELDS_PAGE_SHIFT		13
#define VDP2_FIELDS_PAGE_2WORD_SHIFT	1
#define VDP2_FIELDS_PAGE_2X2_SHIFT	2

/// The pattern name data size bit of PNCN0 to PNCN3 and PNCR: bit 15, 1 for one word (ST-058-R2 4.6, Pattern Name
/// Control Register, NxPNB).
#define VDP2_FIELDS_PNC_1WORD		0x8000

/// The character size bits, 1 for 2 by 2 cells: N0CHSZ (CHCTLA bit 0), N1CHSZ (CHCTLA bit 8), N2CHSZ (CHCTLB bit 0),
/// N3CHSZ (CHCTLB bit 4) and R0CHSZ (CHCTLB bit 8) (ST-058-R2 4.5, Character Control Register).
#define VDP2_FIELDS_CHCTLA_N0CHSZ	0x0001
#define VDP2_FIELDS_CHCTLA_N1CHSZ	0x0100
#define VDP2_FIELDS_CHCTLB_N2CHSZ	0x0001
#define VDP2_FIELDS_CHCTLB_N3CHSZ	0x0010
#define VDP2_FIELDS_CHCTLB_R0CHSZ	0x0100

/// The bit map enable bits, NBG0's and NBG1's (N0BMEN, CHCTLA bit 1; N1BMEN, bit 9), and the character color counts
/// (N0CHCN, CHCTLA bits 6 to 4; N1CHCN, bits 13 and 12; N2CHCN, CHCTLB bit 1; N3CHCN, bit 5), coded as
/// <vdp2/access.h>'s VDP2_ACCESS_CHCN_* (ST-058-R2 4.5, Character Control Register, 180028H and 18002AH) (#531).
#define VDP2_FIELDS_CHCTLA_N0BMEN	0x0002
#define VDP2_FIELDS_CHCTLA_N1BMEN	0x0200
#define VDP2_FIELDS_CHCTLA_N0CHCN_SHIFT	4
#define VDP2_FIELDS_CHCTLA_N0CHCN_MASK	0x7
#define VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT	12
#define VDP2_FIELDS_CHCTLA_N1CHCN_MASK	0x3
#define VDP2_FIELDS_CHCTLB_N2CHCN	0x0002
#define VDP2_FIELDS_CHCTLB_N3CHCN	0x0020

/// The reduction enable bits of NBG0 (N0ZMHF bit 0, N0ZMQT bit 1) and NBG1 (N1ZMHF bit 8, N1ZMQT bit 9): reduction
/// up to 1/2 and up to 1/4 (ST-058-R2 5, Reduction Enable Register) (#531).
#define VDP2_FIELDS_ZMCTL_N0ZMHF	0x0001
#define VDP2_FIELDS_ZMCTL_N0ZMQT	0x0002
#define VDP2_FIELDS_ZMCTL_N1ZMHF	0x0100
#define VDP2_FIELDS_ZMCTL_N1ZMQT	0x0200

/// RAMCTL's VRAM mode bits: VRAM-A split in A0 and A1 (VRAMD, bit 8), VRAM-B in B0 and B1 (VRBMD, bit 9)
/// (ST-058-R2 3.1, RAM Control Register, 18000EH) (#531).
#define VDP2_FIELDS_RAMCTL_VRAMD	0x0100
#define VDP2_FIELDS_RAMCTL_VRBMD	0x0200

static inline uint32_t
vdp2_fields_page_shift(bool two_words, bool two_by_two)
{
	return VDP2_FIELDS_PAGE_SHIFT + (two_words ? VDP2_FIELDS_PAGE_2WORD_SHIFT : 0) -
	    (two_by_two ? VDP2_FIELDS_PAGE_2X2_SHIFT : 0);
}

/// A plane's number is its address in pages: six bits in its byte of the map registers (MPABN0 to MPCDR, MPxx5 to
/// MPxx0) and three more above them in the map offset register (MPOFN, MPOFR), four bits apart from bit 0 (NBG0, A)
/// with three used (ST-058-R2 4.8, Map Offset Register and Map Registers; Table 4.8).
#define VDP2_FIELDS_PLANE_MASK		0x3F
#define VDP2_FIELDS_PLANE_BITS		6
#define VDP2_FIELDS_PLANE_PAIR_SHIFT	8	/* the second plane of each register in its high byte */
#define VDP2_FIELDS_MAP_OFFSET_MASK	0x7
#define VDP2_FIELDS_MAP_OFFSET_FIELD	0xF
#define VDP2_FIELDS_MPOFN_SHIFT(nbg)	(4 * (nbg))
#define VDP2_FIELDS_MPOFR_RA_SHIFT	0
#define VDP2_FIELDS_MPOFR_RB_SHIFT	4

/// The page an address names, all of its bits: the plane's number is its low 6 bits and the map offset the 3 above.
static inline uint32_t
vdp2_fields_page_number(uint32_t address, uint32_t page_shift)
{
	return address >> page_shift;
}

static inline uint32_t
vdp2_fields_plane(uint32_t page_number)
{
	return page_number & VDP2_FIELDS_PLANE_MASK;
}

static inline uint32_t
vdp2_fields_map_offset(uint32_t page_number)
{
	return (page_number >> VDP2_FIELDS_PLANE_BITS) & VDP2_FIELDS_MAP_OFFSET_MASK;
}

/// PLSZ's two-bit fields: the plane size of NBG0 to NBG3 from bit 0, rotation parameter A's at bit 8 and B's at
/// bit 12, and A's and B's screen-over at bits 10 and 14 (ST-058-R2 4.7, Plane Size Register).
#define VDP2_FIELDS_PLSZ_FIELD		0x3
#define VDP2_FIELDS_PLSZ_NBG_SHIFT(nbg)	(2 * (nbg))
#define VDP2_FIELDS_PLSZ_RA_SHIFT	8
#define VDP2_FIELDS_PLSZ_RA_OVER_SHIFT	10
#define VDP2_FIELDS_PLSZ_RB_SHIFT	12
#define VDP2_FIELDS_PLSZ_RB_OVER_SHIFT	14

/* -- Table addresses -- */

/// The VDP2's table address registers (RPTAU/RPTAL, BKTAU/BKTAL, LCTAU/LCTAL, VCSTAU/VCSTAL...) hold a VRAM
/// address in words, its bit 1 in the register pair's bit 0 (ST-058-R2 6.3, RPTA18 to RPTA1; 7.2, BKTA18 to BKTA1).
/// The VDP2 takes the bits it has; the others are the caller's to keep or clear.
static inline uint32_t
vdp2_fields_word_address(uint32_t address)
{
	return address >> 1;
}

/* -- Rotation parameters -- */

/// The rotation parameter table: 24 longwords, 60H bytes, each value's integer part in its high word (ST-058-R2
/// 6.3, Figures 6.2 and 6.3, +00H to +5EH). Rotation parameter B's table is 80H bytes after A's: RPTA6 is 0 for A
/// and 1 for B, and the 20H between them isn't read (Figure 6.4, p.157).
#define VDP2_FIELDS_RPT_XST		0
#define VDP2_FIELDS_RPT_YST		1
#define VDP2_FIELDS_RPT_ZST		2
#define VDP2_FIELDS_RPT_DXST		3
#define VDP2_FIELDS_RPT_DYST		4
#define VDP2_FIELDS_RPT_DX		5
#define VDP2_FIELDS_RPT_DY		6
#define VDP2_FIELDS_RPT_A		7
#define VDP2_FIELDS_RPT_B		8
#define VDP2_FIELDS_RPT_C		9
#define VDP2_FIELDS_RPT_D		10
#define VDP2_FIELDS_RPT_E		11
#define VDP2_FIELDS_RPT_F		12
#define VDP2_FIELDS_RPT_PX_PY		13	/* Px in the high word, Py in the low one, whole dots */
#define VDP2_FIELDS_RPT_PZ		14	/* Pz in the high word; the low one isn't read */
#define VDP2_FIELDS_RPT_CX_CY		15
#define VDP2_FIELDS_RPT_CZ		16
#define VDP2_FIELDS_RPT_MX		17
#define VDP2_FIELDS_RPT_MY		18
#define VDP2_FIELDS_RPT_KX		19
#define VDP2_FIELDS_RPT_KY		20
#define VDP2_FIELDS_RPT_KAST		21
#define VDP2_FIELDS_RPT_DKAST		22
#define VDP2_FIELDS_RPT_DKAX		23
#define VDP2_FIELDS_RPT_LONGS		24
#define VDP2_FIELDS_RPT_B_OFFSET	0x80
#define VDP2_FIELDS_RPT_HIGH_SHIFT	16	/* a pair's first word, or a value's integer part */

/// KTCTL's fields for rotation parameter A in its low byte and B's in its high one: RxKTE (bit 0, the coefficient
/// table used), RxKDBS (bit 1, 1 for one-word coefficients), RxKMD (bits 3 and 2), RxKLCE (bit 4) (ST-058-R2 6.4,
/// Coefficient Table Control Register, p.168-169).
#define VDP2_FIELDS_KTCTL_RA_MASK	0x00FF
#define VDP2_FIELDS_KTCTL_RB_SHIFT	8
#define VDP2_FIELDS_KTCTL_KDBS		0x0002

/// A coefficient is 2 words (4 bytes) or 1 word (2 bytes) (Figure 6.7). Its number in the table is what KAst's
/// 16-bit integer part and KTAOF's three bits for the parameter (RxKTAOS, A's bits 2 to 0 and B's 10 to 8) give
/// together: KTAOS the number's bits 18 to 16, KAst its bits 15 to 0 (ST-058-R2 6.3, Figure 6.3, KAst; 6.4,
/// Coefficient Table Address Offset Register, p.169).
/// //? The manual's copy here doesn't state how KTAOS and KAst add up; spec/sgl/scroll.md's measurement of the
/// registers and table SGL writes for an address (slKtableRA, #380) gives this, for both coefficient sizes.
#define VDP2_FIELDS_COEFF_2WORD_SHIFT	2
#define VDP2_FIELDS_COEFF_1WORD_SHIFT	1
#define VDP2_FIELDS_KTAOS_SHIFT		16
#define VDP2_FIELDS_KTAOS_MASK		0x7
#define VDP2_FIELDS_KAST_INDEX_MASK	0xFFFF
#define VDP2_FIELDS_KTAOF_RB_SHIFT	8

static inline uint32_t
vdp2_fields_coefficient_number(uint32_t address, bool one_word)
{
	return address >> (one_word ? VDP2_FIELDS_COEFF_1WORD_SHIFT : VDP2_FIELDS_COEFF_2WORD_SHIFT);
}

/// RxKTAOS for a coefficient's number.
static inline uint32_t
vdp2_fields_ktaos(uint32_t number)
{
	return (number >> VDP2_FIELDS_KTAOS_SHIFT) & VDP2_FIELDS_KTAOS_MASK;
}

/// KAst for a coefficient's number: the number's low 16 bits in its integer part, no fraction.
static inline uint32_t
vdp2_fields_kast(uint32_t number)
{
	return (number & VDP2_FIELDS_KAST_INDEX_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT;
}

/// A two-word coefficient's bits: the transparency bit (31), the line color screen data (bits 30 to 24) and the
/// coefficient, signed, 7-bit integer part and 16-bit fraction, in bits 23 to 0 (ST-058-R2 6.4, Figure 6.7).
#define VDP2_FIELDS_COEFF_TRANSPARENT	0x80000000UL
#define VDP2_FIELDS_COEFF_LINE_SHIFT	24
#define VDP2_FIELDS_COEFF_VALUE_MASK	0x00FFFFFFUL

/// @}

#endif /* !_JANUS_VDP2_FIELDS_H_ */
