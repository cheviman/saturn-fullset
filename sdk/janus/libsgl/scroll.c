/**
 *    Name:         scroll.c
 *    Description:  SGL's scroll module (#18): the scroll screens' registers, from spec/sgl/scroll.md
 *    Version:      0.15.1
 *    Created:      28-11-2026
 *    Modified:     31-12-2026 (0.15.1: slScrMatConv's inverse is exact, #1254),
 *                  25-12-2026 (0.15.0: slScrMatSet with a coefficient table: the 512 coefficients it writes, or the
 *                  place in slMakeKtable's table and the matrix's scale, by gamemath's fix16_screen_plane.h, #947),
 *                  25-12-2026 (0.14.0: slScrAutoDisp puts each screen's reads in the banks its map, page and bit map
 *                  calls gave, by Janus's placement by bank, #1040),
 *                  15-12-2026 (0.13.0: slScrMatSet's kept center is Janus's option, the translation from a center
 *                  kept apart from the table, not an SGL exception, #825),
 *                  15-12-2026 (0.12.0: slScrMatSet's KAst, dKAst and dKAx in 32 bits, the division unit's saturation
 *                  and its result by 0, and Mx and My from a center kept beside the tables, #541; slColOffsetOn's
 *                  rule and slColOffsetBUse's round 2, #540),
 *                  09-12-2026 (0.11.0: the matrix's words through gamemath's fix16_mat43_words_load and _store, as
 *                  math.c's since #585; Sebas's rulings of 09-12-2026 on #615's 640 and 704 span and #616's F,
 *                  #615, #616),
 *                  09-12-2026 (0.10.0: slScrAutoDisp over Janus's placement of the cycle patterns, SGL's choices
 *                  as its options and SGL's errors on top, counted, #616),
 *                  09-12-2026 (0.9.0: the reduction step, the rotation parameter tables, RPTA, the matrix and the
 *                  coefficient tables through Janus, the plane's ramp and turn through gamemath's
 *                  fix16_screen_plane.h, SGL's exceptions on top, counted, #615),
 *                  09-12-2026 (0.8.0: the maps, pages and bit maps from addresses through Janus, the bank policy
 *                  the caller's, SGL's exceptions on top, counted, #614),
 *                  09-12-2026 (0.7.0: the character, plane and byte-wide settings are Janus's fields, SGL's
 *                  exceptions on top, counted, #613),
 *                  08-12-2026 (0.6.0: every register, the rotation tables, the coefficient table and the back colour
 *                  written through Janus's register-level calls, #581),
 *                  08-12-2026 (0.5.0: the copy is Janus's shadow, and the functions whose registers come out the same
 *                  call Janus's setters, #571), 08-12-2026 (0.4.0: slScrAutoDisp, from Janus's vdp2/access.h, #531),
 *                  07-12-2026 (0.3.0: #380's
 *                  rules, the rotation parameter tables and their eight functions, the bytes past 11FH, the VDP2's
 *                  own rules from Janus's vdp2/fields.h, #521)
 *    Author:       Sebastian Toyos
 *
 *    Every function changes SGL's copy of VDP2's registers (sgl_internal.h), Janus's register shadow, which the frame
 *    writes to VDP2 after V-blank-in, never during the call. Where a Janus setter leaves every state of spec/'s
 *    records as SGL's rule does, the function calls it (#571: sdk/tests/sgl_janus_candidates.py swaps each candidate
 *    in and replays all 25570 states): the scroll positions and scales, slScrTransparent, slOverRA/RB and
 *    slOverPatRA/RB. The others keep SGL's rule, each with its reason in libsgl/README.md. Each rule gives every
 *    record of its section, which sdk/tests/sgl_registers.py checks register by register: the 14 functions of #270 have their rule stated in
 *    scroll.md, and the others' come from round 1 and round 2, with #380's rules where it gives one.
 *
 *    What is the VDP2's (where a field is, how an address becomes a page, a bank or a coefficient's number, the
 *    rotation parameter table's layout) comes from Janus's vdp2/fields.h (#484); what stays here is SGL's: which
 *    bits it ORs past a field, which byte a number names, and where its tables' values are rounded otherwise.
 *
 *    Since #613 the character, plane and byte-wide settings, since #614 the maps, pages and bit maps, and since
 *    #615 the reduction, the rotation parameter tables and the coefficient tables, and since #616 slScrAutoDisp's
 *    cycle patterns write ours first, the fields
 *    alone through Janus's calls by field and by byte number (vdp2/map.h, vdp2/scrn_fields.h) and a plane's ramp
 *    through gamemath's (fix16_screen_plane.h), and keep SGL's result as an "SGL
 *    exception:" step on top where it differs: what a copy without the step misses of the records is written beside
 *    it, and sdk/tests/sgl_exceptions.py measures it again.
 *
 *    Every write goes through Janus (#581): a register's bits under a mask, a register written whole or one byte of
 *    the block (vdp2/map.h's vdp2_regs_*), the rotation parameter tables kept in this module's memory and copied at
 *    each V-blank-in (vdp2_scrn_rotation_tables_*), the coefficient table (vdp2_scrn_coeff_table_write) and the back
 *    colour at its address (vdp2_scrn_back_color_address_set). What this module computes is the arguments: SGL's
 *    mask, byte, value and address. Its reads of the registers go through Janus too (vdp2_regs_word_get).
 *
 *    The rotation parameter tables (#380, #250): SGL keeps both in its own memory and every V-blank-in with
 *    RBG0 or RBG1 on copies their 60H bytes each to where RPTA points (scroll.md, slRparaInitSet, #934; #1041).
 *    slRparaInitSet, slScrMatSet and slKtableRA/RB change that copy, slMakeKtable writes VDP2 VRAM during the call.
 *
 *    Round 2 makes its calls in one program, so a line keeps what the lines before it left (as scroll.md says
 *    of #270's). Read that way its sweeps are one simple rule: a field goes to 0 and the argument, shifted to
 *    it, is ORed in whole, in its byte or its word. A bit outside the field reaches the register and stays until
 *    something else clears it. 0.1.0 read six of the sweeps as if each line started from the base state
 *    (slPlaneRA as its highest argument bit, for one), which gave the same states in the sweep's order; #270's
 *    runs call slPlaneRA(3) and give PLSZ 0300, where that rule gave 0200.
 *
 *    "When": round 2 says slPlaneNbg0's 8 variants and slColOffsetBUse's wrote VDP2 during the call; #380's sweeps
 *    of the same calls saw no write to VDP2 during any of 1080 and 408, and #270's runs none either. This module
 *    writes only the copy.
 *
 *    slScrAutoDisp's cycle patterns are Janus's placement by bank (vdp2/access.h, vdp2_access.c, #616, #1040), which
 *    chooses them as scroll.md's rule does (#522, #531, #934), with SGL's choices as its options and SGL's errors on
 *    top.
 */

#include <stdint.h>

#include <cpu/divu.h>

#include <gamemath/color/rgb1555.h>
#include <gamemath/fix16/fix16_mat43_affine.h>
#include <gamemath/fix16/fix16_screen_plane.h>

#include <vdp2/access.h>
#include <vdp2/fields.h>
#include <vdp2/map.h>
#include <vdp2/scrn.h>

#include "sgl_internal.h"
#include "math_internal.h"

#define SGL_BYTE_BITS	8
#define SGL_BYTE_MASK	0x00FF
#define SGL_WORD_MASK	0xFFFF
#define SGL_FIXED_BITS	16	/* a FIXED's fraction */
#define SGL_BANKS_FIRST_NBG_A	2	/* from NBG2 on, slInitSystem's screens have their data in VRAM-A */

/* SGL exception, past a field (#380, round 2; CLAUDE.md, "OUR LIBRARIES REPLACE SEGA'S"), the step every one of
 * this module's exceptions of that kind takes: SGL clears its own bits (sgl) and ORs its value in whole, where ours
 * wrote the field alone (field). Here the bits of both outside field, which reach the register and stay until
 * something else clears them; field's bits are ours'. With field 0, SGL's write is whole over ours'. */
static void
_sgl_past_field(uint32_t offset, uint16_t field, uint16_t sgl, uint32_t value)
{
	vdp2_regs_bits_set(offset, (uint16_t)((sgl | value) & ~field), (uint16_t)value);
}

/* slPriority, slColRate, slBMPalette and slZoomMode take the number of a byte: the byte at the function's register
 * + the number, a byte of the group of registers the function is for, as Janus's vdp2_regs_number_byte_bits_set
 * writes it (#613; the groups are vdp2/fields.h's). SGL checks nothing and writes the byte wherever the number lands
 * (scroll.md, #380).
 *
 * SGL exception, past the group (#380, #521): a number outside the group writes the byte it lands on, in the
 * registers after the group or before it. Past the copy's last register, and before its first, nothing is written,
 * where SGL writes the work memory after its copy, and before the copy with a negative number (scroll.md measured
 * 1, 2 and 20H bytes before it written, and 4 before it stopping the program): that memory is SGL's own, and
 * libsgl doesn't lay out its memory as SGL does, so the same write here would land on something else of libsgl's
 * or the program's (Sebas's decision of 06-12-2026, #521). sdk/tests/sgl_registers.py checks it with #380's
 * offsets and guard bytes around the copy. The byte's bits outside keep go to 0 and the value's low byte is ORed in,
 * as in the group. */
#define SGL_COPY_BYTES	((int32_t)(SGL_VDP2_REG_COUNT * sizeof(uint16_t)))
#define SGL_BYTE_WHOLE	0xFF	/* SGL's bytes are written whole but slBMPalette's two bits (scroll.md, #380) */

static void
_sgl_byte_past(int32_t offset, uint16_t keep, uint16_t value)
{
	if ((offset < 0) || (offset >= SGL_COPY_BYTES)) {
		return;
	}

	vdp2_regs_byte_bits_set((uint32_t)offset, (uint8_t)(~keep | value), (uint8_t)value);
}

/* -- The character and plane sizes -- */

/* slChar's type (COL_TYPE_*) and size (CHAR_SIZE_*) are bits of the byte CHCTLA's low one holds NBG0's in, which is
 * the layout Janus's vdp2_scrn_char_control_set takes for every screen (vdp2/fields.h, #613): ours writes each
 * screen's fields from it.
 *
 * SGL clears a byte or a nibble for each screen and ORs its value in: CHCTLA's low byte for NBG0 and its high one for
 * NBG1; CHCTLB's bits 3 to 0 for NBG2, 7 to 4 for NBG3 and its high byte for RBG0 (round 2). */
#define SGL_CHAR_NBG0		0x00FF
#define SGL_CHAR_NBG1		0xFF00
#define SGL_CHAR_NBG2		0x000F
#define SGL_CHAR_NBG3		0x00F0
#define SGL_CHAR_RBG0		0xFF00
#define SGL_CHAR_NBG1_SHIFT	8
#define SGL_CHAR_RBG0_SHIFT	8
/* The type goes 3 bits right for NBG2 and 1 bit left for NBG3 (round 2: 0008H to bit 0 of CHCTLB and 0400H to
 * bit 7 in slCharNbg2; 0001H to bit 1 and 0040H to bit 7 in slCharNbg3), and NBG3's size 4 bits left. */
#define SGL_CHAR_NBG2_TYPE_SHIFT	3
#define SGL_CHAR_NBG3_TYPE_SHIFT	1
#define SGL_CHAR_NBG3_SIZE_SHIFT	4

/* Round 2: bits 0 and 2 to 7 of the first argument and 1 to 7 of the second each move the same bit, and (1, 2)
 * gives 1003. */
void
slCharNbg0(uint16_t type, uint16_t size)
{
	vdp2_scrn_char_control_set(VDP2_SCRN_NBG0, type | size);
	/* SGL exception, past the field: CHCTLA's low byte is SGL's whole, bit 7 too (a copy without it misses 2). */
	_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_NBG0, SGL_CHAR_NBG0, (type | size) & SGL_CHAR_NBG0);
}

