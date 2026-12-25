/**
 *    Name:         access.h
 *    Description:  The VDP2's VRAM access timings (#484, #531): the access commands a cycle pattern register holds,
 *                  how many reads each scroll screen needs in a cycle, and which timings a character pattern read
 *                  may take after its pattern name read, from ST-058-R2 3.2, as pure functions of values; and a
 *                  placement of the normal scroll screens' reads within them, as an option (#616).
 *    Version:      0.5.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.5.0: #1040 and #1039 joined);
 *                  25-12-2026 (0.4.0: a placement with each screen's reads in the banks its data is in, a bit map's size,
 *                  and p. 33's free character reads after a pattern name read in T0, #1040);
 *                  25-12-2026 (0.3.1: VDP2_ACCESS_FILL_CPU leaves no CPU timing where the other half reads, #1039);
 *                  22-12-2026 (0.3.0: the color counts a reduction allows and Table 5.2's hidden screens, which the
 *                  placement refuses, #673);
 *                  18-12-2026 (0.2.3: an example for every function, #44);
 *                  08-12-2026, 09-12-2026 (0.2.0: the timings at a resolution, the manual's table whole, and the
 *                  placement's types and calls, vdp2_access.c, #616), 09-12-2026 (0.2.1: the F fill a choice, Sebas's
 *                  ruling, #616), 13-12-2026 (0.2.2: the cycle pattern register cited from its section, 3.3 p. 39; 3.2
 *                  was its figure's number)
 *    Author:       Sebastian Toyos
 *
 *    The hardware's rules, and one way of choosing a pattern within them: which pattern a program uses is the
 *    program's, written by hand (vdp2/vram.h's vdp2_vram_cycp_set, Janus's default) or placed by
 *    vdp2_access_place, whose way of choosing is the one SGL's slScrAutoDisp has (spec/sgl/scroll.md; libsgl calls
 *    its steps with SGL's errors on top). The inline functions keep no state, write no register and check nothing
 *    they are given; of the calls, vdp2_access_setup_get reads Janus's copy of the registers and
 *    vdp2_access_cycp_write and vdp2_access_place write it. Only <stdint.h> and <stdbool.h> are included, so the
 *    PC builds it too (sdk/tests/sgl_registers.py compiles libsgl's scroll module against it, and
 *    sdk/tests/access_place.py the placement).
 */

#ifndef _JANUS_VDP2_ACCESS_H_
#define _JANUS_VDP2_ACCESS_H_

/// @file
/// @brief The VDP2's VRAM access timings: access commands a cycle pattern register holds, how many
/// reads each
/// scroll screen needs in a cycle, the timings a character pattern read may take after its pattern name
/// read,
/// and a placement of the normal scroll screens' reads within them, as pure functions and calls.

#include <stdbool.h>
#include <stdint.h>

/// @defgroup VDP2_ACCESS VDP2 VRAM access timings
/// @{

/* -- Access commands (ST-058-R2 3.2, Table 3.5, p.40) -- */

/// @brief The access code 0x0: an NBG0 pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_PNDR_NBG0   0x0 /* NBG0 pattern name data read */
/// @brief The access code 0x1: an NBG1 pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_PNDR_NBG1   0x1 /* NBG1 pattern name data read */
/// @brief The access code 0x2: an NBG2 pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_PNDR_NBG2   0x2 /* NBG2 pattern name data read */
/// @brief The access code 0x3: an NBG3 pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_PNDR_NBG3   0x3 /* NBG3 pattern name data read */
/// @brief The access code 0x4: an NBG0 character pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_CHPNDR_NBG0 0x4 /* NBG0 character pattern name data read */
/// @brief The access code 0x5: an NBG1 character pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_CHPNDR_NBG1 0x5 /* NBG1 character pattern name data read */
/// @brief The access code 0x6: an NBG2 character pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_CHPNDR_NBG2 0x6 /* NBG2 character pattern name data read */
/// @brief The access code 0x7: an NBG3 character pattern name data read in a cycle timing.
#define VDP2_VRAM_CYCP_CHPNDR_NBG3 0x7 /* NBG3 character pattern name data read */
/// @brief The access code 0xC: an NBG0 vertical cell scroll table data read in a cycle timing.
#define VDP2_VRAM_CYCP_VCSTDR_NBG0 0xC /* NBG0 vertical cell scroll table data read */
/// @brief The access code 0xD: an NBG1 vertical cell scroll table data read in a cycle timing.
#define VDP2_VRAM_CYCP_VCSTDR_NBG1 0xD /* NBG0 vertical cell scroll table data read */
/// @brief The access code 0xE: a CPU read or write in a cycle timing.
#define VDP2_VRAM_CYCP_CPU_RW      0xE /* CPU read/write */
/// @brief The access code 0xF: no access in a cycle timing.
#define VDP2_VRAM_CYCP_NO_ACCESS   0xF /* No access */

/* Pattern name data read */
/// @brief The pattern name data read code for NBG @p n, 0 to 3.
/// @param n The NBG number, masked to 0 to 3.
#define VDP2_VRAM_CYCP_PNDR(n) ((n) & 0x03)

/* Character pattern name data read */
/// @brief The character pattern name data read code for NBG @p n, 0 to 3.
/// @param n The NBG number, masked to 0 to 3.
#define VDP2_VRAM_CYCP_CHPNDR(n)        (((n) & 0x03) + 0x04)

