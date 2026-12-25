/**
 *    Name:         fields.h
 *    Description:  Where the VDP2 keeps what in its registers and its rotation parameter table, and how an
 *                  address becomes the numbers its registers hold (#484, #521): the hardware's rules alone, from
 *                  ST-058-R2, as pure functions of values, so any face of the SDK can compute a register's value
 *                  and keep it where it wants (Janus's shadow, liblayer2d's state, libsgl's copy of SGL's).
 *    Version:      0.7.0
 *    Created:      07-12-2026
 *    Modified:     25-12-2026 (0.7.0: a coefficient from a scale, of two words and of one, #947);
 *                  25-12-2026 (0.6.3: BGON's two rotation screens, #1041);
 *                  18-12-2026 (0.6.2: examples under ### Example, which clangd's hover shows as a title, #867; an
 *                  example for every function, #44);
 *                  08-12-2026 (0.2.0: the color count, bit map, reduction and VRAM mode bits, #531), 09-12-2026 (0.3.0:
 *                  the character control's layout and the fields of BGON, SPCTL, CCCTL, RAMCTL's color RAM mode, RPMD
 *                  and the color offset registers; the byte groups of the priority, color calculation ratio, reduction
 *                  enable and bit map palette registers, #613), 09-12-2026 (0.4.0: an address's place in VRAM, a
 *                  plane's place in units, a map register's plane pair, a bit map's map offset, the pattern name
 *                  control register's supplement, a screen's character control read back, #614), 09-12-2026 (0.5.0: the
 *                  coordinate increment for a scale, a rotation parameter table's pairs, RPTA's and KTCTL's fields and
 *                  a perspective coefficient table's longword, #615), 09-12-2026 (0.6.0: BGON's display enables, #616),
 *                  12-12-2026 (0.6.1: three pages, #687)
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
/// @brief The two-bit mask for a VRAM bank number from an address (bits 17 and 18).
#define VDP2_FIELDS_BANK_MASK		0x3

/// RAMCTL's rotation data bank select fields, two bits for each bank from bit 0: A0 in bits 1 and 0, A1 in 3 and 2,
/// B0 in 5 and 4, B1 in 7 and 6 (ST-058-R2, RAM Control Register, RDBSA0 to RDBSB1, p.167).
#define VDP2_FIELDS_RDBS_BITS		2
/// @brief The two-bit mask for one bank's rotation data bank select field in RAMCTL.
#define VDP2_FIELDS_RDBS_MASK		0x3
/// What a bank holds for RBG0 (the same register): not used, the coefficient table, pattern names, character
/// patterns or a bit map.
#define VDP2_FIELDS_RDBS_UNUSED		0
/// @brief RDBS value 1: the bank holds the rotation coefficient table for RBG0.
#define VDP2_FIELDS_RDBS_COEFFICIENT	1
/// @brief RDBS value 2: the bank holds pattern names for RBG0.
#define VDP2_FIELDS_RDBS_PATTERN_NAME	2
/// @brief RDBS value 3: the bank holds character patterns for RBG0.
#define VDP2_FIELDS_RDBS_CHARACTER	3
/// @brief The number of VRAM banks (4: A0, A1, B0, B1).
#define VDP2_FIELDS_BANK_COUNT		4

/// @brief Returns the VRAM bank number (0 to 3) from a VRAM address.
/// @param address A VRAM address; bits 17 and 18 give the bank.
/// @return The bank number 0 to 3.
///
/// ### Example
/// @code{.c}
/// uint32_t bank = vdp2_fields_vram_bank(0x05E00000UL);
/// @endcode
static inline uint32_t
vdp2_fields_vram_bank(uint32_t address)
{
	return (address >> VDP2_FIELDS_BANK_SHIFT) & VDP2_FIELDS_BANK_MASK;
}

/// What RAMCTL says bank holds for RBG0.
/// @param ramctl The RAMCTL register value.
/// @param bank The bank number 0 to 3.
/// @return The two-bit RDBS field for that bank.
///
/// ### Example
/// @code{.c}
/// uint16_t ramctl = 0x0000;
/// uint32_t use = vdp2_fields_rdbs_get(ramctl, 0);
/// @endcode
static inline uint32_t
vdp2_fields_rdbs_get(uint16_t ramctl, uint32_t bank)
{
	return ((uint32_t)ramctl >> ((bank & VDP2_FIELDS_BANK_MASK) * VDP2_FIELDS_RDBS_BITS)) & VDP2_FIELDS_RDBS_MASK;
}

/// RAMCTL with bank's field holding use, and every other bit as it was.
/// @param ramctl The current RAMCTL register value.
/// @param bank The bank number 0 to 3.
/// @param use The RDBS value (VDP2_FIELDS_RDBS_*) to set for that bank.
/// @return The updated RAMCTL value with that bank's field set.
///
/// ### Example
/// @code{.c}
/// uint16_t ramctl = 0x0000;
/// ramctl = vdp2_fields_rdbs_set(ramctl, 0, VDP2_FIELDS_RDBS_CHARACTER);
/// @endcode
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
/// @brief Adds 1 to the page shift for two-word pattern names (doubles page size).
#define VDP2_FIELDS_PAGE_2WORD_SHIFT	1
/// @brief Subtracts 2 from the page shift for 2 by 2 character cells (quarters page size).
#define VDP2_FIELDS_PAGE_2X2_SHIFT	2

/// The pattern name data size bit of PNCN0 to PNCN3 and PNCR: bit 15, 1 for one word (ST-058-R2 4.6, Pattern Name
/// Control Register, NxPNB).
#define VDP2_FIELDS_PNC_1WORD		0x8000

/// The character size bits, 1 for 2 by 2 cells: N0CHSZ (CHCTLA bit 0), N1CHSZ (CHCTLA bit 8), N2CHSZ (CHCTLB bit 0),
/// N3CHSZ (CHCTLB bit 4) and R0CHSZ (CHCTLB bit 8) (ST-058-R2 4.5, Character Control Register).
#define VDP2_FIELDS_CHCTLA_N0CHSZ	0x0001
/// @brief CHCTLA bit 8: NBG1's 2 by 2 character size enable (N1CHSZ).
#define VDP2_FIELDS_CHCTLA_N1CHSZ	0x0100
/// @brief CHCTLB bit 0: NBG2's 2 by 2 character size enable (N2CHSZ).
#define VDP2_FIELDS_CHCTLB_N2CHSZ	0x0001
/// @brief CHCTLB bit 4: NBG3's 2 by 2 character size enable (N3CHSZ).
#define VDP2_FIELDS_CHCTLB_N3CHSZ	0x0010
/// @brief CHCTLB bit 8: RBG0's 2 by 2 character size enable (R0CHSZ).
#define VDP2_FIELDS_CHCTLB_R0CHSZ	0x0100

/// The bit map enable bits, NBG0's and NBG1's (N0BMEN, CHCTLA bit 1; N1BMEN, bit 9), and the character color counts
/// (N0CHCN, CHCTLA bits 6 to 4; N1CHCN, bits 13 and 12; N2CHCN, CHCTLB bit 1; N3CHCN, bit 5), coded as
/// <vdp2/access.h>'s VDP2_ACCESS_CHCN_* (ST-058-R2 4.5, Character Control Register, 180028H and 18002AH) (#531).
#define VDP2_FIELDS_CHCTLA_N0BMEN	0x0002
/// @brief CHCTLA bit 9: NBG1's bit map enable (N1BMEN).
#define VDP2_FIELDS_CHCTLA_N1BMEN	0x0200
/// @brief Shift to the NBG0 character color count field (N0CHCN) in CHCTLA.
#define VDP2_FIELDS_CHCTLA_N0CHCN_SHIFT	4
/// @brief Three-bit mask for the NBG0 character color count field (N0CHCN) in CHCTLA.
#define VDP2_FIELDS_CHCTLA_N0CHCN_MASK	0x7
/// @brief Shift to the NBG1 character color count field (N1CHCN) in CHCTLA.
#define VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT	12
/// @brief Two-bit mask for the NBG1 character color count field (N1CHCN) in CHCTLA.
#define VDP2_FIELDS_CHCTLA_N1CHCN_MASK	0x3
/// @brief CHCTLB bit 1: NBG2's 256-color character count enable (N2CHCN).
#define VDP2_FIELDS_CHCTLB_N2CHCN	0x0002
/// @brief CHCTLB bit 5: NBG3's 256-color character count enable (N3CHCN).
#define VDP2_FIELDS_CHCTLB_N3CHCN	0x0020

/// The reduction enable bits of NBG0 (N0ZMHF bit 0, N0ZMQT bit 1) and NBG1 (N1ZMHF bit 8, N1ZMQT bit 9): reduction
/// up to 1/2 and up to 1/4 (ST-058-R2 5, Reduction Enable Register) (#531).
#define VDP2_FIELDS_ZMCTL_N0ZMHF	0x0001
/// @brief ZMCTL bit 1: NBG0's quarter reduction enable (N0ZMQT).
#define VDP2_FIELDS_ZMCTL_N0ZMQT	0x0002
/// @brief ZMCTL bit 8: NBG1's half reduction enable (N1ZMHF).
#define VDP2_FIELDS_ZMCTL_N1ZMHF	0x0100
/// @brief ZMCTL bit 9: NBG1's quarter reduction enable (N1ZMQT).
#define VDP2_FIELDS_ZMCTL_N1ZMQT	0x0200

/// RAMCTL's VRAM mode bits: VRAM-A split in A0 and A1 (VRAMD, bit 8), VRAM-B in B0 and B1 (VRBMD, bit 9)
/// (ST-058-R2 3.1, RAM Control Register, 18000EH) (#531).
#define VDP2_FIELDS_RAMCTL_VRAMD	0x0100
/// @brief RAMCTL bit 9: VRAM-B split between B0 and B1 (VRBMD).
#define VDP2_FIELDS_RAMCTL_VRBMD	0x0200

/// @brief Returns the log2 of a page's byte size from pattern name width and cell size.
/// @param two_words true for two-word pattern names, false for one word.
/// @param two_by_two true for 2 by 2 character cells, false for 1 by 1.
/// @return The shift (11 to 14) giving the page size as 1 << shift.
///
/// ### Example
/// @code{.c}
/// uint32_t shift = vdp2_fields_page_shift(false, false);
/// @endcode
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
/// @brief Number of bits in a plane number within a map register byte (6).
#define VDP2_FIELDS_PLANE_BITS		6
/// @brief Shift to the second plane's six bits in the high byte of a map register (8).
#define VDP2_FIELDS_PLANE_PAIR_SHIFT	8	/* the second plane of each register in its high byte */
/// @brief Three-bit mask for the map offset bits above the plane number (MPOFN/MPOFR).
#define VDP2_FIELDS_MAP_OFFSET_MASK	0x7
/// @brief The value 0xF: the four-bit field of the map offset register holding a plane's page number.
#define VDP2_FIELDS_MAP_OFFSET_FIELD	0xF
/// @brief The bit position of NBG's map offset field in MPOFN, four bits per NBG.
/// @param nbg The NBG number (0 to 3).
#define VDP2_FIELDS_MPOFN_SHIFT(nbg)	(4 * (nbg))
/// @brief The bit position of rotation A's map offset field in MPOFR: bits 2 to 0 from bit 0.
#define VDP2_FIELDS_MPOFR_RA_SHIFT	0
/// @brief The bit position of rotation B's map offset field in MPOFR: bits 2 to 0 from bit 4.
#define VDP2_FIELDS_MPOFR_RB_SHIFT	4

