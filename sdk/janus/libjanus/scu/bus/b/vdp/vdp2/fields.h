/**
 *    Name:         fields.h
 *    Description:  Where the VDP2 keeps what in its registers and its rotation parameter table, and how an
 *                  address becomes the numbers its registers hold (#484, #521): the hardware's rules alone, from
 *                  ST-058-R2, as pure functions of values, so any face of the SDK can compute a register's value
 *                  and keep it where it wants (Janus's shadow, liblayer2d's state, libsgl's copy of SGL's).
 *    Version:      0.6.1
 *    Created:      07-12-2026
 *    Modified:     08-12-2026 (0.2.0: the color count, bit map, reduction and VRAM mode bits, #531),
 *                  09-12-2026 (0.3.0: the character control's layout and the fields of BGON, SPCTL, CCCTL, RAMCTL's
 *                  color RAM mode, RPMD and the color offset registers; the byte groups of the priority, color
 *                  calculation ratio, reduction enable and bit map palette registers, #613),
 *                  09-12-2026 (0.4.0: an address's place in VRAM, a plane's place in units, a map register's plane
 *                  pair, a bit map's map offset, the pattern name control register's supplement, a screen's
 *                  character control read back, #614),
 *                  09-12-2026 (0.5.0: the coordinate increment for a scale, a rotation parameter table's pairs,
 *                  RPTA's and KTCTL's fields and a perspective coefficient table's longword, #615),
 *                  09-12-2026 (0.6.0: BGON's display enables, #616), 12-12-2026 (0.6.1: three pages, #687)
 *    Author:       Sebastian Toyos
 *
 *    Nothing here keeps state, writes a register or checks what it is given: a value out of a field's range
 *    keeps its bits past the field, and what to do with them is the caller's (libsgl ORs them in, as SGL does,
 *    #380). Only <stdint.h> and <stdbool.h> are included, so the PC builds it too (sdk/tests/sgl_registers.py
 *    compiles libsgl's scroll module against it).
 */

#ifndef _JANUS_VDP2_FIELDS_H_
#define _JANUS_VDP2_FIELDS_H_

/// @file
/// @brief VDP2 register fields, the rotation parameter table layout, and pure functions that map
/// addresses and values
/// to the numbers VDP2 registers hold.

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

/// An address's place in VDP2 VRAM: 512 KB, so its low 19 bits (ST-058-R2 3.1, Figure 3.1). The CPU's address of
/// VRAM (25E00000H) has bits above them, which the map number would take past what VRAM holds (Table 4.8's note,
/// p. 83) (#614).
#define VDP2_FIELDS_VRAM_MASK		0x7FFFFUL

static inline uint32_t
vdp2_fields_vram_place(uint32_t address)
{
	return address & VDP2_FIELDS_VRAM_MASK;
}

/// A plane's place counted in units of 800H bytes, the smallest page (1-word pattern names, 2 by 2 cells; Table 4.8,
/// p. 83): 256 units are the 512 KB of VRAM, so a byte names any of them (#614).
#define VDP2_FIELDS_MAP_UNIT_SHIFT	11

static inline uint32_t
vdp2_fields_map_unit_place(uint32_t unit)
{
	return unit << VDP2_FIELDS_MAP_UNIT_SHIFT;
}

/// Two planes of a map register, the first in its low byte and the second in its high one, each its page's six
/// bits (Normal Scroll Screen Map Register, p. 87; Rotation Scroll Surface Map Register, p. 89); bits 15, 14, 7
/// and 6 are no plane's and come out 0 (#614).
static inline uint16_t
vdp2_fields_plane_pair(uint32_t first_page, uint32_t second_page)
{
	return (uint16_t)((vdp2_fields_plane(second_page) << VDP2_FIELDS_PLANE_PAIR_SHIFT) |
	    vdp2_fields_plane(first_page));
}

/// A bit map starts on a boundary of 20000H bytes, and the map offset register holds which (Bit Map Pattern, p. 95;
/// Map Offset Register, p. 85): its place over 20000H (#614).
#define VDP2_FIELDS_BITMAP_OFFSET_SHIFT	17