/* Round 2: (2, 2) gives 0210, and bits 8 to 15 of the arguments change nothing. */
void
slCharNbg1(uint16_t type, uint16_t size)
{
	vdp2_scrn_char_control_set(VDP2_SCRN_NBG1, type | size);
	/* SGL exception, past the field: CHCTLA's high byte is SGL's whole, so the color count's third bit, which NBG1
	 * hasn't, reaches bit 14, and bit 15 takes the byte's bit 7 (a copy without it misses 4). */
	_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_NBG1, SGL_CHAR_NBG1,
	    ((uint32_t)(type | size) << SGL_CHAR_NBG1_SHIFT) & SGL_CHAR_NBG1);
}

void
slCharNbg2(uint16_t type, uint16_t size)
{
	vdp2_scrn_char_control_set(VDP2_SCRN_NBG2, type | size);
	/* SGL exception, past the field: CHCTLB's bits 3 to 0 are SGL's whole, the type 3 bits right ORed with the size:
	 * the type's bit 3 lands on N2CHSZ (0008H), and 0100H, 0200H and 0400H leave bits 5, 6 and 7 set through the calls
	 * that follow, NBG3's field (round 2). Nothing of ours stays (a copy without it misses 35). */
	_sgl_past_field(CHCTLB, 0, SGL_CHAR_NBG2, ((type >> SGL_CHAR_NBG2_TYPE_SHIFT) | size) & SGL_BYTE_MASK);
}

void
slCharNbg3(uint16_t type, uint16_t size)
{
	vdp2_scrn_char_control_set(VDP2_SCRN_NBG3, type | size);
	/* SGL exception, past the field: CHCTLB's bits 7 to 4 are SGL's whole, the type 1 bit left ORed with the size 4
	 * bits left: 0001H, 0002H and 0004H leave bits 1, 2 and 3 set through the calls that follow, NBG2's field, and the
	 * type's bit 3 and the size's bit 1 land on NBG3's own (round 2). Nothing of ours stays (a copy without it misses
	 * 33). */
	_sgl_past_field(CHCTLB, 0, SGL_CHAR_NBG3, (((uint32_t)type << SGL_CHAR_NBG3_TYPE_SHIFT) |
	    ((uint32_t)size << SGL_CHAR_NBG3_SIZE_SHIFT)) & SGL_BYTE_MASK);
}

/* Round 2: (1, 1) gives 0100. */
void
slCharRbg0(uint16_t type, uint16_t size)
{
	vdp2_scrn_char_control_set(VDP2_SCRN_RBG0, type | size);
	/* SGL exception, past the field: CHCTLB's high byte is SGL's whole, so the bit map size's high bit, which RBG0
	 * hasn't, reaches bit 11, and bit 15 takes the byte's bit 7 (a copy without it misses 4). */
	_sgl_past_field(CHCTLB, VDP2_FIELDS_CHCTL_RBG0, SGL_CHAR_RBG0,
	    ((uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT) & SGL_CHAR_RBG0);
}

/* A two-bit field of PLSZ (vdp2/fields.h), Janus's vdp2_regs_field_set from the argument (#613).
 *
 * SGL exception, past the field (scroll.md, #380): SGL ORs the argument shifted to the field into the field's byte,
 * bits 7 to 0 or 15 to 8: what the shift takes past that byte is lost and every other bit of it gets the argument's,
 * and stays, so slPlaneNbg0(0x10) sets bit 4 and slPlaneNbg1(0x40) nothing past its field (432 lines from PLSZ 0000,
 * FFFF, 5555 and AAAA; a copy that lets the shift reach the other byte misses 64). A copy without it misses 14 of
 * slPlaneNbg0's, 15 of slPlaneNbg1's, 14 of slPlaneNbg2's, 15 of slPlaneRA's and 14 of slPlaneRB's, and none of
 * slPlaneNbg3's: its field is its byte's bits 7 and 6, so nothing of the argument stays in the byte past it. */
static void
_sgl_plane(uint32_t shift, uint16_t size)
{
	const uint16_t field = (uint16_t)(VDP2_FIELDS_PLSZ_FIELD << shift);
	const uint32_t byte = (shift < SGL_BYTE_BITS) ? SGL_BYTE_MASK : (SGL_BYTE_MASK << SGL_BYTE_BITS);

	vdp2_regs_field_set(PLSZ, VDP2_FIELDS_PLSZ_FIELD, shift, size);
	_sgl_past_field(PLSZ, field, field, ((uint32_t)size << shift) & byte);
}

void
slPlaneNbg0(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_NBG_SHIFT(0), size);
}

void
slPlaneNbg1(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_NBG_SHIFT(1), size);
}

void
slPlaneNbg2(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_NBG_SHIFT(2), size);
}

void
slPlaneNbg3(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_NBG_SHIFT(3), size);
}

void
slPlaneRA(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_RA_SHIFT, size);
}

void
slPlaneRB(uint16_t size)
{
	_sgl_plane(VDP2_FIELDS_PLSZ_RB_SHIFT, size);
}

/* Janus's screen-over setter, RAOVR as rotation parameter A's (mode 0) and RBOVR as B's (mode 1): it clears the
 * field and ORs the mode shifted to it, which loses past bit 15 what SGL's byte loses, so every state is _sgl_plsz_or's
 * (#571). */
void
slOverRA(uint16_t mode)
{
	const vdp2_scrn_rotation_params_t params = {
		.rp_mode = VDP2_SCRN_RP_MODE_0,
		.rsop_type = (vdp2_scrn_rsop_type_t)mode
	};

	vdp2_scrn_rotation_sop_set(&params);
}

void
slOverRB(uint16_t mode)
{
	const vdp2_scrn_rotation_params_t params = {
		.rp_mode = VDP2_SCRN_RP_MODE_1,
		.rsop_type = (vdp2_scrn_rsop_type_t)mode
	};

	vdp2_scrn_rotation_sop_set(&params);
}

/* Each argument bit is the register's, round 2: Janus's whole-word setter (#571). */
void
slOverPatRA(uint16_t pattern)
{
	vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PA, pattern);
}

void
slOverPatRB(uint16_t pattern)
{
	vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PB, pattern);
}

/* -- Maps, pages and bit maps (#270: the rules are scroll.md's; #614: Janus's calls, SGL's exceptions on top) -- */

/* The page size SGL's copy gives when the call is made, as slChar and slPage left the registers: the VDP2's rule
 * (vdp2/fields.h, Table 4.8), which Janus's map calls take from the shadow the same way. The plane size changes
 * nothing. Here only SGL's exceptions need it. */
static uint32_t
_sgl_page_shift(uint32_t pnc, uint32_t chctl, uint16_t size_bit)
{
	return vdp2_fields_page_shift((vdp2_regs_word_get(pnc) & VDP2_FIELDS_PNC_1WORD) == 0,
	    (vdp2_regs_word_get(chctl) & size_bit) != 0);
}

static uint32_t
_sgl_address(const void *address)
{
	return (uint32_t)(uintptr_t)address;
}

#define SGL_NBG_PLANES		4	/* MPABNx and MPCDNx: planes A to D */
#define SGL_ROTATION_PLANES	16	/* MPABRA to MPOPRA: 16 planes, two to a register */

/* A map register's two planes, the bits Janus writes: 13 to 8 and 5 to 0. */
#define SGL_PLANE_PAIR		((VDP2_FIELDS_PLANE_MASK << VDP2_FIELDS_PLANE_PAIR_SHIFT) | VDP2_FIELDS_PLANE_MASK)

/* SGL exception, the whole address (#270, #614; CLAUDE.md, "OUR LIBRARIES REPLACE SEGA'S"): SGL divides the CPU's
 * address by the page size, not the address's place in VRAM's 512 KB as Janus does (vdp2_fields_vram_place, as
 * vdp2_scrn_cell.c's planes), so the map offset gets the bits of VRAM's base (25E00000H) above the plane, 4 with pages
 * of 2000H and 6 with pages of 4000H where the place gives 0 (scroll.md's example), and an address from 25E80000H on
 * gives a plane the bits past VRAM's 512 KB (20H with pages of 4000H, where the place gives 0), which the VDP2 doesn't
 * use with 4 Mbit of VRAM (Table 4.8's note, p. 83). SGL's planes and three bits are written over Janus's. */
static void
_sgl_map_whole(uint32_t mpab, uint32_t count, const uint32_t *addresses, uint32_t reg, uint32_t shift,
    uint32_t page_shift)
{
	for (uint32_t k = 0; k < count; k += 2) {
		_sgl_past_field(mpab + k, 0, SGL_PLANE_PAIR, vdp2_fields_plane_pair(
		    vdp2_fields_page_number(addresses[k], page_shift), vdp2_fields_page_number(addresses[k + 1], page_shift)));
	}
	_sgl_past_field(reg, 0, (uint16_t)(VDP2_FIELDS_MAP_OFFSET_MASK << shift),
	    vdp2_fields_map_offset(vdp2_fields_page_number(addresses[0], page_shift)) << shift);
}

/* SGL exception, the map offset's fourth bit (#614): a map call clears the bit over the screen's three, which the
 * VDP2 doesn't use (Map Offset Register, p. 85) and Janus leaves, as SGL writes the field as four bits. The records
 * that start with it set tell it, scroll_kept.txt's and scroll_mixed.txt's (a copy without it misses 14 of
 * scroll_kept's and 152 of scroll_mixed's); a function's own records never set it. */
static void
_sgl_map_offset_bit3(uint32_t reg, uint32_t shift)
{
	_sgl_past_field(reg, 0, (uint16_t)((VDP2_FIELDS_MAP_OFFSET_FIELD & ~VDP2_FIELDS_MAP_OFFSET_MASK) << shift), 0);
}

/* The banks slScrAutoDisp puts each normal screen's reads in, two a screen (scroll.md, "Where the reads go", #934,
 * #1040): the cells', which slPageNbg0 to 3 set, and the map's, plane A's, which slMapNbg0 to 3 and slBitMapNbg0
 * and 1 set, a bit map's too. SGL's choice: they follow the calls that take the address, not the registers, so a
 * screen turned from a bit map back to cells keeps the bit map's bank for its map until slMapNbg is called. */
static struct {
	uint8_t map;	/* 0 to 3, A0 to B1 (VDP2_ACCESS_HALF_*) */
	uint8_t cells;
} _sgl_banks[VDP2_ACCESS_NBG_COUNT];

/* slInitSystem's: NBG0's and NBG1's data in B1, NBG2's and NBG3's in A0. */
void
_sgl_banks_init(void)
{
	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		const uint8_t bank = (nbg < SGL_BANKS_FIRST_NBG_A) ? VDP2_ACCESS_HALF_B1 : VDP2_ACCESS_HALF_A0;

		_sgl_banks[nbg].map = bank;
		_sgl_banks[nbg].cells = bank;
	}
}

static void
_sgl_map_bank(uint32_t nbg, const void *map)
{
	_sgl_banks[nbg].map = (uint8_t)vdp2_fields_vram_bank(_sgl_address(map));
}

static void
_sgl_cells_bank(uint32_t nbg, const void *cells)
{
	_sgl_banks[nbg].cells = (uint8_t)vdp2_fields_vram_bank(_sgl_address(cells));
}

/* The four planes of a normal screen from their addresses, and the map offset from plane A's, Janus's
 * vdp2_scrn_map_planes_set (#614): the page size the registers give when the call is made, as SGL's is. */