/// The page an address names, all of its bits: the plane's number is its low 6 bits and the map offset the 3 above.
/// @param address The byte address in VRAM.
/// @param page_shift The page size as a shift (11 to 14, from vdp2_fields_page_shift).
/// @return The address divided by the page size, the page number in all its bits.
///
/// ### Example
/// @code{.c}
/// uint32_t page_shift = vdp2_fields_page_shift(false, false);
/// uint32_t place = vdp2_fields_map_unit_place(64); // 20000H
/// uint32_t page = vdp2_fields_page_number(place, page_shift);
/// @endcode
static inline uint32_t
vdp2_fields_page_number(uint32_t address, uint32_t page_shift)
{
	return address >> page_shift;
}

/// @brief The plane's number from its page number: the low 6 bits.
/// @param page_number The page number from vdp2_fields_page_number.
/// @return The low 6 bits of page_number.
///
/// ### Example
/// @code{.c}
/// uint32_t plane = vdp2_fields_plane(0x1A);
/// @endcode
static inline uint32_t
vdp2_fields_plane(uint32_t page_number)
{
	return page_number & VDP2_FIELDS_PLANE_MASK;
}

/// @brief The map offset from a page number: the 3 bits above the low 6.
/// @param page_number The page number from vdp2_fields_page_number.
/// @return The 3 bits at positions 6 to 8 of page_number, masked to 0x7.
///
/// ### Example
/// @code{.c}
/// uint32_t offset = vdp2_fields_map_offset(0x1C0);
/// @endcode
static inline uint32_t
vdp2_fields_map_offset(uint32_t page_number)
{
	return (page_number >> VDP2_FIELDS_PLANE_BITS) & VDP2_FIELDS_MAP_OFFSET_MASK;
}