static inline uint32_t
vdp2_fields_bitmap_map_offset(uint32_t place)
{
	return (place >> VDP2_FIELDS_BITMAP_OFFSET_SHIFT) & VDP2_FIELDS_MAP_OFFSET_MASK;
}

/* -- The pattern name control register's supplement (#614) -- */

/// PNCN0 to PNCN3 and PNCR: the pattern name data size (NxPNB, bit 15, 1 for one word), the character number
/// supplement mode (NxCNSM, bit 14), the supplementary special priority and color calculation bits (NxSPR, bit 9;
/// NxSCC, bit 8), the supplementary palette number (NxSPLT, bits 7 to 5, the palette number's bits 6 to 4) and
/// character number (NxSCN, bits 4 to 0); bits 13 to 10 are no one's (Pattern Name Control Register, p. 76-77).
#define VDP2_FIELDS_PNC_CNSM		0x4000
#define VDP2_FIELDS_PNC_SPECIAL		0x0300
#define VDP2_FIELDS_PNC_CONTROL		(VDP2_FIELDS_PNC_1WORD | VDP2_FIELDS_PNC_CNSM | VDP2_FIELDS_PNC_SPECIAL)
#define VDP2_FIELDS_PNC_SUPPLEMENT	0x00FF
#define VDP2_FIELDS_PNC_SPLT_SHIFT	5
#define VDP2_FIELDS_PNC_SPLT_PALETTE	0x70	/* the palette number's bits 6 to 4 */
#define VDP2_FIELDS_PNC_SPLT_FROM	4

/// The character number of a character pattern's place: its place in units of 20H bytes, 15 bits (Table 4.2, p. 53;
/// Character Number, p. 74).
#define VDP2_FIELDS_CHAR_UNIT_SHIFT	5

static inline uint32_t
vdp2_fields_character_number(uint32_t place)
{
	return place >> VDP2_FIELDS_CHAR_UNIT_SHIFT;
}

/// The palette number of a color's address in color RAM: a palette number counts 16 colors (Palette Number, p. 74),
/// a color 2 bytes in color RAM modes 0 and 1 and 4 bytes in mode 2 (3.4, Figure 3.10, p. 45), so the address over
/// 20H or 40H, 7 bits.
#define VDP2_FIELDS_PALETTE_SHIFT	5
#define VDP2_FIELDS_PALETTE_4BYTE_SHIFT	6
#define VDP2_FIELDS_PALETTE_MASK	0x7F

static inline uint32_t
vdp2_fields_palette_number(uint32_t address, bool four_bytes)
{
	return (address >> (four_bytes ? VDP2_FIELDS_PALETTE_4BYTE_SHIFT : VDP2_FIELDS_PALETTE_SHIFT)) &
	    VDP2_FIELDS_PALETTE_MASK;
}

/// The supplement's bits 7 to 0 of a one-word pattern name for a character number and a palette number (Figure
/// 4.10 (1) to (8), p. 71-73): the palette number's bits 6 to 4 in bits 7 to 5 with 16-color characters only (the
/// VDP2 ignores them at more colors); the character number's bits 14 to 10 in bits 4 to 0 for 1 by 1 cells in mode
/// 0, its bits 14 to 12 in bits 4 to 2 in mode 1 (bits 1 and 0 ignored), and for 2 by 2 cells its bits 14 to 12 in
/// bits 4 to 2 and 1 and 0 in 1 and 0 (mode 1 ignores bits 3 and 2). The rule of vdp2_scrn_pnd_set
/// (vdp2_scrn_cell.c), which keeps its own copy of it, bit for bit: mode 1's 2 by 2 cells get bits 13 and 12 there
/// too.
#define VDP2_FIELDS_SCN_1X1_SHIFT	10
#define VDP2_FIELDS_SCN_1X1		0x7C00
#define VDP2_FIELDS_SCN_1X1_MODE1	0x7000
#define VDP2_FIELDS_SCN_2X2_HIGH_SHIFT	12
#define VDP2_FIELDS_SCN_2X2_HIGH	0x7
#define VDP2_FIELDS_SCN_2X2_HIGH_TO	2
#define VDP2_FIELDS_SCN_2X2_LOW		0x3