/* Vertical cell scroll table data read */
/// @brief The vertical cell scroll table data read code for NBG @p n, 0 or 1.
/// @param n The NBG number, masked to 0 or 1.
#define VDP2_VRAM_CYCP_VCSTDR(n)        (((n) & 0x01) + 0x0C)

/* -- Timings -- */

/// A cycle has eight access timings, T0 to T7, in normal mode, and the registers take only T0 to T3 in hi-res and
/// exclusive monitor modes (ST-058-R2 3.2, Figure 3.3, p.33: "register enabled range").
#define VDP2_ACCESS_TIMINGS		8
/// @brief The number of cycle timings in hi-res and exclusive monitor modes: 4.
#define VDP2_ACCESS_TIMINGS_HIRES	4

/// TVMD's HRESO (bits 2 to 0): 2 and 3 are hi-res (640 and 704 dots), 4 to 7 exclusive monitor (ST-058-R2 2.4,
/// TV Screen Mode Register; Table 2.1).
#define VDP2_ACCESS_TVMD_HRESO_MASK	0x0007
/// @brief The TVMD HRESO value for hi-res (640 or 704 dots): HRESO 2 or 3.
#define VDP2_ACCESS_HRESO_HIRES		0x0002	/* 640 or 704 dots: HRESO 2 or 3 */
/// @brief The TVMD HRESO value for exclusive monitor modes: HRESO 4 to 7.
#define VDP2_ACCESS_HRESO_EXCLUSIVE	0x0004	/* HRESO 4 to 7 */

/// A cycle pattern register holds four timings, the first in bits 15 to 12 (ST-058-R2 3.3, VRAM Cycle Pattern
/// Register, p. 39, VCP0A0 to VCP7B1): CYCxxL T0 to T3, CYCxxU T4 to T7.
#define VDP2_ACCESS_CODE_BITS		4
/// @brief The mask 0xF for a single access code within a cycle pattern register.
#define VDP2_ACCESS_CODE_MASK		0xF
/// @brief The number of access timings packed into one cycle pattern register: 4.
#define VDP2_ACCESS_TIMINGS_PER_REG	4

/// The register of four timings from codes[first] on.
/// @param codes The array of access codes, indexed by timing.
/// @param first The index of the first timing to pack into the register.
/// @return A 16-bit register with four 4-bit access codes, first timing in bits 15 to 12.
///
/// ### Example
/// @code{.c}
/// uint8_t codes[VDP2_ACCESS_TIMINGS] = {
/// 	VDP2_VRAM_CYCP_PNDR_NBG0, VDP2_VRAM_CYCP_PNDR_NBG1,
/// 	VDP2_VRAM_CYCP_CHPNDR_NBG0, VDP2_VRAM_CYCP_CHPNDR_NBG1,
/// 	VDP2_VRAM_CYCP_CPU_RW, VDP2_VRAM_CYCP_NO_ACCESS,
/// 	VDP2_VRAM_CYCP_NO_ACCESS, VDP2_VRAM_CYCP_NO_ACCESS
/// };
/// uint16_t reg = vdp2_access_pack(codes, 0);
/// @endcode
static inline uint16_t
vdp2_access_pack(const uint8_t *codes, uint32_t first)
{
	uint16_t reg = 0;

	for (uint32_t k = 0; k < VDP2_ACCESS_TIMINGS_PER_REG; k++) {
		reg = (uint16_t)((reg << VDP2_ACCESS_CODE_BITS) | (codes[first + k] & VDP2_ACCESS_CODE_MASK));
	}

	return reg;
}

/* -- Reads a scroll screen needs in a cycle -- */

/// The reduction setting, as a shift of the reads it multiplies: x1, x1/2, x1/4 (ST-058-R2 3.2, Table 3.2, p.33:
/// 1, 2 and 4 pattern name reads).
#define VDP2_ACCESS_REDUCTION_NONE	0
/// @brief The reduction setting for half the reads: the shift 1, doubling the reads.
#define VDP2_ACCESS_REDUCTION_HALF	1
/// @brief The reduction setting for quarter the reads: the shift 2, quadrupling the reads.
#define VDP2_ACCESS_REDUCTION_QUARTER	2

/// A character color count as the CHCTLA/CHCTLB fields code it (NxCHCN): 16, 256, 2048, 32,768 and 16,770,000
/// colors; NBG0's codes 5 to 7 are reserved (ST-058-R2 4.5, Character Control Register).
#define VDP2_ACCESS_CHCN_16		0
/// @brief The character color count code 1: 256 colors.
#define VDP2_ACCESS_CHCN_256		1
/// @brief The character color count code 2: 2,048 colors.
#define VDP2_ACCESS_CHCN_2048		2
/// @brief The character color count code 3: 32,768 colors.
#define VDP2_ACCESS_CHCN_32768		3
/// @brief The character color count code 4: 16,770,000 colors.
#define VDP2_ACCESS_CHCN_16M		4
/// @brief The number of character color count entries: 5.
#define VDP2_ACCESS_CHCN_COUNT		5

/// Pattern name reads in a cycle (Table 3.2, p.33).
/// @param reduction The reduction shift: 0 for x1, 1 for x1/2, 2 for x1/4.
/// @return The number of pattern name reads in a cycle: 1, 2 or 4.
///
/// ### Example
/// @code{.c}
/// uint32_t reads = vdp2_access_pnd_reads(VDP2_ACCESS_REDUCTION_NONE);
/// @endcode
static inline uint32_t
vdp2_access_pnd_reads(uint32_t reduction)
{
	return 1UL << reduction;
}