/// An address's place in VDP2 VRAM: 512 KB, so its low 19 bits (ST-058-R2 3.1, Figure 3.1). The CPU's address of
/// VRAM (25E00000H) has bits above them, which the map number would take past what VRAM holds (Table 4.8's note,
/// p. 83) (#614).
#define VDP2_FIELDS_VRAM_MASK		0x7FFFFUL

/// @brief An address's place in VDP2 VRAM: the low 19 bits (512 KB).
/// @param address The CPU address, which may have bits above VRAM's 512 KB.
/// @return The low 19 bits of address.
///
/// ### Example
/// @code{.c}
/// uint32_t place = vdp2_fields_vram_place(0x25E00000);
/// @endcode
static inline uint32_t
vdp2_fields_vram_place(uint32_t address)
{
	return address & VDP2_FIELDS_VRAM_MASK;
}

/// A plane's place counted in units of 800H bytes, the smallest page (1-word pattern names, 2 by 2 cells; Table 4.8,
/// p. 83): 256 units are the 512 KB of VRAM, so a byte names any of them (#614).
#define VDP2_FIELDS_MAP_UNIT_SHIFT	11

/// @brief A plane's place in VRAM counted in units of 800H bytes (the smallest page).
/// @param unit The unit number (0 to 255 for the 512 KB of VRAM).
/// @return The unit shifted left by 11, the byte address of the unit's start.
///
/// ### Example
/// @code{.c}
/// uint32_t place = vdp2_fields_map_unit_place(1);
/// @endcode
static inline uint32_t
vdp2_fields_map_unit_place(uint32_t unit)
{
	return unit << VDP2_FIELDS_MAP_UNIT_SHIFT;
}

/// Two planes of a map register, the first in its low byte and the second in its high one, each its page's six
/// bits (Normal Scroll Screen Map Register, p. 87; Rotation Scroll Surface Map Register, p. 89); bits 15, 14, 7
/// and 6 are no plane's and come out 0 (#614).
/// @param first_page The page number of the first plane, in the low byte of the result.
/// @param second_page The page number of the second plane, in the high byte of the result.
/// @return The two planes' low 6 bits each, first in bits 5 to 0, second in bits 13 to 8.
///
/// ### Example
/// @code{.c}
/// uint16_t map = vdp2_fields_plane_pair(0x1A, 0x2B);
/// @endcode
static inline uint16_t
vdp2_fields_plane_pair(uint32_t first_page, uint32_t second_page)
{
	return (uint16_t)((vdp2_fields_plane(second_page) << VDP2_FIELDS_PLANE_PAIR_SHIFT) |
	    vdp2_fields_plane(first_page));
}

/// A bit map starts on a boundary of 20000H bytes, and the map offset register holds which (Bit Map Pattern, p. 95;
/// Map Offset Register, p. 85): its place over 20000H (#614).
#define VDP2_FIELDS_BITMAP_OFFSET_SHIFT	17

/// @brief A bit map's map offset: its place over 20000H, the 3 bits at positions 17 to 19.
/// @param place The bit map's place in VRAM (after vdp2_fields_vram_place).
/// @return The 3-bit map offset (0 to 7).
///
/// ### Example
/// @code{.c}
/// uint32_t offset = vdp2_fields_bitmap_map_offset(0x20000);
/// @endcode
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
/// @brief The value 0x0300: PNC's supplementary special priority (NxSPR, bit 9) and color calculation
/// (NxSCC, bit 8).
#define VDP2_FIELDS_PNC_SPECIAL		0x0300
/// @brief The control bits of a pattern name control register:
/// NxPNB (bit 15), NxCNSM (bit 14), NxSPR (bit 9), NxSCC (bit 8).
#define VDP2_FIELDS_PNC_CONTROL		(VDP2_FIELDS_PNC_1WORD | VDP2_FIELDS_PNC_CNSM | VDP2_FIELDS_PNC_SPECIAL)
/// @brief The value 0x00FF: PNC's supplement bits 7 to 0,
/// the palette number (bits 7 to 5) and character number (bits 4 to 0).
#define VDP2_FIELDS_PNC_SUPPLEMENT	0x00FF
/// @brief The shift to place the palette number's bits 6 to 4 into PNC's supplementary palette bits 7
/// to 5.
#define VDP2_FIELDS_PNC_SPLT_SHIFT	5
/// @brief The value 0x70: the palette number's bits 6 to 4 in a palette number, for PNC's supplementary
/// palette.
#define VDP2_FIELDS_PNC_SPLT_PALETTE	0x70	/* the palette number's bits 6 to 4 */
/// @brief The shift to extract the palette number's bits 6 to 4 from a palette number.
#define VDP2_FIELDS_PNC_SPLT_FROM	4

