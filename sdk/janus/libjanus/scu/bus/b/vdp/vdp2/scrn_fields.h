/**
 *    Name:         scrn_fields.h
 *    Description:  A scroll screen's fields written alone in the shadow from values as the manual codes them, with
 *                  no check of what the caller gives: a value's bits past a field aren't written (#613); a screen's
 *                  maps, pattern name control and bit map from addresses, and a bank's use (#614); the rotation
 *                  parameter tables, their address and the coefficient table's fields (#615)
 *    Version:      0.4.1
 *    Created:      09-12-2026
 *    Modified:     18-12-2026 (0.4.1: an example for every function, #44);
 *                  09-12-2026 (0.2.0: maps, pages, bit maps and the rotation banks, #614), 09-12-2026 (0.3.0: the
 *                  rotation parameter tables from bytes, for a screen and from a matrix, RPTA and a coefficient table's
 *                  KTCTL, KTAOF and KAst, #615)
 *                  15-12-2026 (0.4.0: the center a table's translation counts from, the table's or one kept apart,
 *                  vdp2_scrn_rotation_matrix_center_set, #825)
 *    Author:       Sebastian Toyos
 *
 *    Janus's setters of vdp2/scrn_funcs.h take a whole format and assert on a value outside its field. These take a
 *    field's value as ST-058-R2 codes it and write the field alone, so a face that hands its caller's values on
 *    (libsgl, #484) gets the field the VDP2 reads, and nothing stops. Where a field is, is vdp2/fields.h's.
 */

#ifndef _JANUS_VDP2_SCRN_FIELDS_H_
#define _JANUS_VDP2_SCRN_FIELDS_H_

/// @file
/// @brief Writes individual VDP2 scroll screen fields in the shadow from raw caller values, without
/// range checks.
/// @details These setters take field values as ST-058-R2 codes them and write the field alone, so a
/// face that hands
/// its caller's values on (libsgl, #484) gets the field the VDP2 reads, and nothing stops. Where a
/// field is, is
/// vdp2/fields.h's. Unlike Janus's setters of vdp2/scrn_funcs.h, they do not assert on a value outside
/// its field.

#include <sys/cdefs.h>

#include <stdint.h>

#include <gamemath/fix16.h>

#include <vdp2/scrn_rotation.h>
#include <vdp2/scrn_shared.h>
#include <vdp2/vram.h>

__BEGIN_DECLS

/// @defgroup VDP2_SCRN_FIELDS VDP2 scroll screen fields
/// @{

/// @brief A screen's character control, its fields of CHCTLA or CHCTLB, in the shadow (#613).
/// @details control is laid out as CHCTLA's low byte holds NBG0's: the character color count in bits 6 to 4, the bit
/// map size in 3 and 2, the bit map enable in 1 and the character size in 0 (ST-058-R2 4.5, Character Control
/// Register, p. 60-63). The screen takes the low bits of each field it has (vdp2/fields.h,
/// vdp2_fields_char_control): NBG1 two bits of the color count, RBG0 one of the bit map size, NBG2 and NBG3 one of
/// the color count and the character size. The register's other bits are kept.
/// @param scroll_screen NBG0 to NBG3 or RBG0.
/// @param control The character control byte.
///
/// ### Example
/// @code{.c}
/// // 256 colours (CHCN, bits 6 to 4) and characters of one cell (bit 0 clear)
/// vdp2_scrn_char_control_set(VDP2_SCRN_NBG0, VDP2_SCRN_CCC_PALETTE_256 << 4);
/// @endcode
extern void vdp2_scrn_char_control_set(vdp2_scrn_t scroll_screen, uint32_t control);

/// @brief A screen's bit map fields of CHCTLA or CHCTLB, in the shadow: its color count, bit map size and bit map
/// enable, the character size kept (#614).
/// @details control is laid out as for @ref vdp2_scrn_char_control_set; its bit 0 (the character size) and the
/// register's other bits are kept. NBG0, NBG1 and RBG0 have bit maps (ST-058-R2 4.9, p. 93).
/// @param scroll_screen NBG0, NBG1 or RBG0.
/// @param control The character control byte.
///
/// ### Example
/// @code{.c}
/// // a 512 by 256 bit map (BMSZ 0, bits 3 and 2) of 32,768 colours (CHCN, bits 6 to 4), on (bit 1)
/// vdp2_scrn_bitmap_control_set(VDP2_SCRN_NBG0, (VDP2_SCRN_CCC_RGB_32768 << 4) | 0x02);
/// @endcode
extern void vdp2_scrn_bitmap_control_set(vdp2_scrn_t scroll_screen, uint32_t control);