static void
_sgl_map_nbg(vdp2_scrn_t screen, uint32_t offset_shift, uint32_t mpab, uint32_t pnc, uint32_t chctl,
    uint16_t size_bit, const void *a, const void *b, const void *c, const void *d)
{
	const vdp2_vram_t planes[SGL_NBG_PLANES] = {
		(vdp2_vram_t)a, (vdp2_vram_t)b, (vdp2_vram_t)c, (vdp2_vram_t)d
	};
	const uint32_t addresses[SGL_NBG_PLANES] = { _sgl_address(a), _sgl_address(b), _sgl_address(c), _sgl_address(d) };

	vdp2_scrn_map_planes_set(screen, planes);
	/* SGL exception, the whole address: the planes, and the map offset from plane A's (a copy without it misses
	 * 224, 224, 14 and 224 for NBG0 to NBG3, and 174 of scroll_mixed's and 6 of scroll_kept's). */
	_sgl_map_whole(mpab, SGL_NBG_PLANES, addresses, MPOFN, offset_shift, _sgl_page_shift(pnc, chctl, size_bit));
	_sgl_map_offset_bit3(MPOFN, offset_shift);
}

void
slMapNbg0(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(VDP2_SCRN_NBG0, VDP2_FIELDS_MPOFN_SHIFT(0), MPABN0, PNCN0, CHCTLA, VDP2_FIELDS_CHCTLA_N0CHSZ,
	    a, b, c, d);
	_sgl_map_bank(0, a);
}

void
slMapNbg1(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(VDP2_SCRN_NBG1, VDP2_FIELDS_MPOFN_SHIFT(1), MPABN1, PNCN1, CHCTLA, VDP2_FIELDS_CHCTLA_N1CHSZ,
	    a, b, c, d);
	_sgl_map_bank(1, a);
}

/* slMapNbg0's rule with NBG2's registers, and it never writes PNCN2 (scroll.md, #380: 339 lines; round 1's PNCN2
 * 0000 is slPageNbg2's, from three calls its record doesn't list). */
void
slMapNbg2(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(VDP2_SCRN_NBG2, VDP2_FIELDS_MPOFN_SHIFT(2), MPABN2, PNCN2, CHCTLB, VDP2_FIELDS_CHCTLB_N2CHSZ,
	    a, b, c, d);
	_sgl_map_bank(2, a);
}

void
slMapNbg3(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(VDP2_SCRN_NBG3, VDP2_FIELDS_MPOFN_SHIFT(3), MPABN3, PNCN3, CHCTLB, VDP2_FIELDS_CHCTLB_N3CHSZ,
	    a, b, c, d);
	_sgl_map_bank(3, a);
}

/* All 16 planes of a rotation parameter at one address (Janus's vdp2_scrn_map_planes_set), and its bank given the
 * pattern names. SGL's choice of one bank to a use is Janus's option VDP2_SCRN_BANK_MOVE (#614). */
static void
_sgl_map_rotation_1(vdp2_scrn_t screen, uint32_t mpab, uint32_t offset_shift, const void *map)
{
	vdp2_vram_t planes[SGL_ROTATION_PLANES];
	uint32_t addresses[SGL_ROTATION_PLANES];

	for (uint32_t k = 0; k < SGL_ROTATION_PLANES; k++) {
		planes[k] = (vdp2_vram_t)map;
		addresses[k] = _sgl_address(map);
	}
	vdp2_scrn_map_planes_set(screen, planes);
	vdp2_scrn_rotation_bank_set((vdp2_vram_t)map, VDP2_VRAM_USAGE_TYPE_PND, VDP2_SCRN_BANK_MOVE);
	/* SGL exception, the whole address (a copy without it misses 200 for each parameter, and 31 of scroll_mixed's
	 * and 4 of scroll_kept's). */
	_sgl_map_whole(mpab, SGL_ROTATION_PLANES, addresses, MPOFR, offset_shift,
	    _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ));
	_sgl_map_offset_bit3(MPOFR, offset_shift);
}

void
sl1MapRA(void *map)
{
	_sgl_map_rotation_1(VDP2_SCRN_RBG0_PA, MPABRA, VDP2_FIELDS_MPOFR_RA_SHIFT, map);
}

void
sl1MapRB(void *map)
{
	_sgl_map_rotation_1(VDP2_SCRN_RBG0_PB, MPABRB, VDP2_FIELDS_MPOFR_RB_SHIFT, map);
}

/* sl16MapRA and sl16MapRB's bytes count units of 800H bytes, the smallest page: a choice of SGL's, Janus's
 * vdp2_scrn_map_units_set (#614). The pattern name bank is the first byte's. */
static void
_sgl_map_rotation_16(vdp2_scrn_t screen, uint32_t mpab, uint32_t offset_shift, const uint8_t *layout)
{
	vdp2_scrn_map_units_set(screen, layout);
	vdp2_scrn_rotation_bank_set(vdp2_fields_map_unit_place(layout[0]), VDP2_VRAM_USAGE_TYPE_PND,
	    VDP2_SCRN_BANK_MOVE);
	_sgl_map_offset_bit3(MPOFR, offset_shift);

	/* SGL exception, past the field: a plane is the byte over the page's units, not limited to its 6 bits, so with
	 * pages of 800H and 1000H bytes the map register's bits 7, 6, 15 and 14 get the rest (FFH with 800H-byte pages
	 * leaves FFH) (a copy without it misses 120 for each parameter, and 1159 of scroll_mixed's and 416 of
	 * scroll_kept's). */
	const uint32_t shift = _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ) - VDP2_FIELDS_MAP_UNIT_SHIFT;

	for (uint32_t k = 0; k < SGL_ROTATION_PLANES; k += 2) {
		_sgl_past_field(mpab + k, SGL_PLANE_PAIR, SGL_WORD_MASK,
		    ((uint32_t)(layout[k + 1] >> shift) << VDP2_FIELDS_PLANE_PAIR_SHIFT) | (uint32_t)(layout[k] >> shift));
	}
}

void
sl16MapRA(uint8_t *layout)
{
	_sgl_map_rotation_16(VDP2_SCRN_RBG0_PA, MPABRA, VDP2_FIELDS_MPOFR_RA_SHIFT, layout);
}

void
sl16MapRB(uint8_t *layout)
{
	_sgl_map_rotation_16(VDP2_SCRN_RBG0_PB, MPABRB, VDP2_FIELDS_MPOFR_RB_SHIFT, layout);

	/* SGL exception, the signed byte (#614): sl16MapRB takes its first byte as a signed number for the map offset,
	 * where a unit is 0 to 255 (256 of them are the 512 KB of VRAM, Table 4.8) and sl16MapRA takes it so. Measured
	 * against scroll.md: the same 16 bytes, 80H and then 0, with 2000H-byte pages from the base state leave MPOFR
	 * 0070 after sl16MapRB and MPOFR as it was after sl16MapRA (a copy without it misses 28, and 37 of
	 * scroll_mixed's and 2 of scroll_kept's). */
	const uint32_t shift = _sgl_page_shift(PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ) - VDP2_FIELDS_MAP_UNIT_SHIFT;
	const int32_t first = (int8_t)layout[0];

	_sgl_past_field(MPOFR, 0, (uint16_t)(VDP2_FIELDS_MAP_OFFSET_MASK << VDP2_FIELDS_MPOFR_RB_SHIFT),
	    ((uint32_t)(first >> (shift + VDP2_FIELDS_PLANE_BITS)) & VDP2_FIELDS_MAP_OFFSET_MASK) <<
	    VDP2_FIELDS_MPOFR_RB_SHIFT);
}

/* slPage's pattern name control register, Janus's vdp2_scrn_pnc_set (#614): the third argument's control bits, and
 * with one-word names the supplement of the cells' character number and the colors' palette number by the
 * VDP2's rule, its form from the registers when the call is made (the cell size and color count slChar left, the
 * color RAM mode). */
static void
_sgl_page(vdp2_scrn_t screen, uint32_t pnc, uint32_t chctl, uint16_t size_bit, const void *cells, const void *colors,
    uint16_t data)
{
	vdp2_scrn_pnc_set(screen, data, (vdp2_vram_t)cells, (vdp2_cram_t)colors);

	/* SGL exception, the supplement in one form: SGL's bits 7 to 0 are the supplement of one-word names in mode 0 at
	 * 16 colors whatever the registers say (scroll.md: neither the pattern name size nor the character number size
	 * in the third argument changes which address bits are taken; the color type changes nothing), so with two-word
	 * names, at more colors and in mode 1 with 1 by 1 cells the bits the VDP2 doesn't read get the addresses' bits,
	 * where Janus's are 0 (Figure 4.10, p. 71-73); the character number is the cells' whole address's, so from
	 * 25E80000H on its bit 14 is set, which the VDP2 doesn't use with 4 Mbit of VRAM (a copy without it misses 162,
	 * 128, 57 and 16 for NBG0 to NBG3, 162 for RBG0, and 616 of scroll_mixed's and 120 of scroll_color_mode's). */
	const bool four_bytes = vdp2_fields_crmd_four_bytes(vdp2_regs_word_get(RAMCTL));

	_sgl_past_field(pnc, 0, VDP2_FIELDS_PNC_SUPPLEMENT, vdp2_fields_pnc_supplement(
	    vdp2_fields_character_number(_sgl_address(cells)), vdp2_fields_palette_number(_sgl_address(colors),
	    four_bytes), (vdp2_regs_word_get(chctl) & size_bit) != 0, false, true));
	/* SGL exception, past the field: the third argument is ORed in whole, bits 13 to 10, which are no one's, and 7
	 * to 0, onto the supplement, too (a copy without it misses 12, 12, 12 and 10 for NBG0 to NBG3, 12 for RBG0). */
	_sgl_past_field(pnc, VDP2_FIELDS_PNC_CONTROL, 0, data);
}

void
slPageNbg0(void *cells, void *colors, uint16_t data)
{
	_sgl_page(VDP2_SCRN_NBG0, PNCN0, CHCTLA, VDP2_FIELDS_CHCTLA_N0CHSZ, cells, colors, data);
	_sgl_cells_bank(0, cells);
}

void
slPageNbg1(void *cells, void *colors, uint16_t data)
{
	_sgl_page(VDP2_SCRN_NBG1, PNCN1, CHCTLA, VDP2_FIELDS_CHCTLA_N1CHSZ, cells, colors, data);
	_sgl_cells_bank(1, cells);
}

void
slPageNbg2(void *cells, void *colors, uint16_t data)
{
	_sgl_page(VDP2_SCRN_NBG2, PNCN2, CHCTLB, VDP2_FIELDS_CHCTLB_N2CHSZ, cells, colors, data);
	_sgl_cells_bank(2, cells);
}

/* slPageNbg0's rule with NBG3's registers: the cell size is CHCTLB's bit 4 as slCharNbg3 left it, the color RAM
 * mode RAMCTL's bit 13 (scroll.md, #380: 438 lines, every bit of both addresses, both cell sizes and color counts). */
void
slPageNbg3(void *cells, void *colors, uint16_t data)
{
	_sgl_page(VDP2_SCRN_NBG3, PNCN3, CHCTLB, VDP2_FIELDS_CHCTLB_N3CHSZ, cells, colors, data);
	_sgl_cells_bank(3, cells);
}

/* slPageRbg0 also gives the cells' bank the character patterns, one bank to a use (VDP2_SCRN_BANK_MOVE, #614). */
void
slPageRbg0(void *cells, void *colors, uint16_t data)
{
	_sgl_page(VDP2_SCRN_RBG0, PNCR, CHCTLB, VDP2_FIELDS_CHCTLB_R0CHSZ, cells, colors, data);
	vdp2_scrn_rotation_bank_set((vdp2_vram_t)cells, VDP2_VRAM_USAGE_TYPE_CPD_BPD, VDP2_SCRN_BANK_MOVE);
}

/* The bits slBitMap clears before its two arguments are ORed in whole (scroll.md): 6 to 1 of NBG0's CHCTLA,
 * 13 to 9 for NBG1's, 14 to 9 of RBG0's CHCTLB, where Janus's bit map fields (vdp2/fields.h) are 6 to 1, 13 to 9 and
 * 14 to 12, 10 and 9: SGL's RBG0 clears bit 11, no one's. */
#define SGL_BITMAP_NBG0		0x007E
#define SGL_BITMAP_NBG1		0x3E00
#define SGL_BITMAP_RBG0		0x7E00