/// The character number of a character pattern's place: its place in units of 20H bytes, 15 bits (Table 4.2, p. 53;
/// Character Number, p. 74).
#define VDP2_FIELDS_CHAR_UNIT_SHIFT	5

/// @brief The character number of a character pattern's place: its place in units of 20H bytes.
/// @param place The character pattern's place in VRAM (after vdp2_fields_vram_place).
/// @return The place shifted right by 5, the character number.
///
/// ### Example
/// @code{.c}
/// uint32_t chr = vdp2_fields_character_number(0x20);
/// @endcode
static inline uint32_t
vdp2_fields_character_number(uint32_t place)
{
	return place >> VDP2_FIELDS_CHAR_UNIT_SHIFT;
}

/// The palette number of a color's address in color RAM: a palette number counts 16 colors (Palette Number, p. 74),
/// a color 2 bytes in color RAM modes 0 and 1 and 4 bytes in mode 2 (3.4, Figure 3.10, p. 45), so the address over
/// 20H or 40H, 7 bits.
#define VDP2_FIELDS_PALETTE_SHIFT	5
/// @brief The shift for a palette number with 4-byte colors: 6 (address over 40H, 16 colors of 4
/// bytes).
#define VDP2_FIELDS_PALETTE_4BYTE_SHIFT	6
/// @brief The value 0x7F: the 7 bits of a palette number.
#define VDP2_FIELDS_PALETTE_MASK	0x7F

/// @brief The palette number of a color's address in color RAM, 7 bits.
/// @param address The color's address in color RAM.
/// @param four_bytes true for 4-byte colors (shift 6), false for 2-byte (shift 5).
/// @return The palette number, the address shifted and masked to 7 bits.
///
/// ### Example
/// @code{.c}
/// uint32_t pal = vdp2_fields_palette_number(0x20, false);
/// @endcode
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
/// bits 4 to 2 and 1 and 0 in 1 and 0 (mode 1 ignores bits 3 and 2, which get bits 13 and 12 here too). Janus's one
/// copy of the rule: vdp2_scrn_pnd_set and vdp2_scrn_pnc_set call it, and liblayer2d (#671).
#define VDP2_FIELDS_SCN_1X1_SHIFT	10
/// @brief The value 0x7C00: character number bits 14 to 10 for 1 by 1 cells in mode 0, at shift 10.
#define VDP2_FIELDS_SCN_1X1		0x7C00
/// @brief The value 0x7000: character number bits 14 to 12 for 1 by 1 cells in mode 1, at shift 10.
#define VDP2_FIELDS_SCN_1X1_MODE1	0x7000
/// @brief The shift to extract character number bits 14 to 12 for 2 by 2 cells.
#define VDP2_FIELDS_SCN_2X2_HIGH_SHIFT	12
/// @brief The value 0x7: the 3 high bits of a character number for 2 by 2 cells.
#define VDP2_FIELDS_SCN_2X2_HIGH	0x7
/// @brief The shift to place the 2 by 2 cells' high character bits into PNC supplement bits 4 to 2.
#define VDP2_FIELDS_SCN_2X2_HIGH_TO	2
/// @brief The value 0x3: the 2 low bits of a character number for 2 by 2 cells, at PNC supplement bits
/// 1 to 0.
#define VDP2_FIELDS_SCN_2X2_LOW		0x3

/// @brief The supplement's bits 7 to 0 of a one-word pattern name control register's supplement.
/// @param character The character number.
/// @param palette The palette number.
/// @param two_by_two true for 2 by 2 cells, false for 1 by 1.
/// @param mode1 true for mode 1 character control.
/// @param sixteen_colors true for 16-color characters (palette bits 6 to 4 in supplement bits 7 to 5).
/// @return The supplement byte, palette in bits 7 to 5 and character number in bits 4 to 0.
///
/// ### Example
/// @code{.c}
/// uint16_t sup = vdp2_fields_pnc_supplement(0x100, 0x30, false, false, true);
/// @endcode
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
/// @brief The bit position of NBG's two-bit plane size field in PLSZ, two bits per NBG.
/// @param nbg The NBG number (0 to 3).
#define VDP2_FIELDS_PLSZ_NBG_SHIFT(nbg)	(2 * (nbg))
/// @brief The bit position of rotation A's plane size field in PLSZ: bits 9 to 8 from bit 8.
#define VDP2_FIELDS_PLSZ_RA_SHIFT	8
/// @brief Bit position 10: the start of RAOVR1-0, rotation parameter A's screen-over in PLSZ.
#define VDP2_FIELDS_PLSZ_RA_OVER_SHIFT	10
/// @brief Bit position 12: the start of RBPLSZ1-0, rotation parameter B's plane size in PLSZ.
#define VDP2_FIELDS_PLSZ_RB_SHIFT	12
/// @brief Bit position 14: the start of RBOVR1-0, rotation parameter B's screen-over in PLSZ.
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
/// @brief Bit 0 of a screen's character control byte: the character size (NxCHSZ), 1 for 2 by 2 cells.
#define VDP2_FIELDS_CHCTL_CHSZ		0x01
/// @brief CHCTLA bits 6 to 0: the mask for NBG0's character control fields.
#define VDP2_FIELDS_CHCTL_NBG0		0x007F	/* CHCTLA bits 6 to 0 */
/// @brief CHCTLA bits 13 to 8: the mask for NBG1's character control fields.
#define VDP2_FIELDS_CHCTL_NBG1		0x3F00	/* CHCTLA bits 13 to 8 */
/// @brief The low byte's bits NBG1 takes (0x3F), shifted to CHCTLA bits 13 to 8.
#define VDP2_FIELDS_CHCTL_NBG1_BYTE	0x3F	/* the byte's bits NBG1 takes, to bits 13 to 8 */
/// @brief CHCTLB bits 1 and 0: the mask for NBG2's character size and color count.
#define VDP2_FIELDS_CHCTL_NBG2		0x0003	/* CHCTLB bits 1 and 0 */
/// @brief CHCTLB bits 5 and 4: the mask for NBG3's character size and color count.
#define VDP2_FIELDS_CHCTL_NBG3		0x0030	/* CHCTLB bits 5 and 4 */
/// @brief Bit position 4: where NBG3's character control fields start in CHCTLB.
#define VDP2_FIELDS_CHCTL_NBG3_SHIFT	4
/// @brief Bit 1 of NBG2's two bits (bit 5 for NBG3): the character color count (N2CHCN/N3CHCN).
#define VDP2_FIELDS_CHCTL_NBG23_CHCN	0x02	/* N2CHCN, bit 1 of NBG2's two (bit 5 for NBG3) */
/// @brief CHCTLB bits 14 to 12 and 10 to 8: the mask for RBG0's character control fields.
#define VDP2_FIELDS_CHCTL_RBG0		0x7700	/* CHCTLB bits 14 to 12 and 10 to 8 */
/// @brief The byte's bits RBG0 takes (0x77), shifted to CHCTLB bits 14 to 8.
#define VDP2_FIELDS_CHCTL_RBG0_BYTE	0x77	/* the byte's bits RBG0 takes, to bits 14 to 8 */
/// @brief Bit position 8: the shift from the low byte to the high byte for NBG1 and RBG0.
#define VDP2_FIELDS_CHCTL_HIGH_SHIFT	8	/* NBG1's and RBG0's byte */