/// @brief A bit map's map offset from its address, in the shadow (#614).
/// @details The address's place in VRAM over 20000H, the boundary a bit map starts on (ST-058-R2 4.9, Bit Map
/// Pattern, p. 95; Map Offset Register, p. 85), in the screen's three bits of MPOFN or MPOFR; their fourth bit and the
/// register's other fields are kept. RBG0's bit map is read through rotation parameter A or B (RPMD), each with its
/// own field: VDP2_SCRN_RBG0_PA (or VDP2_SCRN_RBG0) writes A's, VDP2_SCRN_RBG0_PB B's.
/// @param scroll_screen NBG0, NBG1, RBG0, RBG0_PA or RBG0_PB.
/// @param bitmap The bit map's address, the CPU's or its place in VRAM.
///
/// ### Example
/// @code{.c}
/// // NBG0's bit map from VRAM's start
/// vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_NBG0, VDP2_VRAM_ADDR(0, 0));
/// @endcode
extern void vdp2_scrn_bitmap_map_offset_set(vdp2_scrn_t scroll_screen, vdp2_vram_t bitmap);

/// @brief A screen's planes from their addresses, and its map offset from the first plane's, in the shadow (#614).
/// @details Each plane's number is its page: its place in VRAM over the page size, six bits in its byte of the map
/// registers, two planes to a register (ST-058-R2 4.8, Normal Scroll Screen Map Register, p. 87; Rotation Scroll
/// Surface Map Register, p. 89), the register written whole. The map offset register holds one offset a screen, the
/// three bits above the first plane's number (Map Offset Register, p. 85); its fourth bit and the register's other
/// fields are kept. The page size is the one the shadow gives the screen when the call is made (Table 4.8, p. 84):
/// its pattern name data size (bit 15 of its PNCNx or PNCR) and character size (its CHSZ), so the screen's character
/// control and pattern name control come first.
/// @param scroll_screen NBG0 to NBG3, four planes (A to D), or RBG0_PA or RBG0_PB, 16 planes (A to P) of rotation
/// parameter A or B (VDP2_SCRN_RBG0 is A's).
/// @param planes The planes' addresses, the CPU's or their places in VRAM.
///
/// ### Example
/// @code{.c}
/// // after NBG0's character control and pattern name control: its planes A to D, the program's
/// extern const vdp2_vram_t planes[4];
/// vdp2_scrn_map_planes_set(VDP2_SCRN_NBG0, planes);
/// @endcode
extern void vdp2_scrn_map_planes_set(vdp2_scrn_t scroll_screen, const vdp2_vram_t *planes);

/// @brief A screen's planes, and its map offset, from places in VRAM counted in units of 800H bytes, the smallest
/// page (#614).
/// @details As @ref vdp2_scrn_map_planes_set, each unit being the place unit * 800H (vdp2/fields.h,
/// VDP2_FIELDS_MAP_UNIT_SHIFT): a byte names any place of the 512 KB of VRAM a page can start on.
/// @param scroll_screen As for @ref vdp2_scrn_map_planes_set.
/// @param units The planes' places in units, four or 16.
///
/// ### Example
/// @code{.c}
/// // after NBG0's character control and pattern name control: its planes A to D on the pages at
/// // 40000H, 40800H, 41000H and 41800H, in units of 800H
/// const uint8_t units[4] = { 0x80, 0x81, 0x82, 0x83 };
/// vdp2_scrn_map_units_set(VDP2_SCRN_NBG0, units);
/// @endcode
extern void vdp2_scrn_map_units_set(vdp2_scrn_t scroll_screen, const uint8_t *units);

/// @brief A screen's pattern name control register from its control bits, a character pattern's address and a
/// palette's, in the shadow (#614).
/// @details The register is written whole: the pattern name data size, character number supplement mode and
/// supplementary special priority and color calculation bits from control (ST-058-R2 4.6, Pattern Name Control
/// Register, p. 76-77; bits 13 to 10 are no one's and its other bits aren't taken), and with one-word pattern names
/// the supplement of the character pattern's character number and the palette's palette number (vdp2/fields.h,
/// vdp2_fields_pnc_supplement). The supplement's form comes from the shadow when the call is made: the screen's
/// character size and color count (its character control) and the color RAM mode (RAMCTL). With two-word pattern
/// names the supplement isn't read (Figure 4.9, p. 69) and its bits are 0.
/// @param scroll_screen NBG0 to NBG3 or RBG0 (RBG0_PA and RBG0_PB are RBG0's).
/// @param control The register's bits 15, 14, 9 and 8.
/// @param cells The character pattern's address, the CPU's or its place in VRAM.
/// @param colors The palette's address in color RAM, the CPU's or its place.
///
/// ### Example
/// @code{.c}
/// // after NBG0's character control: one-word pattern names, the supplement from the addresses
/// vdp2_scrn_pnc_set(VDP2_SCRN_NBG0, VDP2_FIELDS_PNC_1WORD, VDP2_VRAM_ADDR(1, 0), VDP2_CRAM_ADDR(0));
/// @endcode
extern void vdp2_scrn_pnc_set(vdp2_scrn_t scroll_screen, uint16_t control, vdp2_vram_t cells, vdp2_cram_t colors);