static inline uint16_t
vdp2_fields_pnc_supplement(uint32_t character, uint32_t palette, bool two_by_two, bool mode1, bool sixteen_colors)
{
	uint32_t scn;

	if (two_by_two) {
		scn = (((character >> VDP2_FIELDS_SCN_2X2_HIGH_SHIFT) & VDP2_FIELDS_SCN_2X2_HIGH) <<
		    VDP2_FIELDS_SCN_2X2_HIGH_TO) | (character & VDP2_FIELDS_SCN_2X2_LOW);
	} else {
		scn = (character & (mode1 ? VDP2_FIELDS_SCN_1X1_MODE1 : VDP2_FIELDS_SCN_1X1)) >> VDP2_FIELDS_SCN_1X1_SHIFT;
	}

	const uint32_t splt = sixteen_colors ?
	    (((palette & VDP2_FIELDS_PNC_SPLT_PALETTE) >> VDP2_FIELDS_PNC_SPLT_FROM) << VDP2_FIELDS_PNC_SPLT_SHIFT) : 0;

	return (uint16_t)(splt | scn);
}

/// PLSZ's two-bit fields: the plane size of NBG0 to NBG3 from bit 0, rotation parameter A's at bit 8 and B's at
/// bit 12, and A's and B's screen-over at bits 10 and 14 (ST-058-R2 4.7, Plane Size Register).
#define VDP2_FIELDS_PLSZ_FIELD		0x3
#define VDP2_FIELDS_PLSZ_NBG_SHIFT(nbg)	(2 * (nbg))
#define VDP2_FIELDS_PLSZ_RA_SHIFT	8
#define VDP2_FIELDS_PLSZ_RA_OVER_SHIFT	10
#define VDP2_FIELDS_PLSZ_RB_SHIFT	12
#define VDP2_FIELDS_PLSZ_RB_OVER_SHIFT	14

/* -- A screen's character control (#613) -- */

/// A screen's character control in one byte, laid out as CHCTLA's low byte holds NBG0's: the character color count
/// in bits 6 to 4 (NxCHCN, coded as <vdp2/access.h>'s VDP2_ACCESS_CHCN_*), the bit map size in bits 3 and 2 (NxBMSZ),
/// the bit map enable in bit 1 (NxBMEN) and the character size in bit 0 (NxCHSZ) (ST-058-R2 4.5, Character Control
/// Register, p. 60-63). Each screen has its fields at its own place, and some fewer bits of them: NBG1 two bits of the
/// color count, its byte in CHCTLA's high one (bits 13 to 8); RBG0 one bit of the bit map size (bit 10), its byte in
/// CHCTLB's high one (bits 14 to 12 and 10 to 8); NBG2 and NBG3 one bit of the color count (16 or 256 colors) and the
/// character size, in CHCTLB's bits 1 and 0 and bits 5 and 4. A screen takes the low bits of each field it has; the
/// byte's other bits, and the register's bits that are no screen's (CHCTLA 15, 14 and 7; CHCTLB 15, 11, 7, 6, 3 and 2),
/// aren't the screen's.
#define VDP2_FIELDS_CHCTL_CHCN_SHIFT	4
#define VDP2_FIELDS_CHCTL_CHSZ		0x01
#define VDP2_FIELDS_CHCTL_NBG0		0x007F	/* CHCTLA bits 6 to 0 */
#define VDP2_FIELDS_CHCTL_NBG1		0x3F00	/* CHCTLA bits 13 to 8 */
#define VDP2_FIELDS_CHCTL_NBG1_BYTE	0x3F	/* the byte's bits NBG1 takes, to bits 13 to 8 */
#define VDP2_FIELDS_CHCTL_NBG2		0x0003	/* CHCTLB bits 1 and 0 */
#define VDP2_FIELDS_CHCTL_NBG3		0x0030	/* CHCTLB bits 5 and 4 */
#define VDP2_FIELDS_CHCTL_NBG3_SHIFT	4
#define VDP2_FIELDS_CHCTL_NBG23_CHCN	0x02	/* N2CHCN, bit 1 of NBG2's two (bit 5 for NBG3) */
#define VDP2_FIELDS_CHCTL_RBG0		0x7700	/* CHCTLB bits 14 to 12 and 10 to 8 */
#define VDP2_FIELDS_CHCTL_RBG0_BYTE	0x77	/* the byte's bits RBG0 takes, to bits 14 to 8 */
#define VDP2_FIELDS_CHCTL_HIGH_SHIFT	8	/* NBG1's and RBG0's byte */