/// The screens CHCTLA and CHCTLB hold, as this header numbers screens: NBG0 to NBG3 are 0 to 3 (as
/// VDP2_FIELDS_MPOFN_SHIFT has them) and RBG0 4.
#define VDP2_FIELDS_SCREEN_RBG0		4

/// The register (0 for CHCTLA, 1 for CHCTLB) and the bits of a screen's character control, from a byte laid out as
/// NBG0's: *field gets the screen's bits in its register and the result is the byte's fields at their place.
/// @param screen The screen number: 0 to 3 for NBG0 to NBG3, 4 for RBG0.
/// @param control The control byte laid out as NBG0's: color count, bit map size, enable and size.
/// @param field Receives the screen's bits in its register (CHCTLA or CHCTLB).
/// @return The control byte's fields placed at the screen's position in the register.
///
/// ### Example
/// @code{.c}
/// uint16_t field;
/// uint16_t bits = vdp2_fields_char_control(0, 0x13, &field);
/// @endcode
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
/// @param screen The screen number to test.
/// @return true for NBG2, NBG3 and RBG0 (screen >= 2), false for NBG0 and NBG1.
///
/// ### Example
/// @code{.c}
/// if (vdp2_fields_char_control_in_b(VDP2_FIELDS_SCREEN_RBG0)) {
/// 	// write CHCTLB
/// }
/// @endcode
static inline bool
vdp2_fields_char_control_in_b(uint32_t screen)
{
	return screen >= 2;
}

/// A screen's character control from its register, as a byte laid out as NBG0's: the bits vdp2_fields_char_control
/// puts there, back at their place in the byte, and the byte's bits the screen hasn't at 0 (#614).
/// @param screen The screen number: 0 to 3 for NBG0 to NBG3, 4 for RBG0.
/// @param chctl The 16-bit CHCTLA or CHCTLB register value.
/// @return The screen's character control as a byte laid out as NBG0's, other bits zero.
///
/// ### Example
/// @code{.c}
/// uint16_t chctlb = 0x0031;
/// uint32_t control = vdp2_fields_char_control_get(3, chctlb);
/// @endcode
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
/// @brief BGON's display enables of the two rotation screens, RBG0 (R0ON, bit 4) and RBG1 (R1ON, bit 5).
#define VDP2_FIELDS_BGON_ROTATION	0x30

/// BGON's transparent display enables, NBG0 to RBG0 in bits 8 to 12 (N0TPON to R0TPON); bits 15 to 13 are no
/// screen's (ST-058-R2 4.1, Screen Display Enable Register, p. 48).
#define VDP2_FIELDS_BGON_TPON		0x1F
/// @brief Bit position 8: the start of N0TPON to R0TPON, BGON's transparent display enables.
#define VDP2_FIELDS_BGON_TPON_SHIFT	8

/// BGON with its transparent display enables from bits 4 to 0 of screens (NBG0 first, as BGON's display bits
/// order them) and every other bit as bgon has it.
/// @param bgon The current BGON register value, kept where the field is not.
/// @param screens Bits 4 to 0: the transparent display enables for NBG0 to RBG0.
/// @return BGON with bits 12 to 8 set from screens, every other bit as bgon has it.
///
/// ### Example
/// @code{.c}
/// uint16_t bgon = 0x003F;
/// bgon = vdp2_fields_bgon_tpon(bgon, 0x1F);
/// @endcode
static inline uint16_t
vdp2_fields_bgon_tpon(uint16_t bgon, uint32_t screens)
{
	const uint16_t field = (uint16_t)(VDP2_FIELDS_BGON_TPON << VDP2_FIELDS_BGON_TPON_SHIFT);

	return (uint16_t)((bgon & ~field) | ((screens << VDP2_FIELDS_BGON_TPON_SHIFT) & field));
}

/// SPCTL's sprite color calculation number (SPCCN, bits 10 to 8) and condition (SPCCCS, bits 13 and 12)
/// (ST-058-R2 9.2, Sprite Control Register, p. 207).
#define VDP2_FIELDS_SPCTL_SPCCN		0x7
/// @brief Bit position 8: the start of SPCCN, the sprite color calculation number in SPCTL.
#define VDP2_FIELDS_SPCTL_SPCCN_SHIFT	8
/// @brief The value 0x3: the mask for SPCCCS1-0, the sprite color calculation condition.
#define VDP2_FIELDS_SPCTL_SPCCCS	0x3
/// @brief Bit position 12: the start of SPCCCS1-0, the sprite color calculation condition in SPCTL.
#define VDP2_FIELDS_SPCTL_SPCCCS_SHIFT	12