/* SGL exception, the whole address (#270, #614): NBG0's and NBG1's map offset is the address's bits 20 to 17, all
 * four bits of the field, where Janus takes three from its place in VRAM; an address of 100000H and up in its
 * 200000H sets the fourth (25F00000H, color RAM, does). */
static void
_sgl_bitmap_offset(uint32_t shift, const void *bitmap)
{
	_sgl_past_field(MPOFN, 0, (uint16_t)(VDP2_FIELDS_MAP_OFFSET_FIELD << shift),
	    ((_sgl_address(bitmap) >> VDP2_FIELDS_BITMAP_OFFSET_SHIFT) & VDP2_FIELDS_MAP_OFFSET_FIELD) << shift);
}

/* slBitMap's bit map, Janus's vdp2_scrn_bitmap_control_set and vdp2_scrn_bitmap_map_offset_set (#614): the color
 * count, bit map size and enable from the two arguments laid out as slChar's, and the map offset from the address's
 * place in VRAM. */
void
slBitMapNbg0(uint16_t type, uint16_t size, void *bitmap)
{
	vdp2_scrn_bitmap_control_set(VDP2_SCRN_NBG0, type | size);
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_NBG0, (vdp2_vram_t)bitmap);
	/* SGL exception, past the field: the arguments' bits past 6 to 1 ORed in, the character size, bit 7 and NBG1's
	 * byte; a bit set so stays in every state after it (a copy without it misses 145, and 645 of scroll_mixed's). */
	_sgl_past_field(CHCTLA, VDP2_FIELDS_CHCTL_BITMAP, SGL_BITMAP_NBG0, type | size);
	/* SGL exception, the whole address (a copy without it misses 8, and 29 of scroll_mixed's and 2 of
	 * scroll_kept's). */
	_sgl_bitmap_offset(VDP2_FIELDS_MPOFN_SHIFT(0), bitmap);
	_sgl_map_bank(0, bitmap);
}

void
slBitMapNbg1(uint16_t type, uint16_t size, void *bitmap)
{
	vdp2_scrn_bitmap_control_set(VDP2_SCRN_NBG1, type | size);
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_NBG1, (vdp2_vram_t)bitmap);
	/* SGL exception, past the field: the arguments shifted to the high byte, their bits past 13 to 9 ORed in, the
	 * character size and bits 14 and 15 (a copy without it misses 123, and 672 of scroll_mixed's). */
	_sgl_past_field(CHCTLA, (uint16_t)((VDP2_FIELDS_CHCTL_BITMAP << SGL_CHAR_NBG1_SHIFT) & VDP2_FIELDS_CHCTL_NBG1),
	    SGL_BITMAP_NBG1, (uint32_t)(type | size) << SGL_CHAR_NBG1_SHIFT);
	/* SGL exception, the whole address (a copy without it misses 8, and 53 of scroll_mixed's and 2 of
	 * scroll_kept's). */
	_sgl_bitmap_offset(VDP2_FIELDS_MPOFN_SHIFT(1), bitmap);
	_sgl_map_bank(1, bitmap);
}

void
slBitMapRbg0(uint16_t type, uint16_t size, void *bitmap)
{
	vdp2_scrn_bitmap_control_set(VDP2_SCRN_RBG0, type | size);
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_RBG0_PA, (vdp2_vram_t)bitmap);
	/* SGL exception, past the field: the arguments shifted to the high byte, their bits past RBG0's fields ORed in
	 * and bit 11, no one's, cleared (a copy without it misses 123, and 2899 of scroll_mixed's and 2 of
	 * scroll_kept's). */
	_sgl_past_field(CHCTLB, (uint16_t)((VDP2_FIELDS_CHCTL_BITMAP << SGL_CHAR_RBG0_SHIFT) & VDP2_FIELDS_CHCTL_RBG0),
	    SGL_BITMAP_RBG0, (uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT);
	/* SGL exception, the whole address: MPOFR is the address from bit 17 on, all 16 bits, rotation parameter B's
	 * field and the bits no one's too, where Janus writes A's field from the place (25E00000H leaves 12F0H) (a copy
	 * without it misses 145, and 159 of scroll_mixed's and 4 of scroll_kept's). */
	_sgl_past_field(MPOFR, 0, SGL_WORD_MASK, _sgl_address(bitmap) >> VDP2_FIELDS_BITMAP_OFFSET_SHIFT);
}

/* slBMPalette's byte keeps bits 5 and 4 once set, the special priority and special color calculation bits of BMPNA's
 * and BMPNB's bytes (ST-058-R2 4.9, Bit Map Palette Number Register, p. 112), and everything else is the argument's:
 * (old byte AND 30H) OR the argument's low byte (scroll.md, #380; round 2's 001FH and then 0 leave 10H). */
#define SGL_BMP_KEEP	0x0030

/* The number names the byte at BMPNA's high byte + the number: 0 is BMPNA's high byte (NBG1's), 1 its low one
 * (NBG0's), 3 BMPNB's low one (RBG0's), Janus's group (vdp2/fields.h, #613); 4 is PNCN0's high byte and from F4H on it
 * is past 11FH (scroll.md, #380): _sgl_byte_past (a copy without it misses 247). */
void
slBMPalette(uint16_t number, uint16_t palette)
{
	if (vdp2_regs_number_byte_bits_set(BMPNA, VDP2_FIELDS_BMPN_FIRST, VDP2_FIELDS_BMPN_LAST, number,
	    (uint8_t)~SGL_BMP_KEEP, (uint8_t)palette)) {
		/* SGL exception, a field ORed and never cleared: bits 5 and 4 take the argument's only where it has them,
		 * so a byte that has them keeps them (a copy without it misses 68). */
		vdp2_regs_number_byte_bits_set(BMPNA, VDP2_FIELDS_BMPN_FIRST, VDP2_FIELDS_BMPN_LAST, number,
		    (uint8_t)(palette & SGL_BMP_KEEP), (uint8_t)palette);
	} else {
		_sgl_byte_past((int32_t)BMPNA + number, SGL_BMP_KEEP, palette);
	}
}

/* -- The scroll position and scale -- */

/* A FIXED in a register pair: its high 16 bits in the first, its low 16 in the second, all of them, which is Janus's
 * 32-bit sc0 and sc1 (#571). The low byte, which the VDP2 doesn't use for SCXDNx, SCYDNx and ZMxDNx, is the
 * fraction's low byte, not 0 (scroll.md, #380: 164 lines of slScrPosNbg0/1, one with the low byte at 0 misses 60).
 * //? Which bits of SCXDN and SCYDN the picture uses on the console isn't measured (ST-058-R2 says the high byte). */
void
slScrPosNbg0(FIXED x, FIXED y)
{
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, x);
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, y);
}

void
slScrPosNbg1(FIXED x, FIXED y)
{
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG1, x);
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG1, y);
}

/* NBG2 and NBG3 have whole dots alone: 12.5 gives 000C and -100.25 FF9B, rounded down, as Janus's whole part
 * (fix16_int32_to, an arithmetic shift) gives them (#571). */
void
slScrPosNbg2(FIXED x, FIXED y)
{
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG2, x);
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG2, y);
}

void
slScrPosNbg3(FIXED x, FIXED y)
{
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG3, x);
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG3, y);
}

/* The coordinate increment for a scale is Janus's vdp2_fields_reduction_step (#615): 2^32 / scale, both signed,
 * cut toward zero, the nearest that fits past 32 signed bits, so 1.5 gives 0000.AAAA and -100.25 FFFF.FD73, and scales
 * 0, 1 and 2 7FFFFFFF; SGL's in every state (scroll.md, #380: 328 lines; one that divides unsigned misses 104). In
 * Janus's 32-bit zm0 and zm1, all of it (#571). //? The scale -1 (FFFFFFFF): its quotient, -2^32, doesn't fit either.
 * The native gave 0, because its divider doesn't flag that overflow (#519), and the console's value isn't measured
 * (scroll.md leaves it as a //?): Janus's nearest value that fits, 80000000, until the console says. */
void
slScrScaleNbg0(FIXED x, FIXED y)
{
	vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG0, vdp2_fields_reduction_step(x));
	vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG0, vdp2_fields_reduction_step(y));
}

void
slScrScaleNbg1(FIXED x, FIXED y)
{
	vdp2_scrn_reduction_x_set(VDP2_SCRN_NBG1, vdp2_fields_reduction_step(x));
	vdp2_scrn_reduction_y_set(VDP2_SCRN_NBG1, vdp2_fields_reduction_step(y));
}

/* The number names the byte at ZMCTL's high byte + the number, replaced whole: 0 its high byte (NBG1's), 1 its low one
 * (NBG0's), Janus's group (vdp2/fields.h, #613; round 2). From 2 on it is in the registers after ZMCTL, and from 88H on
 * past 11FH (scroll.md, #380): _sgl_byte_past (a copy without it misses 279). */
void
slZoomMode(uint16_t number, uint16_t mode)
{
	if (!vdp2_regs_number_byte_bits_set(ZMCTL, VDP2_FIELDS_ZMCTL_FIRST, VDP2_FIELDS_ZMCTL_LAST, number,
	    SGL_BYTE_WHOLE, (uint8_t)mode)) {
		_sgl_byte_past((int32_t)ZMCTL + number, 0, mode);
	}
}

/* -- Priority, color calculation and color offset -- */

/* The number, signed, names the byte at PRINA's high byte + the number: -8 to -1 the sprite's registers PRISA to
 * PRISD (scnSPR0 to scnSPR7; -1 is PRISD's low byte, round 2) and 0 to 5 PRINA to PRIR, Janus's group (vdp2/fields.h,
 * #613). From 6 on, and before -8, it is in the registers around them, and from 28H on, or before -F8H, outside the
 * copy (scroll.md, #380): _sgl_byte_past (a copy without it misses 108). */
void
slPriority(int16_t number, uint16_t priority)
{
	if (!vdp2_regs_number_byte_bits_set(PRINA, VDP2_FIELDS_PRI_FIRST, VDP2_FIELDS_PRI_LAST, number, SGL_BYTE_WHOLE,
	    (uint8_t)priority)) {
		_sgl_byte_past((int32_t)PRINA + number, 0, priority);
	}
}

/* The number, signed, names the byte at CCRNA's high byte + the number: -8 to -1 the sprite's registers CCRSA to
 * CCRSD (-1 is CCRSD's low byte, round 2) and 0 to 7 CCRNA to CCRLB, Janus's group (vdp2/fields.h, #613). From 8 on,
 * and before -8, it is in the registers around them, and from 18H on, or before -108H, outside the copy (scroll.md,
 * #380): _sgl_byte_past (a copy without it misses 108). */
void
slColRate(int16_t number, uint16_t rate)
{
	if (!vdp2_regs_number_byte_bits_set(CCRNA, VDP2_FIELDS_CCR_FIRST, VDP2_FIELDS_CCR_LAST, number, SGL_BYTE_WHOLE,
	    (uint8_t)rate)) {
		_sgl_byte_past((int32_t)CCRNA + number, 0, rate);
	}
}

#define SGL_BGON_TRANSPARENT		0xFF00	/* BGON's high byte, which SGL writes whole */
#define SGL_BGON_TRANSPARENT_SHIFT	8

/* BGON's transparent display enables from the argument's bits 4 to 0, through Janus's BGON setter, which takes the
 * whole register, with the register from vdp2/fields.h's vdp2_fields_bgon_tpon (#571, #613). */
void
slScrTransparent(uint16_t screens)
{
	const vdp2_scrn_disp_t display = vdp2_scrn_display_get();
	const uint16_t bgon = vdp2_fields_bgon_tpon((uint16_t)display, screens);

	vdp2_scrn_display_set((vdp2_scrn_disp_t)bgon);
	/* SGL exception, past the field: BGON's high byte is the argument's low byte whole, so its bits 7 to 5 reach
	 * bits 15 to 13, which are no screen's (a copy without it misses 3). */
	_sgl_past_field(BGON, (uint16_t)(VDP2_FIELDS_BGON_TPON << VDP2_FIELDS_BGON_TPON_SHIFT), SGL_BGON_TRANSPARENT,
	    ((uint32_t)screens << SGL_BGON_TRANSPARENT_SHIFT) & SGL_BGON_TRANSPARENT);
}

