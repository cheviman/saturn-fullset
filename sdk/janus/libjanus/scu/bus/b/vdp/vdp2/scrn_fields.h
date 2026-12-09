/**
 *    Name:         scrn_fields.h
 *    Description:  A scroll screen's fields written alone in the shadow from values as the manual codes them, with
 *                  no check of what the caller gives: a value's bits past a field aren't written (#613); a screen's
 *                  maps, pattern name control and bit map from addresses, and a bank's use (#614)
 *    Version:      0.2.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026 (0.2.0: maps, pages, bit maps and the rotation banks, #614)
 *    Author:       Sebastian Toyos
 *
 *    Janus's setters of vdp2/scrn_funcs.h take a whole format and assert on a value outside its field. These take a
 *    field's value as ST-058-R2 codes it and write the field alone, so a face that hands its caller's values on
 *    (libsgl, #484) gets the field the VDP2 reads, and nothing stops. Where a field is, is vdp2/fields.h's.
 */

#ifndef _JANUS_VDP2_SCRN_FIELDS_H_
#define _JANUS_VDP2_SCRN_FIELDS_H_

#include <sys/cdefs.h>

#include <stdint.h>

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
extern void vdp2_scrn_char_control_set(vdp2_scrn_t scroll_screen, uint32_t control);

/// @brief A screen's bit map fields of CHCTLA or CHCTLB, in the shadow: its color count, bit map size and bit map
/// enable, the character size kept (#614).
/// @details control is laid out as for @ref vdp2_scrn_char_control_set; its bit 0 (the character size) and the
/// register's other bits are kept. NBG0, NBG1 and RBG0 have bit maps (ST-058-R2 4.9, p. 93).
/// @param scroll_screen NBG0, NBG1 or RBG0.
/// @param control The character control byte.
extern void vdp2_scrn_bitmap_control_set(vdp2_scrn_t scroll_screen, uint32_t control);

/// @brief A bit map's map offset from its address, in the shadow (#614).
/// @details The address's place in VRAM over 20000H, the boundary a bit map starts on (ST-058-R2 4.9, Bit Map
/// Pattern, p. 95; Map Offset Register, p. 85), in the screen's three bits of MPOFN or MPOFR; their fourth bit and the
/// register's other fields are kept. RBG0's bit map is read through rotation parameter A or B (RPMD), each with its
/// own field: VDP2_SCRN_RBG0_PA (or VDP2_SCRN_RBG0) writes A's, VDP2_SCRN_RBG0_PB B's.
/// @param scroll_screen NBG0, NBG1, RBG0, RBG0_PA or RBG0_PB.
/// @param bitmap The bit map's address, the CPU's or its place in VRAM.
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
extern void vdp2_scrn_map_planes_set(vdp2_scrn_t scroll_screen, const vdp2_vram_t *planes);

/// @brief A screen's planes, and its map offset, from places in VRAM counted in units of 800H bytes, the smallest
/// page (#614).
/// @details As @ref vdp2_scrn_map_planes_set, each unit being the place unit * 800H (vdp2/fields.h,
/// VDP2_FIELDS_MAP_UNIT_SHIFT): a byte names any place of the 512 KB of VRAM a page can start on.
/// @param scroll_screen As for @ref vdp2_scrn_map_planes_set.
/// @param units The planes' places in units, four or 16.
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
extern void vdp2_scrn_rotation_bank_set(vdp2_vram_t address, vdp2_vram_usage_type_t usage,
    vdp2_scrn_bank_policy_t policy);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_SCRN_FIELDS_H_ */