/// What giving a VRAM bank a use for the rotation scroll screen does to the other banks (#614).
typedef enum vdp2_scrn_bank_policy {
    /// The other banks keep their uses, so one use may be in several banks: the default, and what Janus's programs
    /// do (vdp2_vram_usage_set and liblayer2d's rotation planes give each bank the use their caller says).
    VDP2_SCRN_BANK_KEEP,
    /// The use leaves every other bank first: one bank to a use.
    VDP2_SCRN_BANK_MOVE
} vdp2_scrn_bank_policy_t;

/// @brief A VRAM bank's use for the rotation scroll screen, in RAMCTL's shadow (#614).
/// @details The bank that holds address gets usage in its rotation data bank select bits (ST-058-R2 3.2 and 6,
/// RAM Control Register, p. 45 and p. 167); the VDP2 reads RBG0's data only from banks given their use, and nothing
/// stops a use from being in more than one. RAMCTL's other bits are kept.
/// @param address An address in the bank, the CPU's or its place in VRAM.
/// @param usage What the bank holds for RBG0.
/// @param policy VDP2_SCRN_BANK_KEEP, or VDP2_SCRN_BANK_MOVE to take usage from every other bank first.
///
/// ### Example
/// @code{.c}
/// // bank 3 holds RBG0's coefficient table, and no other bank
/// vdp2_scrn_rotation_bank_set(VDP2_VRAM_ADDR(3, 0), VDP2_VRAM_USAGE_TYPE_COEFF_TBL, VDP2_SCRN_BANK_MOVE);
/// @endcode
extern void vdp2_scrn_rotation_bank_set(vdp2_vram_t address, vdp2_vram_usage_type_t usage,
    vdp2_scrn_bank_policy_t policy);

/// @brief A rotation parameter table's longwords from its bytes as VRAM holds them, each one's high byte first, the
/// VDP2's order (ST-058-R2 6.3, Figure 6.3, p. 155) (#615).
/// @param table The table's 24 longwords.
/// @param bytes Its 60H bytes.
///
/// ### Example
/// @code{.c}
/// extern const uint8_t rpt_bytes[0x60];
/// vdp2_scrn_rotation_table_t table;
/// vdp2_scrn_rotation_table_read(table, rpt_bytes);
/// @endcode
extern void vdp2_scrn_rotation_table_read(vdp2_scrn_rotation_table_t table, const uint8_t *bytes);

/// @brief A rotation parameter table that shows the plane as it is, centered on a screen (#615).
/// @details dXst, dYst kept 0 and dX, dY 1.0 and 0 (one dot a dot, one line a line), the matrix A to F the unit one,
/// kx and ky 1.0; the viewpoint and the center the screen's middle, half its width and half its height, at the
/// distance's depth: Pz and Cz are whole dots, so the distance's bits 31 to 16 (Figure 6.3, p. 154-155; the screen's
/// coordinates, p. 147). Xst, Yst, Zst, Mx and My 0. KAst, dKAst and dKAx, the coefficient table's, are kept.
/// @param table The table.
/// @param width The screen's width in dots.
/// @param height Its height in lines.
/// @param distance The viewpoint's distance from the screen, 16.16.
///
/// ### Example
/// @code{.c}
/// vdp2_scrn_rotation_table_t table;
/// vdp2_scrn_rotation_table_init(table, 320, 224, FIX16(1.0));
/// @endcode
extern void vdp2_scrn_rotation_table_init(vdp2_scrn_rotation_table_t table, uint32_t width, uint32_t height,
    fix16_t distance);

/// @brief The rotation parameter table's address, RPTAU and RPTAL, in the shadow (#615).
/// @details The table's place in VRAM in words: bits 18 to 16 in RPTAU's bits 2 to 0, bits 15 to 1 in RPTAL's
/// (vdp2/fields.h; ST-058-R2 6.3, p. 159); the registers' other bits are kept.
/// @param address Table A's address, the CPU's or its place in VRAM (table B is 80H after it).
///
/// ### Example
/// @code{.c}
/// // table A at VRAM page 2, word 0; table B is 80H after it
/// vdp2_scrn_rotation_table_address_set(VDP2_VRAM_ADDR(2, 0));
/// @endcode
extern void vdp2_scrn_rotation_table_address_set(vdp2_vram_t address);