#define SGL_SPCTL_CC_NUMBER		0x0700	/* SPCTL's color calculation number, bits 10 to 8 */
#define SGL_SPCTL_CC_CONDITION		0x3000	/* and its condition, bits 13 and 12 */
#define SGL_SPCTL_CONDITION_SHIFT	4	/* the condition's place in the high byte */

static uint16_t
_sgl_swap_bytes(uint16_t value)
{
	return (uint16_t)((value << SGL_BYTE_BITS) | (value >> SGL_BYTE_BITS));
}

/* SPCTL's color calculation number from the argument's bits 2 to 0 (vdp2/fields.h, #613). SGL's argument is the
 * register's high byte in its low one, which is why ours moves it 8 bits. */
void
slSpriteCCalcNum(uint16_t number)
{
	vdp2_regs_field_set(SPCTL, VDP2_FIELDS_SPCTL_SPCCN, VDP2_FIELDS_SPCTL_SPCCN_SHIFT, number);
	/* SGL exception, past the field: SGL ORs the argument with its two bytes swapped, so the rest of its low byte
	 * reaches SPCTL's high one and its high byte the low one, the sprite type and window bits (round 2: 0400H to
	 * bit 2, 8000H to bit 7) (a copy without it misses 13). */
	_sgl_past_field(SPCTL, SGL_SPCTL_CC_NUMBER, SGL_SPCTL_CC_NUMBER, _sgl_swap_bytes(number));
}

/* SPCTL's color calculation condition from the argument's bits 1 and 0 (vdp2/fields.h, #613). */
void
slSpriteCCalcCond(uint16_t condition)
{
	vdp2_regs_field_set(SPCTL, VDP2_FIELDS_SPCTL_SPCCCS, VDP2_FIELDS_SPCTL_SPCCCS_SHIFT, condition);
	/* SGL exception, past the field: as slSpriteCCalcNum's, four bits to the left first: 0008H to bit 15, 0040H to
	 * bit 2 and 0800H to bit 7, and bits 12 to 15 nowhere (round 2) (a copy without it misses 14). */
	_sgl_past_field(SPCTL, SGL_SPCTL_CC_CONDITION, SGL_SPCTL_CC_CONDITION,
	    _sgl_swap_bytes((uint16_t)((uint32_t)condition << SGL_SPCTL_CONDITION_SHIFT)));
}

#define SGL_CCCTL_REPLACED	0x0FFF	/* round 2: 1000H, 2000H and 4000H stay through the calls that follow */
#define SGL_CCCTL_ENABLES	0x00FF	/* CCCTL's low byte */

/* CCCTL's enables and mode bits from the argument (vdp2/fields.h, #613). */
void
slColorCalc(uint16_t mode)
{
	vdp2_regs_field_set(CCCTL, VDP2_FIELDS_CCCTL_ENABLES_MODES, 0, mode);
	/* SGL exception, past the field: SGL replaces bits 11 to 0 whole, 11 and 7 too, which are no one's, and ORs the
	 * argument's bits 15 to 12 in, the extended color calculation's, which stay through the calls that follow
	 * (round 2) (a copy without it misses 6). */
	_sgl_past_field(CCCTL, VDP2_FIELDS_CCCTL_ENABLES_MODES, SGL_CCCTL_REPLACED, mode);
}

/* CCCTL's enables from the argument (vdp2/fields.h, #613): scroll.md, #380: 102 lines from CCCTL FFFF, 0000, FF00,
 * 00FF, 8000 and 5A5A; a copy that writes all 16 bits misses 83. */
void
slColorCalcOn(uint16_t screens)
{
	vdp2_regs_field_set(CCCTL, VDP2_FIELDS_CCCTL_ENABLES, 0, screens);
	/* SGL exception, past the field: CCCTL's low byte is the argument's whole, bit 7 too (a copy without it misses
	 * 1). */
	_sgl_past_field(CCCTL, VDP2_FIELDS_CCCTL_ENABLES, SGL_CCCTL_ENABLES, screens & SGL_CCCTL_ENABLES);
}

#define SGL_RAMCTL_COLOR_MODE		0x3000	/* RAMCTL's color RAM mode, bits 13 and 12 */
#define SGL_RAMCTL_COLOR_MODE_SHIFT	12

/* RAMCTL's color RAM mode from the argument, in the shadow, which the frame writes to the VDP2 after V-blank-in
 * (vdp2/fields.h, #613): SGL's choice of when, where Janus's vdp2_cram_mode_set writes RAMCTL during the call. */
void
slColRAMMode(uint16_t mode)
{
	vdp2_regs_field_set(RAMCTL, VDP2_FIELDS_RAMCTL_CRMD, VDP2_FIELDS_RAMCTL_CRMD_SHIFT, mode);
	/* SGL exception, past the field: the argument's bits 2 and 3 reach RAMCTL's 14 and 15, and stay (round 2: 4 and
	 * then 8 give 4327 and C327) (a copy without it misses 14). */
	_sgl_past_field(RAMCTL, SGL_RAMCTL_COLOR_MODE, SGL_RAMCTL_COLOR_MODE,
	    (uint32_t)(uint16_t)((uint32_t)mode << SGL_RAMCTL_COLOR_MODE_SHIFT));
}

/* Each color offset's 9 bits from its argument (vdp2/fields.h, #613). */
void
slColOffsetA(int16_t red, int16_t green, int16_t blue)
{
	vdp2_regs_field_set(COAR, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)red);
	vdp2_regs_field_set(COAG, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)green);
	vdp2_regs_field_set(COAB, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)blue);
	/* SGL exception, past the field: each register is the argument whole, 16 bits (-1 gives FFFF)
	 * (a copy without it misses 29). */
	_sgl_past_field(COAR, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)red);
	_sgl_past_field(COAG, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)green);
	_sgl_past_field(COAB, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)blue);
}

void
slColOffsetB(int16_t red, int16_t green, int16_t blue)
{
	vdp2_regs_field_set(COBR, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)red);
	vdp2_regs_field_set(COBG, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)green);
	vdp2_regs_field_set(COBB, VDP2_FIELDS_COLOR_OFFSET, 0, (uint16_t)blue);
	/* SGL exception, past the field: as slColOffsetA's (a copy without it misses 26). */
	_sgl_past_field(COBR, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)red);
	_sgl_past_field(COBG, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)green);
	_sgl_past_field(COBB, VDP2_FIELDS_COLOR_OFFSET, SGL_WORD_MASK, (uint16_t)blue);
}

/* CLOFEN's screens from the argument (vdp2/fields.h, #613), and CLOFSL stays (scroll.md, #540: 19 calls from CLOFEN
 * and CLOFSL 5A5A; a copy that ORs the argument into CLOFEN misses 17). */
void
slColOffsetOn(uint16_t screens)
{
	vdp2_regs_field_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);
	/* SGL exception, past the field: CLOFEN is the argument whole, 0x80 and 0x100 included (a copy without it
	 * misses 27). */
	_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, SGL_WORD_MASK, screens);
}

/* The screens get color offset A: their bits set in CLOFEN and cleared in CLOFSL, so a screen given offset B loses
 * it; every other bit of both stays (vdp2/fields.h, #613; scroll.md, #380: 153 lines from nine pairs of CLOFEN and
 * CLOFSL; a copy that leaves CLOFSL alone misses 72). */
void
slColOffsetAUse(uint16_t screens)
{
	vdp2_regs_field_bits_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);
	vdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, 0);
	/* SGL exception, past the field: the argument's bits past the screens' are set in CLOFEN and cleared in CLOFSL
	 * too (a copy without it misses 90). */
	_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);
	_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, 0);
}

/* The screens get color offset B: their bits set in both CLOFEN and CLOFSL; every other bit stays (vdp2/fields.h,
 * #613; scroll.md, #380: 153 lines; a copy that clears them in CLOFSL, as slColOffsetAUse does, misses 144). The
 * section's round 2, where CLOFEN came out as the argument alone, called slColOffsetOn(0) before each call, which
 * clears CLOFEN first (scroll.md, #540): the rule gives its 18 lines too. */
void
slColOffsetBUse(uint16_t screens)
{
	vdp2_regs_field_bits_set(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);
	vdp2_regs_field_bits_set(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, screens, SGL_WORD_MASK);
	/* SGL exception, past the field: the argument's bits past the screens' are set in both too
	 * (a copy without it misses 102). */
	_sgl_past_field(CLOFEN, VDP2_FIELDS_CLOF_SCREENS, 0, screens);
	_sgl_past_field(CLOFSL, VDP2_FIELDS_CLOF_SCREENS, 0, screens);
}

/* -- Rotation and the back screen -- */

/* RPMD's mode from the argument's bits 1 and 0 (vdp2/fields.h, #613). */
void
slRparaMode(uint16_t mode)
{
	vdp2_regs_field_set(RPMD, VDP2_FIELDS_RPMD, 0, mode);
	/* SGL exception, past the field: RPMD is the argument whole (4 gives 0004) (a copy without it misses 15). */
	_sgl_past_field(RPMD, VDP2_FIELDS_RPMD, SGL_WORD_MASK, mode);
}

/* The color at the address, and BKTAU and BKTAL, as one longword, the address in words (vdp2/fields.h), all 32
 * bits: nothing of the old BKTA stays, BKTAU's bit 15 included, and the address isn't cut to the bits the VDP2 reads
 * (scroll.md, #380: 0x25E3FFFE gives 12F1 and FFFF, 0x05E3FFFE 02F1 and FFFF; 125 lines). That is Janus's
 * vdp2_scrn_back_color_address_set (#581). //? An address with bit 31 or bit 0 set isn't measured: there the shift
 * is logical, and the color is written at the address as given. */
void
slBack1ColSet(void *address, uint16_t color)
{
	const rgb1555_t rgb = { .raw = color };

	vdp2_scrn_back_color_address_set(_sgl_address(address), rgb);
}

/* -- The rotation parameter tables and the coefficient table (#380, #250) -- */

/* SGL's copy of the two tables, A and B, in the VDP2's layout (vdp2/fields.h), each value a longword as the VDP2
 * reads it. Every V-blank-in takes both to VDP2 VRAM, 60H bytes each, table A where slRparaInitSet was told and B
 * 80H after it, whether they changed or not; the 20H after each isn't written (scroll.md, slRparaInitSet: a
 * longword the program marked in VRAM holds SGL's value again after the next V-blank). Until slRparaInitSet the
 * tables are slInitSystem's, where RPTA points. The memory is this module's, and Janus keeps it and copies it
 * (vdp2_scrn_rotation_tables_set and _sync, #581): table A goes where slRparaInitSet was told, not where the VDP2
 * reads it, which differs when the address's bit 7 is set (RPTA6, ST-058-R2 6.3, p. 158-159: 0x25E10080 among
 * scroll.md's four addresses). */
#define SGL_RPARA_A		0
#define SGL_RPARA_B		1
#define SGL_RPARA_COUNT		2
#define SGL_LONG_BYTES		4
#define SGL_FIXED_ONE_UNIT	0x00010000	/* 1.0 */

static vdp2_scrn_rotation_table_t _sgl_rotation[SGL_RPARA_COUNT];
static uint32_t _sgl_rotation_current = SGL_RPARA_A;
/* The center slScrMatSet takes Mx and My from, kept beside the tables as table A's Cx and Cy longword: what
 * slInitSystem's tables hold (256.0 and 256.0) and then what slRparaInitSet puts in them (scroll.md, slScrMatSet,
 * #380, #541). */
static uint32_t _sgl_rotation_center;
/* The coefficient table each parameter was last given by slKtableRA or slKtableRB, and its mode: what slScrMatSet
 * fills or reads. The address 0 is none (scroll.md, slScrMatSet, #947: until it is called again with address 0 and
 * mode 0). //? The address 0 with a mode isn't measured: none too. */