/// Character (or bit map) pattern reads in a cycle (Table 3.3, p.34): 1, 2, 4, 4 and 8 at x1 by the color count,
/// and the reduction multiplies them as it does the pattern name reads (16 colors 2 at x1/2 and 4 at x1/4, 256
/// colors 4 at x1/2). The table has no number for the other reductions of 256 colors and above, which the manual
/// doesn't allow (vdp2_access_reduction_allows); this gives them the same product, and refusing them is the
/// caller's.
/// @param chcn The character color count as VDP2_ACCESS_CHCN_*.
/// @param reduction The reduction shift: 0 for x1, 1 for x1/2, 2 for x1/4.
/// @return The number of character pattern reads in a cycle at x1, shifted by @p reduction.
///
/// ### Example
/// @code{.c}
/// uint32_t reads = vdp2_access_cpd_reads(VDP2_ACCESS_CHCN_256, VDP2_ACCESS_REDUCTION_HALF);
/// @endcode
static inline uint32_t
vdp2_access_cpd_reads(uint32_t chcn, uint32_t reduction)
{
	static const uint8_t at_x1[VDP2_ACCESS_CHCN_COUNT] = { 1, 2, 4, 4, 8 };

	return (uint32_t)at_x1[chcn % VDP2_ACCESS_CHCN_COUNT] << reduction;
}

/* -- What a reduction takes -- */

/// The NBG a screen's reduction hides is this many after it: NBG0's is NBG2, NBG1's is NBG3 (Table 5.2, p. 130).
#define VDP2_ACCESS_HIDDEN_NBG_STEP	2

/// Whether the VDP2 allows a color count at a reduction: up to 1/2 takes 16 or 256 colors, up to 1/4 16 colors, a bit
/// map's as a cell screen's (ST-058-R2 5.2, Reduction Enable Register, p. 129).
/// @param chcn The color count as VDP2_ACCESS_CHCN_*.
/// @param reduction The reduction shift: 0 for x1, 1 for x1/2, 2 for x1/4.
/// @return True when the manual allows it.
///
/// ### Example
/// @code{.c}
/// bool allowed = vdp2_access_reduction_allows(VDP2_ACCESS_CHCN_256, VDP2_ACCESS_REDUCTION_QUARTER); // false
/// @endcode
static inline bool
vdp2_access_reduction_allows(uint32_t chcn, uint32_t reduction)
{
	return (reduction == VDP2_ACCESS_REDUCTION_NONE) || (chcn == VDP2_ACCESS_CHCN_16) ||
	    ((reduction == VDP2_ACCESS_REDUCTION_HALF) && (chcn == VDP2_ACCESS_CHCN_256));
}

/// The screens that can't be displayed because of one screen's reduction, bit n for NBGn (ST-058-R2 Table 5.2,
/// p. 130): NBG0 up to 1/4, or up to 1/2 at 256 colors, hides NBG2; NBG1 hides NBG3 the same way. NBG2 and NBG3
/// have no reduction and hide none.
/// @param nbg The screen reduced, 0 to 3.
/// @param chcn Its color count as VDP2_ACCESS_CHCN_*.
/// @param reduction Its reduction shift: 0 for x1, 1 for x1/2, 2 for x1/4.
/// @return The bit of the screen it hides, or 0.
///
/// ### Example
/// @code{.c}
/// uint32_t hidden = vdp2_access_hidden_nbgs(0, VDP2_ACCESS_CHCN_16, VDP2_ACCESS_REDUCTION_QUARTER); // NBG2
/// @endcode
static inline uint32_t
vdp2_access_hidden_nbgs(uint32_t nbg, uint32_t chcn, uint32_t reduction)
{
	const bool takes = (reduction == VDP2_ACCESS_REDUCTION_QUARTER) ||
	    ((reduction == VDP2_ACCESS_REDUCTION_HALF) && (chcn == VDP2_ACCESS_CHCN_256));

	return ((nbg < VDP2_ACCESS_HIDDEN_NBG_STEP) && takes) ? (1UL << (nbg + VDP2_ACCESS_HIDDEN_NBG_STEP)) : 0;
}

/// The timings a character pattern read may take after a pattern name read in timing pnd, bit n for Tn (Table 3.4,
/// p.34). Eight timings: after T0, T0 to T2 and T4 to T7; T1, T0 to T3 and T5 to T7; T2, T0 to T3, T6 and T7;
/// T3, T0 to T3 and T7; T4, T0 to T3; T5, T1 to T3; T6, T2 and T3; T7, T3. Four timings: after T0, T0 to T2;
/// T1, T1 to T3; T2, T0, T2 and T3; T3, T0, T1 and T3.
/// @param pnd The timing of the pattern name read, 0 to VDP2_ACCESS_TIMINGS - 1.
/// @param hires True for four timings (hi-res or exclusive monitor), false for eight.
/// @return A bitmask of the timings a character pattern read may take, bit n for Tn, or 0 when pnd is
/// out of range.
///
/// ### Example
/// @code{.c}
/// uint32_t mask = vdp2_access_cpd_timings(0, false);
/// @endcode
static inline uint32_t
vdp2_access_cpd_timings(uint32_t pnd, bool hires)
{
	static const uint8_t normal[VDP2_ACCESS_TIMINGS] = { 0xF7, 0xEF, 0xCF, 0x8F, 0x0F, 0x0E, 0x0C, 0x08 };
	static const uint8_t four[VDP2_ACCESS_TIMINGS_HIRES] = { 0x07, 0x0E, 0x0D, 0x0B };

	if (hires) {
		return (pnd < VDP2_ACCESS_TIMINGS_HIRES) ? four[pnd] : 0;
	}

	return (pnd < VDP2_ACCESS_TIMINGS) ? normal[pnd] : 0;
}