/// @brief A rotation parameter table's matrix and parallel move from a matrix's first two rows and translation,
/// the translation counted from the table's own center (#615, #825).
/// @details A, B, C and D, E, F are the rows (ST-058-R2 6.1, p. 147). The VDP2 adds the center back after the
/// rotation, Xp = A (Px - Cx) + B (Py - Cy) + C (Pz - Cz) + Cx + Mx, so Mx and My are the translation less the
/// table's Cx and Cy: the translation counts from the pivot, and is where the pivot goes. The rest of the table is
/// kept. vdp2_scrn_rotation_matrix_center_set(table, rows, x, y, table[VDP2_FIELDS_RPT_CX_CY]).
/// @param table The table, whose Cx and Cy are read.
/// @param rows The matrix's first row and its second, 16.16.
/// @param x The translation's x, 16.16.
/// @param y The translation's y, 16.16.
///
/// ### Example
/// @code{.c}
/// const fix16_t rows[2][3] = {{FIX16(1.0), FIX16(0.0), FIX16(0.0)},
/// 	{FIX16(0.0), FIX16(1.0), FIX16(0.0)}};
/// vdp2_scrn_rotation_table_t table;
/// vdp2_scrn_rotation_matrix_set(table, rows, FIX16(10.0), FIX16(20.0));
/// @endcode
extern void vdp2_scrn_rotation_matrix_set(vdp2_scrn_rotation_table_t table, const fix16_t rows[2][3], fix16_t x,
    fix16_t y);

/// @brief A rotation parameter table's matrix and parallel move, the translation counted from a center kept apart
/// from the table (#825).
/// @details As vdp2_scrn_rotation_matrix_set, with Mx and My the translation less center's whole x and y instead of
/// the table's Cx and Cy: Mx = x - cx 2^16, My = y - cy 2^16. Xp = A (Px - Cx) + B (Py - Cy) + C (Pz - Cz) + Cx + x
/// - cx (ST-058-R2 6.1, p. 147): with the unit matrix Xp = Px + x - cx whatever Cx is, so the table's Cx and Cy
/// only move the turn's pivot and the unturned picture stays where the translation puts it. With center the
/// table's own Cx and Cy this is vdp2_scrn_rotation_matrix_set.
/// @param table The table, whose Cx and Cy aren't read.
/// @param rows The matrix's first row and its second, 16.16.
/// @param x The translation's x, 16.16.
/// @param y The translation's y, 16.16.
/// @param center The center the translation counts from, a pair as the table's Cx and Cy longword: cx, a signed
/// 	whole number, in bits 31 to 16 and cy in bits 15 to 0 (vdp2_fields_rpt_pair).
///
/// ### Example
/// @code{.c}
/// const fix16_t rows[2][3] = {
/// 	{ FIX16(1.0), FIX16(0.0), FIX16(0.0) }, { FIX16(0.0), FIX16(1.0), FIX16(0.0) }
/// };
/// vdp2_scrn_rotation_table_t table;
/// const uint32_t center = vdp2_fields_rpt_pair(160, 112); // the pivot, the screen's middle
/// vdp2_scrn_rotation_matrix_center_set(table, rows, FIX16(10.0), FIX16(20.0), center);
/// @endcode
extern void vdp2_scrn_rotation_matrix_center_set(vdp2_scrn_rotation_table_t table, const fix16_t rows[2][3],
    fix16_t x, fix16_t y, uint32_t center);

/// @brief A rotation parameter's coefficient table at an address: KTCTL's fields and KTAOF's offset for the
/// parameter in the shadow, and the KAst its table needs (#615).
/// @details control's bits 4 to 0 go to KTCTL's byte for the parameter, RxKTE, RxKDBS, RxKMD and RxKLCE (ST-058-R2
/// 6.4, p. 168-169); the coefficient's number is the address's place in VRAM over its size, 4 bytes or, with
/// RxKDBS, 2 (Figure 6.7), and its bits 18 to 16 go to the parameter's RxKTAOS (p. 169), the rest to KAst
/// (vdp2/fields.h). The registers' other bits are kept.
/// @param scroll_screen VDP2_SCRN_RBG0 or RBG0_PA for rotation parameter A, RBG0_PB for B.
/// @param address The table's address, the CPU's or its place in VRAM.
/// @param control KTCTL's fields for the parameter.
/// @returns KAst for the parameter's rotation parameter table: the number's bits 15 to 0, whole, no fraction.
///
/// ### Example
/// @code{.c}
/// extern const vdp2_vram_t coefficients; // the program's coefficient table in VRAM
/// // RAKTE on: parameter A reads its coefficients, 4-byte entries
/// uint32_t kast = vdp2_scrn_rotation_coeff_set(VDP2_SCRN_RBG0_PA, coefficients, 0x01);
/// @endcode
extern uint32_t vdp2_scrn_rotation_coeff_set(vdp2_scrn_t scroll_screen, vdp2_vram_t address, uint16_t control);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_FIELDS_H_ */