static struct {
	const void *address;
	uint16_t mode;
} _sgl_ktables[SGL_RPARA_COUNT];

void
_sgl_rotation_init(uint32_t address, const uint8_t *tables)
{
	for (uint32_t t = 0; t < SGL_RPARA_COUNT; t++) {
		vdp2_scrn_rotation_table_read(_sgl_rotation[t], &tables[t * VDP2_FIELDS_RPT_B_OFFSET]);
		_sgl_ktables[t].address = NULL;
		_sgl_ktables[t].mode = 0;
	}
	vdp2_scrn_rotation_tables_set((vdp2_vram_t)address, (const vdp2_scrn_rotation_table_t *)_sgl_rotation);
	_sgl_rotation_current = SGL_RPARA_A;
	_sgl_rotation_center = _sgl_rotation[SGL_RPARA_A][VDP2_FIELDS_RPT_CX_CY];
}

uint32_t *
_sgl_rotation_table(uint32_t which)
{
	return _sgl_rotation[(which == SGL_RPARA_A) ? SGL_RPARA_A : SGL_RPARA_B];
}

void
_sgl_rotation_commit(void)
{
	vdp2_scrn_rotation_tables_sync();
}

/* Table A at the address and B 80H after it. Both are Janus's vdp2_scrn_rotation_table_init for SGL's screen and
 * slPerspective's distance (#615): dYst, dX, A, E, kx and ky 1.0, Px and Cx half the screen's width and Py and Cy half
 * its height, Pz and Cz the distance's whole dots, and 0 in the rest, but KAst, dKAst and dKAx, which keep what the
 * tables held (scroll.md, #250, #380: the 22 resolutions). RPTAU and RPTAL are Janus's
 * vdp2_scrn_rotation_table_address_set, the table's place in VRAM in words.
 * SGL exception, the whole address: RPTAU and RPTAL take the CPU's address in words, as one longword, all 32 bits
 * (0x25E7FF00 gives 12F3 and FF80, where the place gives 0003 and FF80) (a copy without it misses 4).
 * //? The distance's fraction: every distance measured was whole, and Pz is whole dots (ST-058-R2 Figure 6.3).
 * Whether SGL's V-blank copy goes where RPTA says or to an address kept beside it isn't measured; both are the same
 * address here. */
static inline void
_sgl_rpta_whole(uint32_t a)
{
	const uint32_t words = vdp2_fields_word_address(a);

	_sgl_past_field(RPTAU, 0, SGL_WORD_MASK, words >> SGL_FIXED_BITS);
	_sgl_past_field(RPTAL, 0, SGL_WORD_MASK, words & SGL_WORD_MASK);
}

void
slRparaInitSet(ROTSCROLL *address)
{
	const uint32_t a = _sgl_address(address);

	vdp2_scrn_rotation_table_address_set((vdp2_vram_t)a);
	_sgl_rpta_whole(a);
	vdp2_scrn_rotation_tables_set((vdp2_vram_t)a, (const vdp2_scrn_rotation_table_t *)_sgl_rotation);

	for (uint32_t t = 0; t < SGL_RPARA_COUNT; t++) {
		vdp2_scrn_rotation_table_init(_sgl_rotation[t], _sgl_system.width, _sgl_system.height,
		    _sgl_system.screen_dist);
	}
	_sgl_rotation_center = _sgl_rotation[SGL_RPARA_A][VDP2_FIELDS_RPT_CX_CY];
}

/* 0 chooses table A for slScrMatSet, and every other value B; A before any call (scroll.md, #250, #380). */
void
slCurRpara(uint16_t which)
{
	_sgl_rotation_current = (which == 0) ? SGL_RPARA_A : SGL_RPARA_B;
}

/* The coefficient's address goes from 0 to 511 over the screen's corners (scroll.md, #380). */
#define SGL_KTABLE_SPAN		511
/* The SH-2's division unit past 32 bits, and by 0 (scroll.md, slScrMatSet, #541: 7FFF FFFF0000H / 1 gives 7FFFFFFFH
 * and its negative 80000000H; 1.0, -1.0 and 0 by 0 give 7FFFFFFFH, 80000000H and 7FFFFFFFH, on the console too). */
#define SGL_KTABLE_HIGH		INT32_MAX
#define SGL_KTABLE_LOW		INT32_MIN
#define SGL_HIRES_640		640
#define SGL_HIRES_704		704
#define SGL_HIRES_HALF		2

static inline uint32_t
_sgl_abs(FIXED v)
{
	return (v < 0) ? (uint32_t)0 - (uint32_t)v : (uint32_t)v;
}

/* A 64-bit dividend over q as the SH-2's division unit leaves it: truncated toward 0, 7FFFFFFF past 32 bits above and
 * 80000000 below, and by 0 7FFFFFFF when the dividend is 0 or more and 80000000 when it is below 0 (scroll.md,
 * slScrMatSet, #541). */
static inline uint32_t
_sgl_ramp_div(int64_t dividend, int32_t q)
{
	if (q == 0) {
		return (uint32_t)((dividend >= 0) ? SGL_KTABLE_HIGH : SGL_KTABLE_LOW);
	}

	const int64_t quotient = dividend / q;

	if (quotient > SGL_KTABLE_HIGH) {
		return (uint32_t)SGL_KTABLE_HIGH;
	}
	if (quotient < SGL_KTABLE_LOW) {
		return (uint32_t)SGL_KTABLE_LOW;
	}
	return (uint32_t)(int32_t)quotient;
}

/* SGL exception, the span divided first, in 32 bits (#615, #541): SGL takes x = M02 and y = M12, their signs changed
 * when tz is above 0, p = W x and r = H y each kept to 32 bits and read as signed, a and b their absolute values
 * (80000000H stays), S = a + b in 32 bits read as signed and q = S / 511 truncated toward 0, with W and H the ramp's
 * last dot and line; N = a when p is below 0 plus b when r is below 0, in 32 bits; KAst = (N << 16) / q,
 * dKAst = (y << 16) / q and dKAx = (x << 16) / q, each by _sgl_ramp_div (scroll.md, #250, #380, #541;
 * records/slScrMatSet.txt's 480 and records/slScrMatSet_wrap.txt's 639, all given). While W |x| + H |y| stays below
 * 2^31 that is q rounded down from the exact span, which loses up to a unit of it: on records/slScrMatSet.txt's
 * matrices SGL's KAst, dKAst and dKAx are off the exact ramp by up to 28542, 730.6 and 607.3 units of 1/65536, and
 * the exact ramp is 29 of them (sdk/tests/screen_plane.py). From 2^31 on the products and the sum wrap, and KAst
 * isn't the screen's corners' any more (a copy without it gives 1190
 * differences over the two records' 1122 tables and records/scroll_ktable.txt's 119).
 * A tz of 80000000H counts as above 0 (_sgl_depth_edge; read below 0 it misses 4 of records/scroll_ktable.txt's
 * tables; //? with no coefficient table it isn't measured).
 * N as the 64-bit dividend is read as signed: scroll.md says "in 32 bits", and N read as unsigned misses 47 of the
 * 639 (records/slScrMatSet_wrap.txt, where N reaches 80000000H and above). */
static inline void
_sgl_ramp_q(uint32_t *r, FIXED x, FIXED y, FIXED tz, uint32_t w, uint32_t h)
{
	if ((tz > 0) || (tz == SGL_KTABLE_LOW)) {
		x = (FIXED)((uint32_t)0 - (uint32_t)x);
		y = (FIXED)((uint32_t)0 - (uint32_t)y);
	}

	const int32_t p = (int32_t)(w * (uint32_t)x);
	const int32_t s = (int32_t)(h * (uint32_t)y);
	const uint32_t a = _sgl_abs(p);
	const uint32_t b = _sgl_abs(s);
	const int32_t q = (int32_t)(a + b) / SGL_KTABLE_SPAN;
	const int32_t n = (int32_t)(((p < 0) ? a : 0) + ((s < 0) ? b : 0));

	r[VDP2_FIELDS_RPT_KAST] = _sgl_ramp_div((int64_t)n * SGL_FIXED_ONE_UNIT, q);
	r[VDP2_FIELDS_RPT_DKAST] = _sgl_ramp_div((int64_t)y * SGL_FIXED_ONE_UNIT, q);
	r[VDP2_FIELDS_RPT_DKAX] = _sgl_ramp_div((int64_t)x * SGL_FIXED_ONE_UNIT, q);
}

/* -- slScrMatSet with a coefficient table (scroll.md, "With a coefficient table (#947)"; records/scroll_ktable.txt) -- */

/* K_FIX in slKtable's mode: the table is slMakeKtable's, and slScrMatSet writes none. */
#define SGL_KTABLE_FIX		0x0040
/* The coefficients slScrMatSet writes, and slMakeKtable's: number 16384 + n is 128 / n (2^7 / n). */
#define SGL_KTABLE_WRITTEN	512
#define SGL_KTABLE_MIDDLE	16384
#define SGL_KTABLE_ONE_SHIFT	7
/* The coefficients go to Janus in blocks computed on the stack, 1 KB each: libsgl's own size, which changes nothing
 * the VDP2 gets (slMakeKtable's 32768 are a multiple of it), and the writes are Janus's (vdp2_scrn_coeff_table_write,
 * #581). */
#define SGL_KTABLE_BLOCK	256
/* SGL's choice of how much of the table a screen may take and how large the matrix may get, gamemath's options: the
 * numbers' products below 2^44, so within 4096 of the middle, and the matrix below 4.0. */
#define SGL_KTABLE_NUMBER_BITS	44
#define SGL_KTABLE_MATRIX_BITS	18
/* 128.0 in 16.16 over a 16.16 distance, 2^39, the high word of the dividend. */
#define SGL_KTABLE_ONE_HIGH	(1UL << SGL_KTABLE_ONE_SHIFT)

/* KAst's place for the parameter's table: its first coefficient's number.
 * SGL exception, the number of a 1-word coefficient: slScrMatSet counts the address in 2-word coefficients whatever the
 * mode says, so with 1-word ones KAst points half the way into the bank, where slKtableRA's own KAst has the table's
 * (a copy without it gives 178 differences). */
static inline uint32_t
_sgl_ktable_base(const void *address, uint16_t mode, uint32_t past)
{
	uint32_t number = vdp2_fields_coefficient_number(_sgl_address(address), (mode & VDP2_FIELDS_KTCTL_KDBS) != 0);

	number = vdp2_fields_coefficient_number(_sgl_address(address), false);
	return vdp2_fields_kast(number + past);
}

/* SGL exception, tz at 80000000H (-32768.0): its negative is itself in 32 bits, so SGL takes it as above 0 with a
 * size of -2^31, and the scales and numbers come out below 0. gamemath has the plane on tz's side, at the largest
 * FIXED (a copy without it gives 11 differences, in the 7 lines of records/scroll_ktable.txt with that tz, whose
 * values scroll.md leaves open and this reading gives whole). */
static inline void
_sgl_depth_edge(fix16_screen_depth_t *depth, FIXED tz)
{
	if (tz != SGL_KTABLE_LOW) {
		return;
	}
	depth->start = -depth->start;
	depth->line = -depth->line;
	depth->dot = -depth->dot;
	depth->distance = SGL_KTABLE_LOW;
}

/* The 512 coefficients of the plane's depths over the screen, from the least to the largest, at the parameter's address:
 * gamemath's scales in Janus's coefficients, 2 words with the line color 0, or 1 word.
 * SGL exception, the step rounded down: SGL's depths go by S / 511 rounded down, S being W |x| + H |y|, so the last
 * coefficient falls up to 510 units of 1/65536 short of the largest depth. It is gamemath's step for S less what 511
 * leaves over (a copy without it gives 105
 * differences).
 * SGL exception, past the field: a scale the coefficient has no bits for, 128.0 or more in 2 words and 16.0 or more in
 * 1, keeps its low 23 bits or 14, where Janus's is the transparent dot (a copy without it gives 44
 * differences). So does one
 * below 0 in front of the eye, which only _sgl_depth_edge gives: the depth says which side it is. */