/// The timings a cycle has at a resolution, from TVMD: four in hi-res and exclusive monitor modes (HRESO 2 to 7),
/// eight otherwise (Figure 3.3, p.33).
/// @param tvmd The TVMD register value.
/// @return VDP2_ACCESS_TIMINGS_HIRES (4) when HRESO is 2 to 7, VDP2_ACCESS_TIMINGS (8) otherwise.
///
/// ### Example
/// @code{.c}
/// uint32_t timings = vdp2_access_timings(0x0000);
/// @endcode
static inline uint32_t
vdp2_access_timings(uint16_t tvmd)
{
	return ((tvmd & VDP2_ACCESS_TVMD_HRESO_MASK) >= VDP2_ACCESS_HRESO_HIRES) ? VDP2_ACCESS_TIMINGS_HIRES :
	    VDP2_ACCESS_TIMINGS;
}

/// The manual's table whole for @p timings (4 or 8): one byte for each timing of a pattern name read, the timings
/// a character read may take after it, as vdp2_access_cpd_timings gives them (Table 3.4, p.34).
/// @param timings VDP2_ACCESS_TIMINGS (8) or VDP2_ACCESS_TIMINGS_HIRES (4).
/// @param after A caller-allocated array of at least VDP2_ACCESS_TIMINGS bytes, filled on return.
///
/// ### Example
/// @code{.c}
/// uint8_t after[VDP2_ACCESS_TIMINGS];
/// vdp2_access_after_get(VDP2_ACCESS_TIMINGS, after);
/// @endcode
static inline void
vdp2_access_after_get(uint32_t timings, uint8_t *after)
{
	for (uint32_t pnd = 0; pnd < VDP2_ACCESS_TIMINGS; pnd++) {
		after[pnd] = (uint8_t)vdp2_access_cpd_timings(pnd, timings == VDP2_ACCESS_TIMINGS_HIRES);
	}
}

/// The same table with what p. 33 adds for NBG0 and NBG1, and only for them: after a pattern name read of theirs in
/// T0, a character read of the screen may take any timing, in any bank, so T3 too, which Table 3.4 leaves out.
//? The sentence names no resolution. It is taken for eight timings, where SGL's slScrAutoDisp follows it
//? (spec/sgl/scroll.md, #934); with four, Table 3.4's hi-res row stays. Not measured on the console: a program that
//? wants what both descriptions allow keeps vdp2_access_after_get's table, as vdp2_access_place_data does.
/// @param timings VDP2_ACCESS_TIMINGS (8) or VDP2_ACCESS_TIMINGS_HIRES (4).
/// @param after A caller-allocated array of at least VDP2_ACCESS_TIMINGS bytes, filled on return.
///
/// ### Example
/// @code{.c}
/// uint8_t after[VDP2_ACCESS_TIMINGS];
/// vdp2_access_after_t0_free_get(VDP2_ACCESS_TIMINGS, after); // NBG0's or NBG1's: after[0] is 0xFF
/// @endcode
static inline void
vdp2_access_after_t0_free_get(uint32_t timings, uint8_t *after)
{
	vdp2_access_after_get(timings, after);
	if (timings == VDP2_ACCESS_TIMINGS) {
		after[0] = (uint8_t)((1U << VDP2_ACCESS_TIMINGS) - 1);
	}
}

/* -- A placement of the normal scroll screens' reads, an option (#616) -- */

/// The NBGs, and the VRAM a placement gives each: VRAM-A NBG2's and NBG3's reads, VRAM-B NBG0's and NBG1's. Which
/// bank holds a screen's maps and characters is the program's; this is the placement's choice (SGL's
/// slScrAutoDisp's), so a program that uses it keeps NBG0's and NBG1's in VRAM-B and NBG2's and NBG3's in VRAM-A.
#define VDP2_ACCESS_NBG_COUNT		4
/// @brief The number of normal scroll screens a placement gives each VRAM.
#define VDP2_ACCESS_NBG_PER_VRAM	2
/// @brief The index of VRAM-A in a placement: 0, holding NBG2 and NBG3.
#define VDP2_ACCESS_VRAM_A		0
/// @brief The index of VRAM-B in a placement: 1, holding NBG0 and NBG1.
#define VDP2_ACCESS_VRAM_B		1
/// @brief The number of VRAMs a placement addresses: 2.
#define VDP2_ACCESS_VRAM_COUNT		2
/// @brief The first NBG index a placement assigns to VRAM-A: 2 (NBG2 and NBG3).
#define VDP2_ACCESS_FIRST_NBG_A		2
/// @brief The first NBG index a placement assigns to VRAM-B: 0 (NBG0 and NBG1).
#define VDP2_ACCESS_FIRST_NBG_B		0