/// The screens CHCTLA and CHCTLB hold, as this header numbers screens: NBG0 to NBG3 are 0 to 3 (as
/// VDP2_FIELDS_MPOFN_SHIFT has them) and RBG0 4.
#define VDP2_FIELDS_SCREEN_RBG0		4

/// The register (0 for CHCTLA, 1 for CHCTLB) and the bits of a screen's character control, from a byte laid out as
/// NBG0's: *field gets the screen's bits in its register and the result is the byte's fields at their place.
static inline uint16_t
vdp2_fields_char_control(uint32_t screen, uint32_t control, uint16_t *field)
{
	const uint32_t chcn = (control >> VDP2_FIELDS_CHCTL_CHCN_SHIFT) & 1;
	const uint32_t chsz = control & VDP2_FIELDS_CHCTL_CHSZ;

	switch (screen) {
	case 0:
		*field = VDP2_FIELDS_CHCTL_NBG0;
		return (uint16_t)(control & VDP2_FIELDS_CHCTL_NBG0);
	case 1:
		*field = VDP2_FIELDS_CHCTL_NBG1;
		return (uint16_t)((control & VDP2_FIELDS_CHCTL_NBG1_BYTE) << VDP2_FIELDS_CHCTL_HIGH_SHIFT);
	case 2:
		*field = VDP2_FIELDS_CHCTL_NBG2;
		return (uint16_t)((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz);
	case 3:
		*field = VDP2_FIELDS_CHCTL_NBG3;
		return (uint16_t)(((chcn * VDP2_FIELDS_CHCTL_NBG23_CHCN) | chsz) << VDP2_FIELDS_CHCTL_NBG3_SHIFT);
	default:
		*field = VDP2_FIELDS_CHCTL_RBG0;
		return (uint16_t)((control & VDP2_FIELDS_CHCTL_RBG0_BYTE) << VDP2_FIELDS_CHCTL_HIGH_SHIFT);
	}
}

/// Whether a screen's character control is in CHCTLB (NBG2, NBG3 and RBG0) rather than CHCTLA.
static inline bool
vdp2_fields_char_control_in_b(uint32_t screen)
{
	return screen >= 2;
}

/// A screen's character control from its register, as a byte laid out as NBG0's: the bits vdp2_fields_char_control
/// puts there, back at their place in the byte, and the byte's bits the screen hasn't at 0 (#614).
static inline uint32_t
vdp2_fields_char_control_get(uint32_t screen, uint16_t chctl)
{
	uint32_t pair;

	switch (screen) {
	case 0:
		return chctl & VDP2_FIELDS_CHCTL_NBG0;
	case 1:
		return (uint32_t)(chctl & VDP2_FIELDS_CHCTL_NBG1) >> VDP2_FIELDS_CHCTL_HIGH_SHIFT;
	case 2:
		pair = chctl & VDP2_FIELDS_CHCTL_NBG2;
		break;
	case 3:
		pair = (uint32_t)(chctl & VDP2_FIELDS_CHCTL_NBG3) >> VDP2_FIELDS_CHCTL_NBG3_SHIFT;
		break;
	default:
		return (uint32_t)(chctl & VDP2_FIELDS_CHCTL_RBG0) >> VDP2_FIELDS_CHCTL_HIGH_SHIFT;
	}

	return (((pair & VDP2_FIELDS_CHCTL_NBG23_CHCN) != 0) ? (1U << VDP2_FIELDS_CHCTL_CHCN_SHIFT) : 0) |
	    (pair & VDP2_FIELDS_CHCTL_CHSZ);
}

/// The byte's bits of a bit map: the color count, the bit map size and its enable (bits 6 to 1), the character size
/// left out (#614).
#define VDP2_FIELDS_CHCTL_BITMAP	0x7E
/// The byte's color count (bits 6 to 4): 0 is 16 colors on every screen (4.5, p. 60-63).
#define VDP2_FIELDS_CHCTL_CHCN		0x70

/* -- Fields of one register each (#613) -- */

/// BGON's display enables, NBG0 to RBG1 in bits 0 to 5 (N0ON to R1ON); bits 7 and 6 are no screen's (ST-058-R2
/// 4.1, Screen Display Enable Register, p. 48) (#616).
#define VDP2_FIELDS_BGON_ON		0x3F

/// BGON's transparent display enables, NBG0 to RBG0 in bits 8 to 12 (N0TPON to R0TPON); bits 15 to 13 are no
/// screen's (ST-058-R2 4.1, Screen Display Enable Register, p. 48).
#define VDP2_FIELDS_BGON_TPON		0x1F
#define VDP2_FIELDS_BGON_TPON_SHIFT	8

/// BGON with its transparent display enables from bits 4 to 0 of screens (NBG0 first, as BGON's display bits
/// order them) and every other bit as bgon has it.
static inline uint16_t
vdp2_fields_bgon_tpon(uint16_t bgon, uint32_t screens)
{
	const uint16_t field = (uint16_t)(VDP2_FIELDS_BGON_TPON << VDP2_FIELDS_BGON_TPON_SHIFT);

	return (uint16_t)((bgon & ~field) | ((screens << VDP2_FIELDS_BGON_TPON_SHIFT) & field));
}

/// SPCTL's sprite color calculation number (SPCCN, bits 10 to 8) and condition (SPCCCS, bits 13 and 12)
/// (ST-058-R2 9.2, Sprite Control Register, p. 207).
#define VDP2_FIELDS_SPCTL_SPCCN		0x7
#define VDP2_FIELDS_SPCTL_SPCCN_SHIFT	8
#define VDP2_FIELDS_SPCTL_SPCCCS	0x3
#define VDP2_FIELDS_SPCTL_SPCCCS_SHIFT	12

/// CCCTL's color calculation enables of NBG0 to RBG0, the line color screen and the sprite (N0CCEN to SPCCEN, bits
/// 0 to 6), and with them its mode bits CCMD, CCRTMD and EXCCEN (bits 8 to 10); bits 15 to 12 are the extended
/// color calculation's (BOKEN, BOKN), and bits 11 and 7 no one's (ST-058-R2 12, Color Calculation Control
/// Register, p. 240).
#define VDP2_FIELDS_CCCTL_ENABLES	0x007F
#define VDP2_FIELDS_CCCTL_ENABLES_MODES	0x077F

/// RAMCTL's color RAM mode (CRMD, bits 13 and 12) (ST-058-R2 3.4, RAM Control Register, p. 45).
#define VDP2_FIELDS_RAMCTL_CRMD		0x3
#define VDP2_FIELDS_RAMCTL_CRMD_SHIFT	12
#define VDP2_FIELDS_RAMCTL_CRMD1	0x2	/* CRMD's high bit: modes 2 and 3 */

/// Whether RAMCTL's color RAM mode keeps a color in 4 bytes: mode 2 (3.4, p. 43-45; #614). //? Mode 3 is not one the
/// manual gives; its CRMD1 is mode 2's, so it is taken as mode 2.
static inline bool
vdp2_fields_crmd_four_bytes(uint16_t ramctl)
{
	return ((ramctl >> VDP2_FIELDS_RAMCTL_CRMD_SHIFT) & VDP2_FIELDS_RAMCTL_CRMD1) != 0;
}

/// RPMD's rotation parameter mode (RPMD, bits 1 and 0) (ST-058-R2 6.3, Rotation Parameter Mode Register, p. 162).
#define VDP2_FIELDS_RPMD		0x0003

/// CLOFEN's and CLOFSL's bit for each of NBG0 to RBG0, the back screen and the sprite (bits 0 to 6); bits 15 to 7
/// are no one's (ST-058-R2 13.1, Color Offset Enable Register, p. 251; Color Offset Select Register, p. 252).
#define VDP2_FIELDS_CLOF_SCREENS	0x007F

/// A color offset (COAR to COBB): 9 bits, signed, in bits 8 to 0 (ST-058-R2 13.1, Color Offset Register, p. 253).
#define VDP2_FIELDS_COLOR_OFFSET	0x01FF

/* -- Registers a byte at a time (#613) -- */

/// Groups of registers that hold one field to a byte, each byte a screen's, a sprite register's or none, numbered
/// from a register's high byte in the order the CPU addresses them (an even offset is its word's high byte, SH7604
/// Hardware Manual 2.2.2, p. 18): the first and last number of each group.
/// - The priority numbers, PRISA to PRISD (1800F0H to 1800F7H, the sprite's eight registers; ST-058-R2 9.2, Priority
///   Number Register, p. 209) and PRINA, PRINB and PRIR (1800F8H to 1800FDH; 11.1, Priority Number Register,
///   p. 225), from PRINA's high byte: -8 to 5.
/// - The color calculation ratios, CCRSA to CCRSD (180100H to 180107H, the sprite's) and CCRNA, CCRNB, CCRR and CCRLB
///   (180108H to 18010FH, the screens', the line color screen's and the back screen's) (ST-058-R2 12, Color
///   Calculation Ratio Register, p. 243), from CCRNA's high byte: -8 to 7.
/// - The reduction enables, ZMCTL's two bytes (ST-058-R2 5.2, Reduction Enable Register, p. 129): 0 and 1.
/// - The bit map palette numbers, BMPNA and BMPNB (ST-058-R2 4.9, Bit Map Palette Number Register, p. 112): 0 to 3.
#define VDP2_FIELDS_PRI_FIRST		(-8)
#define VDP2_FIELDS_PRI_LAST		5
#define VDP2_FIELDS_CCR_FIRST		(-8)
#define VDP2_FIELDS_CCR_LAST		7
#define VDP2_FIELDS_ZMCTL_FIRST		0
#define VDP2_FIELDS_ZMCTL_LAST		1
#define VDP2_FIELDS_BMPN_FIRST		0
#define VDP2_FIELDS_BMPN_LAST		3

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

/* -- #615: the reduction, the rotation parameter table's address and a coefficient table's longword -- */

/// The coordinate increment for a scale (ST-058-R2 5.2, Coordinate Increment Register, p. 127): one over the
/// scale, both 16.16 (2^32 / scale), cut toward zero as a 64 by 32 bit division gives it, so 1.5 gives 0000.AAAA and
/// -100.25 FFFF.FD73. The register keeps 3 integer bits and 8 of the fraction and doesn't read the rest: cutting at
/// bit 16 and then at bit 8 is cutting the exact value at bit 8, so the VDP2 gets the reciprocal as finely as the
/// register holds it (rounding at bit 16 could carry into bit 8). A quotient past 32 signed bits is the nearest that
/// fits: 7FFFFFFFH for the scales 1 and 2 (2^-16 and 2^-15), 80000000H for -1; and 7FFFFFFFH for 0, which has none.
/// //? What the console's VDP2 does with a step past its 3 integer bits isn't measured: here the bits are written
/// and the register drops them.
#define VDP2_FIELDS_REDUCTION_ONE	((int64_t)1 << 32)	/* 1.0 over a 16.16 scale, in 16.16 */

static inline int32_t
vdp2_fields_reduction_step(int32_t scale)
{
	if (scale == 0) {
		return INT32_MAX;
	}

	const int64_t step = VDP2_FIELDS_REDUCTION_ONE / scale;

	if (step > INT32_MAX) {
		return INT32_MAX;
	}

	return (step < INT32_MIN) ? INT32_MIN : (int32_t)step;
}

/// A longword of the rotation parameter table that holds two words, the first in the high one: the viewpoint's Px
/// and Py, Pz and a word the VDP2 doesn't read, the center's Cx and Cy, Cz and an unread word, each a sign and 13
/// bits of whole dots (ST-058-R2 6.3, Figure 6.3, p. 154-155).
#define VDP2_FIELDS_RPT_WORD_MASK	0xFFFF

static inline uint32_t
vdp2_fields_rpt_pair(uint32_t high, uint32_t low)
{
	return ((high & VDP2_FIELDS_RPT_WORD_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT) | (low & VDP2_FIELDS_RPT_WORD_MASK);
}

/// The rotation parameter table's address in words: RPTAU's RPTA18 to RPTA16 (bits 2 to 0) and RPTAL's RPTA15 to
/// RPTA1 (bits 15 to 1); a table starts on a longword, and RPTA6 is A's or B's (6.3, Rotation Parameter Table Address
/// Register, p. 159).
#define VDP2_FIELDS_RPTAU_MASK		0x0007
#define VDP2_FIELDS_RPTAL_MASK		0xFFFE

/// KTCTL's fields in a rotation parameter's byte: RxKTE, RxKDBS, RxKMD and RxKLCE, bits 4 to 0; bits 7 to 5 are no
/// one's (6.4, Coefficient Table Control Register, p. 168-169).
#define VDP2_FIELDS_KTCTL_FIELDS	0x001F

/// A perspective coefficient table's longword number, for n = number - middle, the table centered on its middle-th
/// coefficient (a two-word coefficient, 6.4, Figure 6.7, p. 165): from n = 2 on, the coefficient 128 / n, rounded to
/// the nearest of its 16 fraction bits (a half would need 2^24 / n whole and odd, so n = 2^24, past any table), and
/// the line color screen data 127 - (n + 6) / 8,
/// down to 0, so the line color falls by one every 8 numbers; below 2, 128 / n doesn't fit the coefficient's 7-bit
/// integer part (127 and 65535/65536 is the largest), and the dot is transparent with all seven line color bits.
/// Its largest error against the exact 128 / n is half a unit of 1/65536 (sdk/tests/vdp2, #615).
#define VDP2_FIELDS_COEFF_PERSPECTIVE_ONE	0x800000L	/* 128.0 in the coefficient's 16.16 */
#define VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST	2
#define VDP2_FIELDS_COEFF_LINE_TOP	127
#define VDP2_FIELDS_COEFF_LINE_ROUND	6
#define VDP2_FIELDS_COEFF_LINE_STEP	8
#define VDP2_FIELDS_COEFF_LINE_ALL	0x7FUL

static inline uint32_t
vdp2_fields_coeff_perspective(uint32_t number, uint32_t middle)
{
	const int32_t n = (int32_t)number - (int32_t)middle;

	if (n < VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST) {
		return VDP2_FIELDS_COEFF_TRANSPARENT | (VDP2_FIELDS_COEFF_LINE_ALL << VDP2_FIELDS_COEFF_LINE_SHIFT);
	}

	int32_t line = VDP2_FIELDS_COEFF_LINE_TOP - (n + VDP2_FIELDS_COEFF_LINE_ROUND) / VDP2_FIELDS_COEFF_LINE_STEP;

	if (line < 0) {
		line = 0;
	}

	return ((uint32_t)line << VDP2_FIELDS_COEFF_LINE_SHIFT) |
	    ((uint32_t)((VDP2_FIELDS_COEFF_PERSPECTIVE_ONE + n / 2) / n) & VDP2_FIELDS_COEFF_VALUE_MASK);
}

/// @}

#endif /* !_JANUS_VDP2_FIELDS_H_ */