/// CCCTL's color calculation enables of NBG0 to RBG0, the line color screen and the sprite (N0CCEN to SPCCEN, bits
/// 0 to 6), and with them its mode bits CCMD, CCRTMD and EXCCEN (bits 8 to 10); bits 15 to 12 are the extended
/// color calculation's (BOKEN, BOKN), and bits 11 and 7 no one's (ST-058-R2 12, Color Calculation Control
/// Register, p. 240).
#define VDP2_FIELDS_CCCTL_ENABLES	0x007F
/// @brief The value 0x077F: CCCTL's enables (bits 0 to 6) and mode bits (bits 8 to 10).
#define VDP2_FIELDS_CCCTL_ENABLES_MODES	0x077F

/// RAMCTL's color RAM mode (CRMD, bits 13 and 12) (ST-058-R2 3.4, RAM Control Register, p. 45).
#define VDP2_FIELDS_RAMCTL_CRMD		0x3
/// @brief Bit position 12: the start of CRMD, the color RAM mode in RAMCTL.
#define VDP2_FIELDS_RAMCTL_CRMD_SHIFT	12
/// @brief The value 0x2: CRMD's high bit, set for color RAM modes 2 and 3.
#define VDP2_FIELDS_RAMCTL_CRMD1	0x2	/* CRMD's high bit: modes 2 and 3 */

/// Whether RAMCTL's color RAM mode keeps a color in 4 bytes: mode 2 (3.4, p. 43-45; #614). //? Mode 3 is not one the
/// manual gives; its CRMD1 is mode 2's, so it is taken as mode 2.
/// @param ramctl The RAMCTL register value.
/// @return true when CRMD's high bit is set (modes 2 and 3), false otherwise.
///
/// ### Example
/// @code{.c}
/// uint16_t ramctl = VDP2_FIELDS_RAMCTL_CRMD1 << VDP2_FIELDS_RAMCTL_CRMD_SHIFT;
/// bool wide = vdp2_fields_crmd_four_bytes(ramctl);
/// @endcode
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
/// @brief The last byte number in the priority group: PRIR's low byte (PRISA to PRIR).
#define VDP2_FIELDS_PRI_LAST		5
/// @brief The first byte number in the color calculation ratio group: CCRSA's high byte.
#define VDP2_FIELDS_CCR_FIRST		(-8)
/// @brief The last byte number in the color calculation ratio group: CCRLB's low byte.
#define VDP2_FIELDS_CCR_LAST		7
/// @brief The first byte number in the reduction enable group: ZMCTL's low byte.
#define VDP2_FIELDS_ZMCTL_FIRST		0
/// @brief Last byte number of the reduction enable register group (ZMCTL): 1.
#define VDP2_FIELDS_ZMCTL_LAST		1
/// @brief First byte number of the bit map palette number register group (BMPNA, BMPNB): 0.
#define VDP2_FIELDS_BMPN_FIRST		0
/// @brief Last byte number of the bit map palette number register group (BMPNA, BMPNB): 3.
#define VDP2_FIELDS_BMPN_LAST		3

/* -- Table addresses -- */

/// The VDP2's table address registers (RPTAU/RPTAL, BKTAU/BKTAL, LCTAU/LCTAL, VCSTAU/VCSTAL...) hold a VRAM
/// address in words, its bit 1 in the register pair's bit 0 (ST-058-R2 6.3, RPTA18 to RPTA1; 7.2, BKTA18 to BKTA1).
/// The VDP2 takes the bits it has; the others are the caller's to keep or clear.
/// @param address The VRAM byte address to convert.
/// @return The address shifted right by one, as the table address registers hold it.
///
/// ### Example
/// @code{.c}
/// uint32_t word = vdp2_fields_word_address(VDP2_VRAM_ADDR(3, 0)); // bank 3's start, in words
/// uint16_t high = (uint16_t)((word >> 16) & VDP2_FIELDS_RPTAU_MASK);
/// uint16_t low = (uint16_t)(word & VDP2_FIELDS_RPTAL_MASK);
/// @endcode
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
/// @brief Longword index 1 of the rotation parameter table: Yst, at +04H.
#define VDP2_FIELDS_RPT_YST		1
/// @brief Longword index 2 of the rotation parameter table: Zst, at +08H.
#define VDP2_FIELDS_RPT_ZST		2
/// @brief Longword index 3 of the rotation parameter table: DXst, at +0CH.
#define VDP2_FIELDS_RPT_DXST		3
/// @brief Longword index 4 of the rotation parameter table: DYst, at +10H.
#define VDP2_FIELDS_RPT_DYST		4
/// @brief Longword index 5 of the rotation parameter table: Dx, at +14H.
#define VDP2_FIELDS_RPT_DX		5
/// @brief Longword index 6 of the rotation parameter table: Dy, at +18H.
#define VDP2_FIELDS_RPT_DY		6
/// @brief Longword index 7 of the rotation parameter table: A, at +1CH.
#define VDP2_FIELDS_RPT_A		7
/// @brief Longword index 8 of the rotation parameter table: B, at +20H.
#define VDP2_FIELDS_RPT_B		8
/// @brief Longword index 9 of the rotation parameter table: C, at +24H.
#define VDP2_FIELDS_RPT_C		9
/// @brief Longword index 10 of the rotation parameter table: D, at +28H.
#define VDP2_FIELDS_RPT_D		10
/// @brief Longword index 11 of the rotation parameter table: E, at +2CH.
#define VDP2_FIELDS_RPT_E		11
/// @brief Longword index 12 of the rotation parameter table: F, at +30H.
#define VDP2_FIELDS_RPT_F		12
/// @brief Longword index 13 of the rotation parameter table: Px in the high word, Py in the low, at
/// +34H.
#define VDP2_FIELDS_RPT_PX_PY		13	/* Px in the high word, Py in the low one, whole dots */
/// @brief Longword index 14 of the rotation parameter table: Pz in the high word, at +38H.
#define VDP2_FIELDS_RPT_PZ		14	/* Pz in the high word; the low one isn't read */
/// @brief Longword index 15 of the rotation parameter table: Cx in the high word, Cy in the low, at
/// +3CH.
#define VDP2_FIELDS_RPT_CX_CY		15
/// @brief Longword index 16 of the rotation parameter table: Cz in the high word, at +40H.
#define VDP2_FIELDS_RPT_CZ		16
/// @brief Longword index 17 of the rotation parameter table: Mx, at +44H.
#define VDP2_FIELDS_RPT_MX		17
/// @brief Longword index 18 of the rotation parameter table: My, at +48H.
#define VDP2_FIELDS_RPT_MY		18
/// @brief Longword index 19 of the rotation parameter table: Kx, at +4CH.
#define VDP2_FIELDS_RPT_KX		19
/// @brief Longword index 20 of the rotation parameter table: Ky, at +50H.
#define VDP2_FIELDS_RPT_KY		20
/// @brief Longword index 21 of the rotation parameter table: KAst, at +54H.
#define VDP2_FIELDS_RPT_KAST		21
/// @brief Longword index 22 of the rotation parameter table: DKAst, at +58H.
#define VDP2_FIELDS_RPT_DKAST		22
/// @brief Longword index 23 of the rotation parameter table: DKAx, at +5CH.
#define VDP2_FIELDS_RPT_DKAX		23
/// @brief Number of longwords in one rotation parameter table: 24.
#define VDP2_FIELDS_RPT_LONGS		24
/// @brief Byte offset from rotation parameter table A's base to table B's base: 0x80.
#define VDP2_FIELDS_RPT_B_OFFSET	0x80
/// @brief Shift to a pair's first word or a value's integer part within a longword: 16.
#define VDP2_FIELDS_RPT_HIGH_SHIFT	16	/* a pair's first word, or a value's integer part */