/// The four cycle pattern registers in their order, VRAM-A's halves and then VRAM-B's (CYCA0, CYCA1, CYCB0 and
/// CYCB1, ST-058-R2 3.3, VRAM Cycle Pattern Register, p. 39).
#define VDP2_ACCESS_HALVES		4
/// @brief The number of cycle pattern register halves a placement gives each VRAM: 2.
#define VDP2_ACCESS_HALVES_PER_VRAM	2
/// @brief The index of the first half of VRAM-A's cycle pattern registers: 0 (CYCA0).
#define VDP2_ACCESS_HALF_A0		0
/// @brief The index of the second half of VRAM-A's cycle pattern registers: 1 (CYCA1).
#define VDP2_ACCESS_HALF_A1		1
/// @brief The index of the first half of VRAM-B's cycle pattern registers: 2 (CYCB0).
#define VDP2_ACCESS_HALF_B0		2
/// @brief The index of the second half of VRAM-B's cycle pattern registers: 3 (CYCB1).
#define VDP2_ACCESS_HALF_B1		3

/// A normal scroll screen as a placement takes it.
typedef struct vdp2_access_screen {
	/// @brief The NBG number, 0 to 3, which names the access commands the screen reads with.
	uint8_t nbg;		/* 0 to 3: the access commands it reads with */
	/// @brief True when the screen's reads are placed.
	bool on;		/* its reads are placed */
	/// @brief True when the screen is a bit map: no pattern name reads, and its character reads may take
	/// any timing.
	bool bitmap;		/* no pattern name reads, and its character reads may take any timing */
	/// @brief The character color count as VDP2_ACCESS_CHCN_*, or a reserved code (NBG0's 5 to 7),
	/// which no placement takes.
	uint8_t chcn;		/* VDP2_ACCESS_CHCN_*, or a reserved code (NBG0's 5 to 7), which no placement takes */
	/// @brief The reduction setting as VDP2_ACCESS_REDUCTION_*, which multiplies the reads the screen
	/// needs.
	uint8_t reduction;	/* VDP2_ACCESS_REDUCTION_* */
	/// @brief A bit map's size as NxBMSZ codes it (vdp2_access_bitmap_halves); nothing looks at a cell
	/// screen's.
	uint8_t size;		/* NxBMSZ, CHCTLA bits 3 and 2 or 11 and 10 */
} vdp2_access_screen_t;

/// What a placement reads of the VDP2's settings (vdp2_access_setup_get).
typedef struct vdp2_access_setup {
	/// @brief The number of timings a cycle has at the resolution, from TVMD: 4 or 8.
	uint32_t timings;				/* vdp2_access_timings of TVMD */
	/// @brief RAMCTL's VRAMD and VRBMD, one bool per VRAM: true when the VRAM is split.
	bool split[VDP2_ACCESS_VRAM_COUNT];		/* RAMCTL's VRAMD and VRBMD */
	/// @brief The four normal scroll screens as a placement takes them, indexed by NBG.
	vdp2_access_screen_t screen[VDP2_ACCESS_NBG_COUNT];
} vdp2_access_setup_t;

/// Where a screen's data is, for a placement by bank (#1040): each a bit for each half, bit VDP2_ACCESS_HALF_A0 to
/// VDP2_ACCESS_HALF_B1. An address's half is its bank, vdp2_fields_vram_bank's. Data in more than one half is read at
/// the same timing in each.
typedef struct vdp2_access_data {
	/// @brief The halves the screen's pattern name tables are in; nothing looks at a bit map's.
	uint8_t pnd;
	/// @brief The halves its character patterns are in, or its bit map (vdp2_access_bitmap_halves).
	uint8_t cpd;
} vdp2_access_data_t;

/// The codes of the four cycle pattern registers, eight timings each, T0 first.
typedef struct vdp2_access_pattern {
	/// @brief The codes of the four cycle pattern registers, eight timings each, T0 first.
	uint8_t half[VDP2_ACCESS_HALVES][VDP2_ACCESS_TIMINGS];
} vdp2_access_pattern_t;

/// The register of a split VRAM that takes its row: the first half's (A0 or B0) or the second's (A1 or B1), where
/// the screens' maps and characters are. A VRAM that isn't split is read through its first (p.33).
typedef enum vdp2_access_row_in {
	/// @brief The row goes in the first half of the VRAM (CYCA0 or CYCB0).
	VDP2_ACCESS_ROW_IN_FIRST,
	/// @brief The row goes in the second half of the VRAM (CYCA1 or CYCB1), when split.
	VDP2_ACCESS_ROW_IN_SECOND
} vdp2_access_row_in_t;

/// What a split VRAM's timings without a read get.
typedef enum vdp2_access_fill {
	/// The CPU's (E) in both halves, but no access (F) in the other half where the row reads: the default. On the
	/// console a CPU timing in one half of a split VRAM takes the read the other half has there, and that screen
	/// isn't displayed (docs/decisions.md, #348, #1039).
	VDP2_ACCESS_FILL_CPU,
	/// No access (F) in the row's timing right after its last code that isn't E (none when that is T7), and in
	/// the other half wherever the row then has a code that isn't E; E elsewhere. SGL's slScrAutoDisp's, a choice
	/// (Sebas's ruling of 09-12-2026, #616).
	VDP2_ACCESS_FILL_NO_ACCESS
} vdp2_access_fill_t;

/// The bits NxBMSZ has: 0 is 512 by 256 dots, 1 512 by 512, 2 1024 by 256 and 3 1024 by 512 (ST-058-R2 4.5,
/// Character Control Register).
#define VDP2_ACCESS_BITMAP_SIZE_MASK	0x3
/// @brief Bit 0 of NxBMSZ: 512 lines, not 256.
#define VDP2_ACCESS_BITMAP_SIZE_512V	0x1
/// @brief Bit 1 of NxBMSZ: 1024 dots a line, not 512.
#define VDP2_ACCESS_BITMAP_SIZE_1024H	0x2