static inline bool
_sgl_coeff_past(int64_t depth, fix16_t scale, fix16_t most)
{
	return (depth >= 0) && ((scale < 0) || (scale > most));
}

static inline uint32_t
_sgl_coeff_scale(fix16_screen_scale_t *next)
{
	const int64_t depth = next->depth;
	const fix16_t scale = fix16_screen_plane_scale_next(next);

	if (_sgl_coeff_past(depth, scale, VDP2_FIELDS_COEFF_SCALE_MAX)) {
		return (uint32_t)scale & VDP2_FIELDS_COEFF_SCALE_MAX;
	}
	return vdp2_fields_coeff_scale(scale, 0);
}

static inline uint32_t
_sgl_coeff_scale_word(fix16_screen_scale_t *next)
{
	const int64_t depth = next->depth;
	const fix16_t scale = fix16_screen_plane_scale_next(next);

	if (_sgl_coeff_past(depth, scale, VDP2_FIELDS_COEFF_WORD_SCALE_MAX)) {
		return ((uint32_t)scale & VDP2_FIELDS_COEFF_WORD_SCALE_MAX) >> VDP2_FIELDS_COEFF_WORD_SHIFT;
	}
	return vdp2_fields_coeff_scale_word(scale);
}

static void
_sgl_ktable_write(const void *address, bool one_word, const fix16_screen_depth_t *depth, uint32_t width,
    uint32_t height)
{
	uint32_t block[SGL_KTABLE_BLOCK];
	fix16_screen_scale_t scale;
	uint32_t at = _sgl_address(address);
	uint32_t span = ((width - 1) * fix16_screen_plane_abs((fix16_t)depth->dot)) +
	    ((height - 1) * fix16_screen_plane_abs((fix16_t)depth->line));

	span -= span % SGL_KTABLE_SPAN;
	fix16_screen_plane_scale_start(&scale, depth->distance, fix16_screen_plane_depth_least(depth, width, height), span,
	    SGL_KTABLE_SPAN);
	if (one_word) {
		for (uint32_t i = 0; i < SGL_KTABLE_WRITTEN / 2; i++) {
			const uint32_t first = _sgl_coeff_scale_word(&scale);

			block[i] = (first << SGL_FIXED_BITS) | _sgl_coeff_scale_word(&scale);
		}
		vdp2_scrn_coeff_table_write((vdp2_vram_t)at, block, SGL_KTABLE_WRITTEN / 2);
		return;
	}
	for (uint32_t done = 0; done < SGL_KTABLE_WRITTEN; done += SGL_KTABLE_BLOCK) {
		for (uint32_t i = 0; i < SGL_KTABLE_BLOCK; i++) {
			block[i] = _sgl_coeff_scale(&scale);
		}
		vdp2_scrn_coeff_table_write((vdp2_vram_t)at, block, SGL_KTABLE_BLOCK);
		at += sizeof(block);
	}
}

/* The power of two SGL scales the matrix by to read slMakeKtable's table, gamemath's shift with SGL's sizes.
 * SGL exception, the bound of one bit: a shift of -1 counts as 0, so the matrix may reach 8.0, the last the VDP2's
 * element holds (ST-058-R2 Figure 6.2), and the numbers 8192 of the 16384 (a copy without it misses 20). */
static inline int32_t
_sgl_ktable_shift(const fix16_screen_depth_t *depth, const fix16_mat43_t *plane, uint32_t width, uint32_t height)
{
	uint32_t largest = 0;

	for (uint32_t row = 0; row < 2; row++) {
		const uint32_t sizes[] = { fix16_screen_plane_abs(plane->rotation.row[row].x),
			fix16_screen_plane_abs(plane->rotation.row[row].y), fix16_screen_plane_abs(plane->rotation.row[row].z) };

		for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
			largest = (sizes[i] > largest) ? sizes[i] : largest;
		}
	}

	int32_t shift = fix16_screen_plane_shift_calc(depth->distance, SGL_KTABLE_ONE_SHIFT,
	    fix16_screen_plane_depth_reach(depth, width, height), largest, SGL_KTABLE_NUMBER_BITS,
	    SGL_KTABLE_MATRIX_BITS);

	if (shift == -1) {
		shift = 0;
	}
	return shift;
}

/* SGL exception, the reciprocal first: SGL takes u = 2^39 / |tz| rounded down, 7FFFFFFFH past 31 bits, shifts it, and
 * multiplies: the bits u lost stay lost, up to one part in u, so the numbers are off gamemath's, each to the nearest,
 * by what the distance leaves of u (a copy without it gives 921 differences). A step below 0 rounds down, not toward 0. */
static inline void
_sgl_ktable_ramp(fix16_screen_ramp_t *ramp, const fix16_screen_depth_t *depth, int32_t shift)
{
	cpu_divu_64_32_set(SGL_KTABLE_ONE_HIGH, 0, (uint32_t)depth->distance);

	const int32_t t = fix16_screen_plane_scaled((fix16_t)cpu_divu_quotient_get(), shift);

	ramp->start = (fix16_t)((depth->start * t) >> SGL_FIXED_BITS);
	ramp->line = (fix16_t)((depth->line * t) >> SGL_FIXED_BITS);
	ramp->dot = (fix16_t)((depth->dot * t) >> SGL_FIXED_BITS);
}

/* The current matrix, M, in the table slCurRpara chose (scroll.md, #250, #380; records/slScrMatSet.txt): A to F, Mx
 * and My are Janus's vdp2_scrn_rotation_matrix_set from M's first two rows and translation (Mx and My the
 * translation less the table's Cx and Cy), and KAst, dKAst and dKAx gamemath's exact ramp of the coefficient's
 * address from 0 to 511 over the screen, along M02 and M12, the other way when tz is above 0
 * (fix16_screen_plane.h, #615); the rest of the table stays. SGL's choice of Janus's two centers the translation
 * counts from is the one kept apart from the table, _sgl_rotation_center (vdp2_scrn_rotation_matrix_center_set,
 * #825): the two differ only when a program writes Cx or Cy in the table itself, and with 0123H and 0045H written
 * there slScrMatSet after slTranslate(10.0, -20.0, 0) gave Mx -150.0 and My -132.0, where the table's would give
 * -281.0 and -89.0 (scroll.md, slScrMatSet; records/slScrMatSet_wrap.txt's "moved"). SGL's exception on top: the
 * ramp's q first, in 32 bits (_sgl_ramp_q).
 * SGL exception, half the screen at 640 and 704 dots (Sebas's ruling of 09-12-2026, #615): there SGL's ramp spans
 * half the width and half the height, so it reaches 511 at the screen's middle, where gamemath's spans the screen it
 * is given (scroll.md, #380's 22 resolutions: the width and height less 1 everywhere misses 55 of the 198 tables;
 * that run has no record in spec/, so sdk/tests/sgl_exceptions.py can't measure it again, and
 * records/slScrMatSet.txt's 320 by 224 doesn't show it). //? Whether the VDP2 reads RBG0's dots at half rate in
 * those modes: ST-058-R2 doesn't say, and nothing in it halves the lines; a console probe is proposed (#615).
 *
 * With a coefficient table given to the parameter (slKtableRA, slKtableRB; scroll.md, #947):
 * - Without K_FIX the ramp starts at the table's first coefficient, and the 512 coefficients the plane's depths take
 *   over the screen are written there, in VDP2 VRAM, inside the call (_sgl_ktable_write).
 * - With K_FIX the plane reads slMakeKtable's table around its middle: A to F are scaled by a power of two
 *   (_sgl_ktable_shift), and KAst, dKAst and dKAx are gamemath's numbers of the depths in that table, by the same
 *   power (fix16_screen_plane_table_ramp_calc). Nothing is written to VRAM.
 * The depth is gamemath's (fix16_screen_plane_depth_calc), the eye at half the screen, whole, and slPerspective's
 * distance. //? Depths, or W |x| + H |y|, near or past 2^31 aren't measured, and which of SGL's steps keep 32 bits
 * there: here the depth keeps 64 and a coefficient's stops at the largest FIXED. */
void
slScrMatSet(void)
{
	sgl_matrix_t m;
	fix16_mat43_t plane;
	fix16_screen_ramp_t ramp;
	uint32_t * const r = _sgl_rotation[_sgl_rotation_current];
	uint32_t width = _sgl_system.width;
	uint32_t height = _sgl_system.height;

	slGetMatrix(m);
	fix16_mat43_words_load(&plane, &m[0][0], FIX16_MAT43_LAYOUT_COLUMNS);

	const void * const table = _sgl_ktables[_sgl_rotation_current].address;
	const uint16_t mode = _sgl_ktables[_sgl_rotation_current].mode;
	const bool fixed = (table != NULL) && ((mode & SGL_KTABLE_FIX) != 0);
	fix16_screen_depth_t depth;
	int32_t shift = 0;

	fix16_screen_plane_depth_calc(&depth, &plane, width / 2, height / 2, _sgl_system.screen_dist);
	_sgl_depth_edge(&depth, plane.translation.z);
	if ((width == SGL_HIRES_640) || (width == SGL_HIRES_704)) {
		width /= SGL_HIRES_HALF;
		height /= SGL_HIRES_HALF;
	}
	if (fixed) {
		shift = _sgl_ktable_shift(&depth, &plane, width, height);
	}

	const fix16_t rows[2][3] = {
		{ fix16_screen_plane_scaled(plane.rotation.row[0].x, shift),
		  fix16_screen_plane_scaled(plane.rotation.row[0].y, shift),
		  fix16_screen_plane_scaled(plane.rotation.row[0].z, shift) },
		{ fix16_screen_plane_scaled(plane.rotation.row[1].x, shift),
		  fix16_screen_plane_scaled(plane.rotation.row[1].y, shift),
		  fix16_screen_plane_scaled(plane.rotation.row[1].z, shift) }
	};

	vdp2_scrn_rotation_matrix_center_set(r, rows, plane.translation.x, plane.translation.y, _sgl_rotation_center);
	if (fixed) {
		fix16_screen_plane_table_ramp_calc(&ramp, &depth, SGL_KTABLE_ONE_SHIFT, shift);
		_sgl_ktable_ramp(&ramp, &depth, shift);
		r[VDP2_FIELDS_RPT_KAST] = _sgl_ktable_base(table, mode, SGL_KTABLE_MIDDLE) + (uint32_t)ramp.start;
		r[VDP2_FIELDS_RPT_DKAST] = (uint32_t)ramp.line;
		r[VDP2_FIELDS_RPT_DKAX] = (uint32_t)ramp.dot;
		return;
	}
	fix16_screen_plane_ramp_calc(&ramp, &plane, width, height, SGL_KTABLE_SPAN);
	r[VDP2_FIELDS_RPT_KAST] = (uint32_t)ramp.start;
	r[VDP2_FIELDS_RPT_DKAST] = (uint32_t)ramp.line;
	r[VDP2_FIELDS_RPT_DKAX] = (uint32_t)ramp.dot;
	_sgl_ramp_q(r, m[0][2], m[1][2], m[SGL_MATRIX_ROW_T][2], width - 1, height - 1);
	if (table != NULL) {
		r[VDP2_FIELDS_RPT_KAST] += _sgl_ktable_base(table, mode, 0);
		_sgl_ktable_write(table, (mode & VDP2_FIELDS_KTCTL_KDBS) != 0, &depth, width, height);
	}
}

/* The current matrix becomes its inverse, as slInversMatrix makes it, and then turns to the plane for slScrMatSet:
 * gamemath's fix16_screen_plane_mirror_z changes the sign of its z column, SGL's third row (scroll.md, #250: 2000
 * matrices; #615). The inverse is slInversMatrix's (math.c). */
