/**
 *    Name:         access.h
 *    Description:  The VDP2's VRAM access timings (#484, #531): the access commands a cycle pattern register holds,
 *                  how many reads each scroll screen needs in a cycle, and which timings a character pattern read
 *                  may take after its pattern name read, from ST-058-R2 3.2, as pure functions of values.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The hardware's rules alone: which pattern a program picks within them is the program's (libsgl's
 *    slScrAutoDisp has SGL's way, spec/sgl/scroll.md). Nothing here keeps state, writes a register or checks what
 *    it is given. Only <stdint.h> and <stdbool.h> are included, so the PC builds it too
 *    (sdk/tests/sgl_registers.py compiles libsgl's scroll module against it).
 */

#ifndef _JANUS_VDP2_ACCESS_H_
#define _JANUS_VDP2_ACCESS_H_

#include <stdbool.h>
#include <stdint.h>

/// @defgroup VDP2_ACCESS VDP2 VRAM access timings
/// @{

/* -- Access commands (ST-058-R2 3.2, Table 3.5, p.40) -- */

#define VDP2_VRAM_CYCP_PNDR_NBG0   0x0 /* NBG0 pattern name data read */
#define VDP2_VRAM_CYCP_PNDR_NBG1   0x1 /* NBG1 pattern name data read */
#define VDP2_VRAM_CYCP_PNDR_NBG2   0x2 /* NBG2 pattern name data read */
#define VDP2_VRAM_CYCP_PNDR_NBG3   0x3 /* NBG3 pattern name data read */
#define VDP2_VRAM_CYCP_CHPNDR_NBG0 0x4 /* NBG0 character pattern name data read */
#define VDP2_VRAM_CYCP_CHPNDR_NBG1 0x5 /* NBG1 character pattern name data read */
#define VDP2_VRAM_CYCP_CHPNDR_NBG2 0x6 /* NBG2 character pattern name data read */
#define VDP2_VRAM_CYCP_CHPNDR_NBG3 0x7 /* NBG3 character pattern name data read */
#define VDP2_VRAM_CYCP_VCSTDR_NBG0 0xC /* NBG0 vertical cell scroll table data read */
#define VDP2_VRAM_CYCP_VCSTDR_NBG1 0xD /* NBG0 vertical cell scroll table data read */
#define VDP2_VRAM_CYCP_CPU_RW      0xE /* CPU read/write */
#define VDP2_VRAM_CYCP_NO_ACCESS   0xF /* No access */

/* Pattern name data read */
#define VDP2_VRAM_CYCP_PNDR(n) ((n) & 0x03)

/* Character pattern name data read */
#define VDP2_VRAM_CYCP_CHPNDR(n)        (((n) & 0x03) + 0x04)

/* Vertical cell scroll table data read */
#define VDP2_VRAM_CYCP_VCSTDR(n)        (((n) & 0x01) + 0x0C)

/* -- Timings -- */

/// A cycle has eight access timings, T0 to T7, in normal mode, and the registers take only T0 to T3 in hi-res and
/// exclusive monitor modes (ST-058-R2 3.2, Figure 3.3, p.33: "register enabled range").
#define VDP2_ACCESS_TIMINGS		8
#define VDP2_ACCESS_TIMINGS_HIRES	4

/// TVMD's HRESO (bits 2 to 0): 2 and 3 are hi-res (640 and 704 dots), 4 to 7 exclusive monitor (ST-058-R2 2.4,
/// TV Screen Mode Register; Table 2.1).
#define VDP2_ACCESS_TVMD_HRESO_MASK	0x0007
#define VDP2_ACCESS_HRESO_HIRES		0x0002	/* 640 or 704 dots: HRESO 2 or 3 */
#define VDP2_ACCESS_HRESO_EXCLUSIVE	0x0004	/* HRESO 4 to 7 */

/// A cycle pattern register holds four timings, the first in bits 15 to 12 (ST-058-R2 3.2, VRAM Cycle Pattern
/// Register, VCP0A0 to VCP7B1): CYCxxL T0 to T3, CYCxxU T4 to T7.
#define VDP2_ACCESS_CODE_BITS		4
#define VDP2_ACCESS_CODE_MASK		0xF
#define VDP2_ACCESS_TIMINGS_PER_REG	4

/// The register of four timings from codes[first] on.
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
#define VDP2_ACCESS_REDUCTION_HALF	1
#define VDP2_ACCESS_REDUCTION_QUARTER	2

/// A character color count as the CHCTLA/CHCTLB fields code it (NxCHCN): 16, 256, 2048, 32,768 and 16,770,000
/// colors; NBG0's codes 5 to 7 are reserved (ST-058-R2 4.5, Character Control Register).
#define VDP2_ACCESS_CHCN_16		0
#define VDP2_ACCESS_CHCN_256		1
#define VDP2_ACCESS_CHCN_2048		2
#define VDP2_ACCESS_CHCN_32768		3
#define VDP2_ACCESS_CHCN_16M		4
#define VDP2_ACCESS_CHCN_COUNT		5

/// Pattern name reads in a cycle (Table 3.2, p.33).
static inline uint32_t
vdp2_access_pnd_reads(uint32_t reduction)
{
	return 1UL << reduction;
}

/// Character (or bit map) pattern reads in a cycle (Table 3.3, p.34): 1, 2, 4, 4 and 8 at x1 by the color count,
/// and the reduction multiplies them as it does the pattern name reads (16 colors 2 at x1/2 and 4 at x1/4, 256
/// colors 4 at x1/2). The table has no number for the other reductions of 256 colors and above, which the manual
/// doesn't allow (5, Reduction Enable Register; Table 5.2, p.130); this gives them the same product, and refusing them is the caller's.
static inline uint32_t
vdp2_access_cpd_reads(uint32_t chcn, uint32_t reduction)
{
	static const uint8_t at_x1[VDP2_ACCESS_CHCN_COUNT] = { 1, 2, 4, 4, 8 };

	return (uint32_t)at_x1[chcn % VDP2_ACCESS_CHCN_COUNT] << reduction;
}

/// The timings a character pattern read may take after a pattern name read in timing pnd, bit n for Tn (Table 3.4,
/// p.34). Eight timings: after T0, T0 to T2 and T4 to T7; T1, T0 to T3 and T5 to T7; T2, T0 to T3, T6 and T7;
/// T3, T0 to T3 and T7; T4, T0 to T3; T5, T1 to T3; T6, T2 and T3; T7, T3. Four timings: after T0, T0 to T2;
/// T1, T1 to T3; T2, T0, T2 and T3; T3, T0, T1 and T3.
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

/// @}

#endif /* !_JANUS_VDP2_ACCESS_H_ */