/// @brief The halves a bit map takes from half @p first on, as vdp2_access_data_t has them, up to VRAM-B1. It starts
/// where a half does (the boundary is 20000H, p. 95), and 512 by 256 dots of 256 colors fill one, 128 KB.
/// @param first The half of the bit map's address, 0 to 3 (vdp2_fields_vram_bank).
/// @param chcn The color count as VDP2_ACCESS_CHCN_*.
/// @param size The size as NxBMSZ codes it, 0 to 3.
/// @return A bit for each half.
///
/// ### Example
/// @code{.c}
/// uint32_t halves = vdp2_access_bitmap_halves(VDP2_ACCESS_HALF_B0, VDP2_ACCESS_CHCN_32768, 0); // B0 and B1
/// @endcode
static inline uint32_t
vdp2_access_bitmap_halves(uint32_t first, uint32_t chcn, uint32_t size)
{
	/* In 64 KB, half a half: 512 by 256 dots of 4, 8, 16, 16 and 32 bits (Table 4.11, p. 95). */
	static const uint8_t at_512x256[VDP2_ACCESS_CHCN_COUNT] = { 1, 2, 4, 4, 8 };
	const uint32_t shift = (((size & VDP2_ACCESS_BITMAP_SIZE_512V) != 0) ? 1U : 0U) +
	    (((size & VDP2_ACCESS_BITMAP_SIZE_1024H) != 0) ? 1U : 0U);
	const uint32_t count = (((uint32_t)at_512x256[chcn % VDP2_ACCESS_CHCN_COUNT] << shift) + 1) / 2;

	return (((1UL << count) - 1) << first) & ((1UL << VDP2_ACCESS_HALVES) - 1);
}

/// @brief The halves whose registers the VDP2 reads @p halves through: a VRAM that isn't split is read whole through
/// its first half's (ST-058-R2 3.2, p. 33).
/// @param halves A bit for each half, as vdp2_access_data_t has them.
/// @param split RAMCTL's VRAMD and VRBMD, one bool for each VRAM (vdp2_access_setup_t's split).
/// @return A bit for each half.
///
/// ### Example
/// @code{.c}
/// const bool split[VDP2_ACCESS_VRAM_COUNT] = { true, false };
/// uint32_t read = vdp2_access_halves_read(1U << VDP2_ACCESS_HALF_B1, split); // B0's register
/// @endcode
static inline uint32_t
vdp2_access_halves_read(uint32_t halves, const bool *split)
{
	uint32_t read = 0;

	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		if ((halves & (1UL << h)) != 0) {
			read |= 1UL << (split[h / VDP2_ACCESS_HALVES_PER_VRAM] ? h : (h & ~1UL));
		}
	}

	return read;
}

/// @brief The placement's settings from Janus's copy of TVMD, RAMCTL, CHCTLA, CHCTLB and ZMCTL, with the NBGs of
/// @p screens (bit n for NBGn) on.
/// @param screens Bit n set for each NBGn whose reads are placed.
/// @param setup A caller-allocated struct, filled on return from Janus's register copy.
///
/// ### Example
/// @code{.c}
/// vdp2_access_setup_t setup;
/// vdp2_access_setup_get(0x03, &setup); // what a placement of NBG0 and NBG1 reads
/// if (setup.split[0]) {
/// 	// VRAM-A is two banks
/// }
/// @endcode
extern void vdp2_access_setup_get(uint32_t screens, vdp2_access_setup_t *setup);

/// @brief A VRAM's row: the reads of @p count screens in order, placed in @p timings timings (4 or 8).
/// @param after The timings a character read may take after its pattern name read in each timing, one byte each,
/// or NULL for the manual's (vdp2_access_after_get).
/// @param row Each timing's code: the read placed there, E where none is.
/// @param tried NULL, or each timing's last code the search wrote there, E where it wrote none: a timing a read
/// left keeps the read's code there.
/// @returns false when there is no pattern: a reserved color count, more reads than timings, or no timing left for
/// the first read; @p row is then all E.
/// @param screens The screens whose reads are placed, @p count of them in order.
/// @param count The number of entries in @p screens.
/// @param timings VDP2_ACCESS_TIMINGS (8) or VDP2_ACCESS_TIMINGS_HIRES (4).
///
/// ### Example
/// @code{.c}
/// static vdp2_access_screen_t screens[VDP2_ACCESS_NBG_PER_VRAM] = {
/// 	{ 0, true, false, VDP2_ACCESS_CHCN_256, VDP2_ACCESS_REDUCTION_NONE },
/// 	{ 1, true, false, VDP2_ACCESS_CHCN_16, VDP2_ACCESS_REDUCTION_NONE }
/// };
/// uint8_t row[VDP2_ACCESS_TIMINGS], tried[VDP2_ACCESS_TIMINGS];
/// vdp2_access_pattern_t pattern;
/// if (vdp2_access_row_place(screens, VDP2_ACCESS_NBG_PER_VRAM, VDP2_ACCESS_TIMINGS, NULL, row, tried))
/// 	vdp2_access_vram_rows(&pattern, VDP2_ACCESS_VRAM_B, row, false,
/// 	    VDP2_ACCESS_ROW_IN_FIRST, VDP2_ACCESS_FILL_CPU);
/// @endcode
extern bool vdp2_access_row_place(const vdp2_access_screen_t *screens, uint32_t count, uint32_t timings,
    const uint8_t *after, uint8_t *row, uint8_t *tried);