/// KTCTL's fields for rotation parameter A in its low byte and B's in its high one: RxKTE (bit 0, the coefficient
/// table used), RxKDBS (bit 1, 1 for one-word coefficients), RxKMD (bits 3 and 2), RxKLCE (bit 4) (ST-058-R2 6.4,
/// Coefficient Table Control Register, p.168-169).
#define VDP2_FIELDS_KTCTL_RA_MASK	0x00FF
/// @brief Shift to rotation parameter B's byte in KTCTL: B's fields are 8 bits above A's.
#define VDP2_FIELDS_KTCTL_RB_SHIFT	8
/// @brief KTCTL's RxKDBS bit (bit 1): set for one-word coefficients.
#define VDP2_FIELDS_KTCTL_KDBS		0x0002

/// A coefficient is 2 words (4 bytes) or 1 word (2 bytes) (Figure 6.7). Its number in the table is what KAst's
/// 16-bit integer part and KTAOF's three bits for the parameter (RxKTAOS, A's bits 2 to 0 and B's 10 to 8) give
/// together: KTAOS the number's bits 18 to 16, KAst its bits 15 to 0 (ST-058-R2 6.3, Figure 6.3, KAst; 6.4,
/// Coefficient Table Address Offset Register, p.169).
/// //? The manual's copy here doesn't state how KTAOS and KAst add up; spec/sgl/scroll.md's measurement of the
/// registers and table SGL writes for an address (slKtableRA, #380) gives this, for both coefficient sizes.
#define VDP2_FIELDS_COEFF_2WORD_SHIFT	2
/// @brief Right shift for a one-word coefficient's address to get its table number.
#define VDP2_FIELDS_COEFF_1WORD_SHIFT	1
/// @brief Right shift from a coefficient number to extract KTAOS (bits 18 to 16).
#define VDP2_FIELDS_KTAOS_SHIFT		16
/// @brief KTAOS's three bits (bits 18 to 16 of a coefficient number).
#define VDP2_FIELDS_KTAOS_MASK		0x7
/// @brief KAst's 16-bit integer part: the low 16 bits of a coefficient number.
#define VDP2_FIELDS_KAST_INDEX_MASK	0xFFFF
/// @brief Shift to rotation parameter B's KTAOS fields in KTAOF (bits 10 to 8).
#define VDP2_FIELDS_KTAOF_RB_SHIFT	8

/// @brief A VRAM address to a coefficient table number by its entry size.
/// @param address VRAM address of the coefficient entry.
/// @param one_word true for 2-byte entries, false for 4-byte entries.
/// @return The coefficient's number in the table.
///
/// ### Example
/// @code{.c}
/// uint32_t n = vdp2_fields_coefficient_number(0x2000, false);
/// @endcode
static inline uint32_t
vdp2_fields_coefficient_number(uint32_t address, bool one_word)
{
	return address >> (one_word ? VDP2_FIELDS_COEFF_1WORD_SHIFT : VDP2_FIELDS_COEFF_2WORD_SHIFT);
}

/// RxKTAOS for a coefficient's number.
/// @param number A coefficient's table number.
/// @return KTAOS: bits 18 to 16 of the number, a value 0 to 7.
///
/// ### Example
/// @code{.c}
/// uint32_t number = vdp2_fields_coefficient_number(0x2000, false);
/// uint32_t ktaos = vdp2_fields_ktaos(number);
/// @endcode
static inline uint32_t
vdp2_fields_ktaos(uint32_t number)
{
	return (number >> VDP2_FIELDS_KTAOS_SHIFT) & VDP2_FIELDS_KTAOS_MASK;
}