void
slScrMatConv(void)
{
	sgl_matrix_t m;
	fix16_mat43_t plane;

	slInversMatrix();
	slGetMatrix(m);
	fix16_mat43_words_load(&plane, &m[0][0], FIX16_MAT43_LAYOUT_COLUMNS);
	fix16_screen_plane_mirror_z(&plane);
	fix16_mat43_words_store(&plane, &m[0][0], FIX16_MAT43_LAYOUT_COLUMNS);
	slLoadMatrix(m);
}

/* slKtableRA and slKtableRB's mode: its bit 1 is the VDP2's coefficient size bit (RxKDBS, vdp2/fields.h), and its
 * bit 5, K_DOT, which isn't one of KTCTL's, is what makes SGL give the coefficient's bank to the coefficient table
 * in RAMCTL (scroll.md, #380). */
#define SGL_KTABLE_DOT		0x0020

/* The coefficient table at the address for one rotation parameter (scroll.md, #380: 552 lines from seven RAMCTL
 * values and KTCTL and KTAOF FFFF and 5A5A; a copy that leaves RAMCTL alone misses 272, one with the word size
 * turned over gets 170 tables wrong): KTCTL's fields for the parameter, its RxKTAOS and the table's KAst from the
 * coefficient's number are Janus's vdp2_scrn_rotation_coeff_set (#615); with the mode's bit 5 the address's bank
 * becomes the coefficient table's, Janus's vdp2_scrn_rotation_bank_set with SGL's choice of one bank to a use,
 * VDP2_SCRN_BANK_MOVE (#614); nothing in the other table, and nothing in VDP2 during the call.
 * SGL exception, past the field: KTCTL's byte for the parameter is cleared and the mode ORed over it, bits 7 to 5 too,
 * which are no one's, for A all 16 bits of the mode, so bits 8 and up reach B's byte, for B its low byte shifted into
 * the high one (a copy without it misses 1885 of slKtableRA's and 1813 of slKtableRB's).
 * SGL exception, past the field: KTAOF's byte for the parameter is cleared, bits 7 to 3 too (a copy without it misses
 * 538 of each's).
 * SGL exception, the whole address: RxKTAOS from the coefficient's number of the CPU's address, not of its place in
 * VRAM; the same in VRAM, whose base has 0 in those bits, but an address outside it gives its own (round 2's
 * 05100000H gives 4) (a copy without it misses 17 of slKtableRA's; slKtableRB's records
 * have no such address). //? What the VDP2 reads with a table outside its VRAM
 * isn't measured.
 * The address and the mode stay for slScrMatSet, which fills or reads the table from then on (#947). */
static void
_sgl_ktable(vdp2_scrn_t screen, uint32_t table, uint32_t byte_mask, uint32_t shift, uint32_t mode_mask,
    const void *address, uint16_t mode)
{
	const uint32_t kast = vdp2_scrn_rotation_coeff_set(screen, (vdp2_vram_t)address, mode);

	_sgl_past_field(KTCTL, (uint16_t)(VDP2_FIELDS_KTCTL_FIELDS << shift), (uint16_t)byte_mask,
	    ((uint32_t)mode & mode_mask) << shift);
	_sgl_past_field(KTAOF, (uint16_t)(VDP2_FIELDS_KTAOS_MASK << shift), (uint16_t)byte_mask, 0);
	_sgl_past_field(KTAOF, 0, (uint16_t)(VDP2_FIELDS_KTAOS_MASK << shift),
	    vdp2_fields_ktaos(vdp2_fields_coefficient_number(_sgl_address(address),
	    (mode & VDP2_FIELDS_KTCTL_KDBS) != 0)) << shift);
	if ((mode & SGL_KTABLE_DOT) != 0) {
		vdp2_scrn_rotation_bank_set((vdp2_vram_t)address, VDP2_VRAM_USAGE_TYPE_COEFF_TBL, VDP2_SCRN_BANK_MOVE);
	}
	_sgl_rotation[table][VDP2_FIELDS_RPT_KAST] = kast;
	_sgl_ktables[table].address = address;
	_sgl_ktables[table].mode = mode;
}

void
slKtableRA(void *address, uint16_t mode)
{
	_sgl_ktable(VDP2_SCRN_RBG0_PA, SGL_RPARA_A, VDP2_FIELDS_KTCTL_RA_MASK, 0, SGL_WORD_MASK, address, mode);
}

void
slKtableRB(void *address, uint16_t mode)
{
	_sgl_ktable(VDP2_SCRN_RBG0_PB, SGL_RPARA_B, VDP2_FIELDS_KTCTL_RA_MASK << VDP2_FIELDS_KTCTL_RB_SHIFT,
	    VDP2_FIELDS_KTCTL_RB_SHIFT,
	    SGL_BYTE_MASK, address, mode);
}

/* SGL's perspective coefficient table, 32768 two-word coefficients written to the address during the call
 * (scroll.md, #250: its SHA-256; #380: the same in four resolutions and two perspectives, and off a bank's start):
 * longword i is Janus's vdp2_fields_coeff_perspective(i, 16384), n = i - 16384 (#615): below 2 the transparency bit
 * and all seven line color bits; from 2 on the coefficient 128 / n and 127 - (n + 6) / 8, never below 0, as its line
 * color (ST-058-R2 Figure 6.7).
 * SGL exception, rounded down: SGL's coefficient is 800000H / n rounded down, where Janus's is the nearest, a unit of
 * 1/65536 lower in 8146 of the 16382 (a copy without it misses 2, both tables' SHA-256).
 * //? An address that isn't a multiple of 4 isn't measured. */
#define SGL_KTABLE_LONGS	32768

/* SGL's coefficient, rounded down (the exception above). */
static inline uint32_t
_sgl_ktable_floor(uint32_t value, uint32_t i)
{
	const int32_t n = (int32_t)i - SGL_KTABLE_MIDDLE;

	if (n < VDP2_FIELDS_COEFF_PERSPECTIVE_FIRST) {
		return value;
	}

	return (value & ~VDP2_FIELDS_COEFF_VALUE_MASK) |
	    ((uint32_t)(VDP2_FIELDS_COEFF_PERSPECTIVE_ONE / n) & VDP2_FIELDS_COEFF_VALUE_MASK);
}

void
slMakeKtable(void *address)
{
	uint32_t block[SGL_KTABLE_BLOCK];
	uint32_t used = 0;
	uint32_t at = _sgl_address(address);

	for (uint32_t i = 0; i < SGL_KTABLE_LONGS; i++) {
		uint32_t value = vdp2_fields_coeff_perspective(i, SGL_KTABLE_MIDDLE);

		value = _sgl_ktable_floor(value, i);
		block[used++] = value;
		if (used == SGL_KTABLE_BLOCK) {
			vdp2_scrn_coeff_table_write((vdp2_vram_t)at, block, used);
			at += used * SGL_LONG_BYTES;
			used = 0;
		}
	}
	if (used != 0) {
		vdp2_scrn_coeff_table_write((vdp2_vram_t)at, block, used);
	}
}

/* slScrAutoDisp (scroll.md, "Where the reads go" and "How it chooses the patterns", #522, #934; #531): Janus's
 * placement by bank (vdp2/access.h, vdp2_access.c, #616, #1040), given each screen's settings from the registers and
 * the banks its last map, page and bit map calls gave, with SGL's choices as its options (p. 33's free character
 * reads for NBG0 and NBG1 after a pattern name read in T0, and a split bank's free timings filled as SGL fills them,
 * VDP2_ACCESS_FILL_NO_ACCESS, a choice by Sebas's ruling of 09-12-2026) and SGL's errors as the exceptions below.
 * BGON's display enables take the argument's.
 *
 * It returns FFFFFFFFH when the screens have no pattern, and writes nothing then; 0 otherwise. As the header's bool
 * that is true and false, which is what this returns (R0 1 where SGL's has FFFFFFFF: a program sees bool's value).
 *
 * //? HRESO 4 to 7 (exclusive monitor) isn't measured: Janus gives them four timings, as the manual's Figure 3.3
 * does, and scroll.md's four timings for HRESO 2 and 3 were measured on 0 to 3 alone. //? How long SGL's search takes
 * isn't modelled: its failures took 24,200 master cycles to over 29 million, and some didn't return within 120
 * frames (scroll.md); Janus's search goes back only to a read that matters, and stops at once when a bank has more
 * reads than timings. */
#define SGL_AUTO_ARG_SCREENS	0x00FF	/* BGON's low byte, which SGL writes whole */
#define SGL_AUTO_T0_FREE_NBGS	2	/* NBG0 and NBG1, the screens p. 33's sentence names */

/* SGL exception, reads the VDP2 doesn't make: a screen's reads go in the register of its data's bank also when that
 * VRAM isn't split, when the VDP2 reads it whole through its first half's register and ignores the second's
 * (ST-058-R2 3.2, p. 33), so a screen with its data in the second half gets none of the reads chosen for it (a copy
 * without it misses 4491). */
static inline void
_sgl_auto_unsplit(vdp2_access_data_t *read, const vdp2_access_data_t *data)
{
	*read = *data;
}

/* SGL exception, reads no screen needs: a timing a read leaves keeps the read's code, so a pattern holds the codes
 * of reads that were tried there and moved on (NBG2 and NBG3 at 256 colors give CYCA0U 6373, where the 3s in T5 and
 * T7 are NBG3's pattern name read tried there; a copy without it misses 854). Janus's search gives each timing's
 * last code as its tried pattern. //? It looks for them in VDP2_ACCESS_TRIED_STEPS steps, past every call of SGL's
 * that was measured to return 0; past them the pattern has only the reads the screens need. */
static inline void
_sgl_auto_tried(vdp2_access_pattern_t *pattern, const vdp2_access_pattern_t *tried)
{
	*pattern = *tried;
}

bool
slScrAutoDisp(uint32_t screens)
{
	vdp2_access_setup_t setup;
	vdp2_access_data_t data;
	vdp2_access_data_t read[VDP2_ACCESS_NBG_COUNT];
	vdp2_access_pattern_t pattern;
	vdp2_access_pattern_t tried;
	uint8_t t0_free[VDP2_ACCESS_TIMINGS];
	const uint8_t *after[VDP2_ACCESS_NBG_COUNT];

	vdp2_access_setup_get(screens, &setup);
	vdp2_access_after_t0_free_get(setup.timings, t0_free);
	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		const vdp2_access_screen_t * const screen = &setup.screen[nbg];

		data.pnd = (uint8_t)(1U << _sgl_banks[nbg].map);
		data.cpd = (uint8_t)(screen->bitmap ?
		    vdp2_access_bitmap_halves(_sgl_banks[nbg].map, screen->chcn, screen->size) :
		    (1U << _sgl_banks[nbg].cells));
		read[nbg].pnd = (uint8_t)vdp2_access_halves_read(data.pnd, setup.split);
		read[nbg].cpd = (uint8_t)vdp2_access_halves_read(data.cpd, setup.split);
		_sgl_auto_unsplit(&read[nbg], &data);
		after[nbg] = (nbg < SGL_AUTO_T0_FREE_NBGS) ? t0_free : NULL;
	}
	if (!vdp2_access_halves_place(setup.screen, read, VDP2_ACCESS_NBG_COUNT, setup.timings, after, &pattern,
	    &tried)) {
		return true;
	}
	_sgl_auto_tried(&pattern, &tried);
	vdp2_access_halves_fill(&pattern, setup.split, VDP2_ACCESS_FILL_NO_ACCESS);
	vdp2_access_cycp_write(&pattern);

	vdp2_regs_field_set(BGON, VDP2_FIELDS_BGON_ON, 0, screens);
	/* SGL exception, past the field: BGON's low byte is the argument's whole, so its bits 7 and 6 reach BGON's,
	 * which are no screen's (a copy without it misses 408). */
	_sgl_past_field(BGON, VDP2_FIELDS_BGON_ON, SGL_AUTO_ARG_SCREENS, screens & SGL_AUTO_ARG_SCREENS);

	return false;
}