/// @brief The reads of @p count screens in order, each in the halves its data is in (@p data), placed in @p timings
/// timings (4 or 8) (#1040). The screens are placed as one: each read takes the earliest timing that is free in all
/// its halves and, for a cell screen's character read, that @p after allows after its pattern name read in whichever
/// half. When a read has none, the reads before it move on to their next ones.
/// @param screens The screens whose reads are placed, @p count of them in order.
/// @param data Where each screen's data is, as the registers are read (vdp2_access_halves_read).
/// @param count The number of screens, VDP2_ACCESS_NBG_COUNT at most.
/// @param timings VDP2_ACCESS_TIMINGS (8) or VDP2_ACCESS_TIMINGS_HIRES (4).
/// @param after NULL, or for each screen the timings a character read may take after its pattern name read in each
/// timing, as vdp2_access_row_place takes them; NULL for a screen is the manual's (vdp2_access_after_get).
/// @param pattern Each half's codes: the reads placed there, E where there is none.
/// @param tried NULL, or each timing's last code when every timing is tried one by one from the last read back: the
/// reads placed, and the reads tried in a timing none has in the end. Those are looked for in
/// VDP2_ACCESS_TRIED_STEPS steps at most; past them @p tried is @p pattern.
/// @returns false when there is no placement: a reserved color count, data in no half, more reads in a half than
/// timings, or no timings @p after allows; @p pattern and @p tried are all E then.
///
/// ### Example
/// @code{.c}
/// // NBG0's pattern names in A0 and its characters in B1, NBG3 whole in B1, in eight timings
/// static const vdp2_access_screen_t screens[2] = {
/// 	{ 0, true, false, VDP2_ACCESS_CHCN_256, VDP2_ACCESS_REDUCTION_NONE, 0 },
/// 	{ 3, true, false, VDP2_ACCESS_CHCN_16, VDP2_ACCESS_REDUCTION_NONE, 0 }
/// };
/// static const vdp2_access_data_t data[2] = {
/// 	{ 1U << VDP2_ACCESS_HALF_A0, 1U << VDP2_ACCESS_HALF_B1 },
/// 	{ 1U << VDP2_ACCESS_HALF_B1, 1U << VDP2_ACCESS_HALF_B1 }
/// };
/// static const bool split[VDP2_ACCESS_VRAM_COUNT] = { true, true };
/// vdp2_access_pattern_t pattern;
/// if (vdp2_access_halves_place(screens, data, 2, VDP2_ACCESS_TIMINGS, NULL, &pattern, NULL)) {
/// 	vdp2_access_halves_fill(&pattern, split, VDP2_ACCESS_FILL_CPU);
/// 	vdp2_access_cycp_write(&pattern);
/// }
/// @endcode
extern bool vdp2_access_halves_place(const vdp2_access_screen_t *screens, const vdp2_access_data_t *data,
    uint32_t count, uint32_t timings, const uint8_t *const *after, vdp2_access_pattern_t *pattern,
    vdp2_access_pattern_t *tried);

/// The steps vdp2_access_halves_place looks for the tried codes in. No call of SGL's slScrAutoDisp that found a
/// pattern took more than 65,339 (spec/sgl/scroll.md, #934).
#define VDP2_ACCESS_TRIED_STEPS		100000

/// @brief The timings without a read in the halves of each VRAM that is split, once both have theirs (#1040).
/// VDP2_ACCESS_FILL_CPU leaves them the CPU's, but no access where the other half reads: on the console a CPU timing
/// in one half of a split VRAM takes the read the other half has there (docs/decisions.md, #348).
/// VDP2_ACCESS_FILL_NO_ACCESS does the same, and gives neither half access in the timing right after the last read
/// of both (T0 when there is none, no timing when that is T7). A VRAM that isn't split stays as it is.
/// @param pattern The four halves' codes, E where there is no read (vdp2_access_halves_place).
/// @param split RAMCTL's VRAMD and VRBMD, one bool for each VRAM (vdp2_access_setup_t's split).
/// @param fill VDP2_ACCESS_FILL_CPU or VDP2_ACCESS_FILL_NO_ACCESS.
///
/// ### Example
/// @code{.c}
/// static const bool split[VDP2_ACCESS_VRAM_COUNT] = { true, true };
/// vdp2_access_pattern_t pattern;
/// for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
/// 	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
/// 		pattern.half[h][t] = VDP2_VRAM_CYCP_CPU_RW;
/// 	}
/// }
/// pattern.half[VDP2_ACCESS_HALF_B1][0] = VDP2_VRAM_CYCP_PNDR_NBG3;
/// vdp2_access_halves_fill(&pattern, split, VDP2_ACCESS_FILL_CPU); // B0's T0 is no access now
/// @endcode
extern void vdp2_access_halves_fill(vdp2_access_pattern_t *pattern, const bool *split, vdp2_access_fill_t fill);