/// KAst for a coefficient's number: the number's low 16 bits in its integer part, no fraction.
/// @param number A coefficient's table number.
/// @return KAst in the rotation parameter table: the low 16 bits of the number
/// shifted left 16, so the integer part holds the value and the fraction is 0.
///
/// ### Example
/// @code{.c}
/// uint32_t number = vdp2_fields_coefficient_number(0x2000, false);
/// uint32_t kast = vdp2_fields_kast(number);
/// @endcode
static inline uint32_t
vdp2_fields_kast(uint32_t number)
{
	return (number & VDP2_FIELDS_KAST_INDEX_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT;
}

/// A two-word coefficient's bits: the transparency bit (31), the line color screen data (bits 30 to 24) and the
/// coefficient, signed, 7-bit integer part and 16-bit fraction, in bits 23 to 0 (ST-058-R2 6.4, Figure 6.7).
#define VDP2_FIELDS_COEFF_TRANSPARENT	0x80000000UL
/// @brief Shift to the line color screen data in a two-word coefficient (bits 30 to 24).
#define VDP2_FIELDS_COEFF_LINE_SHIFT	24
/// @brief The coefficient value in a two-word coefficient's longword (bits 23 to 0).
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

/// @brief The coordinate increment for a scale: 2^32 / scale, clamped to INT32_MIN and INT32_MAX.
/// @param scale A 16.16 fixed-point scale factor.
/// @return The step, INT32_MAX when scale is 0, or the nearest limit when it doesn't fit 32 bits.
///
/// ### Example
/// @code{.c}
/// int32_t step = vdp2_fields_reduction_step(0x00010000);
/// @endcode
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

/// @brief Packs two 16-bit words into one longword, high first.
/// @param high The word placed in bits 31 to 16.
/// @param low The word placed in bits 15 to 0.
/// @return The combined 32-bit value.
///
/// ### Example
/// @code{.c}
/// uint32_t pair = vdp2_fields_rpt_pair(0x1234, 0x5678);
/// @endcode
static inline uint32_t
vdp2_fields_rpt_pair(uint32_t high, uint32_t low)
{
	return ((high & VDP2_FIELDS_RPT_WORD_MASK) << VDP2_FIELDS_RPT_HIGH_SHIFT) | (low & VDP2_FIELDS_RPT_WORD_MASK);
}

/// The rotation parameter table's address in words: RPTAU's RPTA18 to RPTA16 (bits 2 to 0) and RPTAL's RPTA15 to
/// RPTA1 (bits 15 to 1); a table starts on a longword, and RPTA6 is A's or B's (6.3, Rotation Parameter Table Address
/// Register, p. 159).
#define VDP2_FIELDS_RPTAU_MASK		0x0007
/// @brief RPTAL's address bits: RPTA15 to RPTA1 in bits 15 to 1.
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
/// @brief The smallest n for a perspective coefficient; below it the dot is transparent.
#define VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST	2
/// @brief The starting line color screen value (127) for a perspective coefficient.
#define VDP2_FIELDS_COEFF_LINE_TOP	127
/// @brief Rounding constant added before dividing by the line step.
#define VDP2_FIELDS_COEFF_LINE_ROUND	6
/// @brief Divisor for the line color: it falls by one every 8 numbers.
#define VDP2_FIELDS_COEFF_LINE_STEP	8
/// @brief All seven line color bits set (0x7F), used when the dot is transparent.
#define VDP2_FIELDS_COEFF_LINE_ALL	0x7FUL

/// @brief A perspective coefficient table's longword for a given table number.
/// @param number The table entry number.
/// @param middle The table's center entry number.
/// @return The longword: transparent below 2 from center, else 128/n and the line color.
///
/// ### Example
/// @code{.c}
/// uint32_t lw = vdp2_fields_coeff_perspective(16384, 16384);
/// @endcode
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

/// A one-word coefficient's bits: the transparency bit (15), a sign (14), 4 integer bits and 10 of fraction (6.4,
/// Figure 6.7, p. 165): the two-word one's value without its low 6 bits.
#define VDP2_FIELDS_COEFF_WORD_TRANSPARENT	0x8000
/// @brief From a 16.16 scale to a one-word coefficient's 10 bits of fraction.
#define VDP2_FIELDS_COEFF_WORD_SHIFT		6
/// @brief The largest positive scale a two-word coefficient holds, 127 and 65535/65536, in 16.16.
#define VDP2_FIELDS_COEFF_SCALE_MAX		0x007FFFFFL
/// @brief The largest positive scale a one-word coefficient holds, 15 and 1023/1024, in 16.16 with its low 6 bits.
#define VDP2_FIELDS_COEFF_WORD_SCALE_MAX	0x000FFFFFL

/// @brief A two-word coefficient for a scale (coefficient data modes 0 to 2): the scale and the line color, or the
/// transparent dot when there is no plane to draw (a scale below 0) or the scale doesn't fit the coefficient's 7
/// integer bits (#947).
/// @param scale The scale, 16.16; below 0 where the plane is behind the eye.
/// @param line The line color screen data, 0 to 127.
/// @return The coefficient's longword.
///
/// ### Example
/// @code{.c}
/// uint32_t half = vdp2_fields_coeff_scale(0x8000, 0); // 0.5
/// @endcode
static inline uint32_t
vdp2_fields_coeff_scale(int32_t scale, uint32_t line)
{
	const uint32_t color = (line & VDP2_FIELDS_COEFF_LINE_ALL) << VDP2_FIELDS_COEFF_LINE_SHIFT;

	if ((scale < 0) || (scale > VDP2_FIELDS_COEFF_SCALE_MAX)) {
		return VDP2_FIELDS_COEFF_TRANSPARENT | color;
	}

	return color | (uint32_t)scale;
}

/// @brief A one-word coefficient for a scale (coefficient data modes 0 to 2): the scale cut at 1/1024, or the
/// transparent dot when the scale is below 0 or doesn't fit the coefficient's 4 integer bits (#947).
/// @param scale The scale, 16.16; below 0 where the plane is behind the eye.
/// @return The coefficient's word.
///
/// ### Example
/// @code{.c}
/// uint16_t half = vdp2_fields_coeff_scale_word(0x8000); // 0.5
/// @endcode
static inline uint16_t
vdp2_fields_coeff_scale_word(int32_t scale)
{
	if ((scale < 0) || (scale > VDP2_FIELDS_COEFF_WORD_SCALE_MAX)) {
		return VDP2_FIELDS_COEFF_WORD_TRANSPARENT;
	}

	return (uint16_t)(scale >> VDP2_FIELDS_COEFF_WORD_SHIFT);
}

/// @}

#endif /* !_JANUS_VDP2_FIELDS_H_ */