/// @brief A VRAM's two registers in @p pattern from its row: the row in the register @p row_in names when @p split,
/// in the first otherwise, and the other half's timings as @p fill says.
/// @param pattern A caller-allocated pattern, written at the halves for @p vram.
/// @param vram The VRAM index, 0 (A) or 1 (B); must be less than VDP2_ACCESS_VRAM_COUNT.
/// @param row An array of VDP2_ACCESS_TIMINGS codes, one per timing.
/// @param split True when the VRAM is split (RAMCTL's VRAMD or VRBMD).
/// @param row_in Which half the row goes in when split; the first half when not split.
/// @param fill VDP2_ACCESS_FILL_CPU or VDP2_ACCESS_FILL_NO_ACCESS for the other half's free timings.
///
/// ### Example
/// @code{.c}
/// static uint8_t row[VDP2_ACCESS_TIMINGS] = {
/// 	VDP2_VRAM_CYCP_PNDR_NBG0, VDP2_VRAM_CYCP_NO_ACCESS, VDP2_VRAM_CYCP_CHPNDR_NBG0,
/// 	VDP2_VRAM_CYCP_NO_ACCESS, VDP2_VRAM_CYCP_PNDR_NBG1, VDP2_VRAM_CYCP_NO_ACCESS,
/// 	VDP2_VRAM_CYCP_CHPNDR_NBG1, VDP2_VRAM_CYCP_NO_ACCESS
/// };
/// vdp2_access_pattern_t pattern;
/// vdp2_access_vram_rows(&pattern, VDP2_ACCESS_VRAM_B, row, true,
///     VDP2_ACCESS_ROW_IN_FIRST, VDP2_ACCESS_FILL_NO_ACCESS);
/// row[0] = VDP2_VRAM_CYCP_PNDR_NBG2;
/// vdp2_access_vram_rows(&pattern, VDP2_ACCESS_VRAM_A, row, false,
///     VDP2_ACCESS_ROW_IN_FIRST, VDP2_ACCESS_FILL_CPU);
/// vdp2_access_cycp_write(&pattern);
/// @endcode
extern void vdp2_access_vram_rows(vdp2_access_pattern_t *pattern, uint32_t vram, const uint8_t *row, bool split,
    vdp2_access_row_in_t row_in, vdp2_access_fill_t fill);

/// @brief The eight cycle pattern registers in Janus's copy, CYCA0L to CYCB1U, from @p pattern.
/// @param pattern The codes to write, eight timings per half, four halves in order.
/// @chip VDP2 (CYCA0L, CYCA0U, CYCA1L, CYCA1U, CYCB0L, CYCB0U, CYCB1L, CYCB1U)
///
/// ### Example
/// @code{.c}
/// vdp2_access_pattern_t pattern;
/// for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
/// 	for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
/// 		pattern.half[h][t] = VDP2_VRAM_CYCP_CPU_RW; // every timing the CPU's
/// 	}
/// }
/// vdp2_access_cycp_write(&pattern);
/// @endcode
extern void vdp2_access_cycp_write(const vdp2_access_pattern_t *pattern);

/// @brief The cycle patterns for the NBGs of @p screens (bit n for NBGn), placed by the steps above with the
/// manual's table, each row in its VRAM's first half and the free timings the CPU's (VDP2_ACCESS_FILL_CPU), and
/// written in Janus's copy.
/// @returns false when a VRAM has no pattern, or when the VDP2 wouldn't show the screens asked as they are set: a
/// color count their reduction doesn't allow (vdp2_access_reduction_allows), or one of them hidden by another's
/// (vdp2_access_hidden_nbgs). Nothing is written then.
//? A reduction set on an NBG0 or NBG1 that isn't asked for doesn't count: whether the VDP2 hides NBG2 or NBG3 for a
//? screen that is off isn't known.
/// @param screens Bit n set for each NBGn whose reads are placed.
///
/// ### Example
/// @code{.c}
/// if (!vdp2_access_place(0x0F)) { // NBG0 to NBG3
/// 	// a VRAM had no pattern: nothing was written
/// }
/// @endcode
extern bool vdp2_access_place(uint32_t screens);

/// @brief The cycle patterns for the NBGs of @p screens (bit n for NBGn) with each one's reads in the banks its data
/// is in, wherever the program put it (#1040): the VDP2 displays a screen only from the banks its reads are in. By the
/// steps above with the manual's table and VDP2_ACCESS_FILL_CPU, written in Janus's copy.
/// @returns false, with nothing written, when there is no placement, when the VDP2 wouldn't show the screens as they
/// are set (vdp2_access_place), or when their pattern names are in two halves a cycle can't read them from both: A0
/// and B0, or A1 and B1 (ST-058-R2 p. 33, Figure 3.3).
//? A bank RAMCTL gives RBG0 while it is displayed isn't looked at: its cycle pattern isn't read (p. 149), so a normal
//? screen's data there has no reads whatever is placed. Keeping them out of RBG0's banks is the program's.
/// @param screens Bit n set for each NBGn whose reads are placed.
/// @param data Where the data of NBG0 to NBG3 is; one that isn't placed isn't looked at.
///
/// ### Example
/// @code{.c}
/// static const vdp2_access_data_t data[VDP2_ACCESS_NBG_COUNT] = {
/// 	[0] = { 1U << VDP2_ACCESS_HALF_A0, 1U << VDP2_ACCESS_HALF_A1 },
/// 	[3] = { 1U << VDP2_ACCESS_HALF_B1, 1U << VDP2_ACCESS_HALF_B1 }
/// };
/// if (!vdp2_access_place_data(0x09, data)) { // NBG0 and NBG3
/// 	// no pattern reads both: nothing was written
/// }
/// @endcode
extern bool vdp2_access_place_data(uint32_t screens, const vdp2_access_data_t *data);

/// @}

#endif /* !_JANUS_VDP2_ACCESS_H_ */
