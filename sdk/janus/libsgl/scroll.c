/**
 *    Name:         scroll.c
 *    Description:  SGL's scroll module (#18): the scroll screens' registers, from spec/sgl/scroll.md
 *    Version:      0.2.0
 *    Created:      28-11-2026
 *    Modified:     30-11-2026 (0.2.0: the 14 functions of #270 and 22 more; the rules of six others rewritten)
 *    Author:       Sebastian Toyos
 *
 *    Every function changes SGL's copy of VDP2's registers (sgl_internal.h), which the frame writes to VDP2
 *    after V-blank-in, never during the call. Each rule gives every record of its section, which
 *    sdk/tests/sgl_registers.py checks register by register: the 14 functions of #270 have their rule stated in
 *    scroll.md, and the others' come from round 1 and round 2.
 *
 *    Round 2 makes its calls in one program, so a line keeps what the lines before it left (as scroll.md says
 *    of #270's). Read that way its sweeps are one simple rule: a field goes to 0 and the argument, shifted to
 *    it, is ORed in whole, in its byte or its word. A bit outside the field reaches the register and stays until
 *    something else clears it. 0.1.0 read six of the sweeps as if each line started from the base state
 *    (slPlaneRA as its highest argument bit, for one), which gave the same states in the sweep's order; #270's
 *    runs call slPlaneRA(3) and give PLSZ 0300, where that rule gave 0200.
 *
 *    "When" differs in two sections: slPlaneNbg0's says its 8 variants that change VDP2 wrote it during the call.
 *    #270's runs have the same call in slMapNbg0's lines, with no write to VDP2 during any of them, and that
 *    is what this module does (#380).
 *
 *    //? Not here, with the record each one waits for in sdk/tests/sgl_registers.py (LEFT, #380): slCurRpara,
 *    slKtableRA, slKtableRB, slMakeKtable, slMapNbg2, slRparaInitSet, slScrAutoDisp, slScrMatConv, slScrMatSet.
 */

#include <stdint.h>

#include "sgl_internal.h"

#define SGL_BYTE_BITS	8
#define SGL_BYTE_MASK	0x00FF
#define SGL_FIXED_BITS	16	/* a FIXED's fraction */

/* A field of a register of the copy goes to 0 and the value is ORed in, with any bit it has outside the field. */
static void
_sgl_field_or(uint32_t offset, uint16_t field, uint32_t value)
{
	uint16_t * const reg = _sgl_vdp2_reg(offset);

	*reg = (uint16_t)((*reg & ~field) | value);
}

/* One byte of the copy, by its byte offset: its bits outside keep go to 0 and the value's low byte is ORed in.
 * slPriority, slColRate, slBMPalette and slZoomMode take the byte's number as an argument, and round 2 finds
 * the byte at any offset, before the registers the function is for and after them too.
 * //? Past the copy's end a number names memory that isn't VDP2's registers (round 2 shows no register change
 * there), and what SGL writes it on isn't in spec/ (#380): here nothing is written. */
static void
_sgl_byte_or(int32_t offset, uint16_t keep, uint16_t value)
{
	if ((offset < 0) || (offset >= (int32_t)(SGL_VDP2_REG_COUNT * sizeof(uint16_t)))) {
		return;
	}

	/* An even offset is the word's high byte: the registers are big-endian. */
	const uint32_t shift = ((offset & 1) == 0) ? SGL_BYTE_BITS : 0;

	_sgl_field_or((uint32_t)offset & ~1UL, (uint16_t)((~keep & SGL_BYTE_MASK) << shift),
	    (uint32_t)(value & SGL_BYTE_MASK) << shift);
}

/* -- The character and plane sizes -- */

/* CHCTLA holds NBG0's fields in its low byte and NBG1's in its high one; CHCTLB NBG2's in bits 3 to 0, NBG3's in
 * bits 7 to 4 and RBG0's in its high byte (ST-058-R2, CHCTLA and CHCTLB). */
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

/* The two arguments ORed into NBG0's byte of CHCTLA: round 2's bits 0 and 2 to 7 of the first and 1 to 7 of the
 * second each move the same bit, and (1, 2) gives 1003. */
void
slCharNbg0(uint16_t type, uint16_t size)
{
	_sgl_field_or(CHCTLA, SGL_CHAR_NBG0, (type | size) & SGL_CHAR_NBG0);
}

/* As slCharNbg0, in the high byte: round 2's (2, 2) gives 0210 and bits 8 to 15 change nothing. */
void
slCharNbg1(uint16_t type, uint16_t size)
{
	_sgl_field_or(CHCTLA, SGL_CHAR_NBG1, ((uint32_t)(type | size) << SGL_CHAR_NBG1_SHIFT) & SGL_CHAR_NBG1);
}

/* NBG2's field, and what the type has past it, in the low byte: 0100H, 0200H and 0400H leave bits 5, 6 and 7
 * set through the calls that follow, NBG3's field. */
void
slCharNbg2(uint16_t type, uint16_t size)
{
	_sgl_field_or(CHCTLB, SGL_CHAR_NBG2, ((type >> SGL_CHAR_NBG2_TYPE_SHIFT) | size) & SGL_BYTE_MASK);
}

/* NBG3's field, and what the type has below it, in the low byte: 0001H, 0002H and 0004H leave bits 1, 2 and 3
 * set through the calls that follow, NBG2's field. */
void
slCharNbg3(uint16_t type, uint16_t size)
{
	_sgl_field_or(CHCTLB, SGL_CHAR_NBG3, (((uint32_t)type << SGL_CHAR_NBG3_TYPE_SHIFT) |
	    ((uint32_t)size << SGL_CHAR_NBG3_SIZE_SHIFT)) & SGL_BYTE_MASK);
}

/* As slCharNbg1, in CHCTLB: (1, 1) gives 0100. */
void
slCharRbg0(uint16_t type, uint16_t size)
{
	_sgl_field_or(CHCTLB, SGL_CHAR_RBG0, ((uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT) & SGL_CHAR_RBG0);
}

/* PLSZ's fields, two bits each (ST-058-R2, PLSZ): the plane size of NBG0 to NBG3 from bit 0 and of rotation
 * parameters A and B from bits 8 and 12, and the screen-over of A and B from bits 10 and 14. */
#define SGL_PLSZ_FIELD		0x0003
#define SGL_PLSZ_NBG0_SHIFT	0
#define SGL_PLSZ_NBG1_SHIFT	2
#define SGL_PLSZ_NBG2_SHIFT	4
#define SGL_PLSZ_NBG3_SHIFT	6
#define SGL_PLSZ_RA_SHIFT	8
#define SGL_PLSZ_RA_OVER_SHIFT	10
#define SGL_PLSZ_RB_SHIFT	12
#define SGL_PLSZ_RB_OVER_SHIFT	14

/* A two-bit field of PLSZ goes to 0 and the argument is ORed into the field's byte from its first bit: round 2's
 * argument bits past the field reach the next fields of the byte and stay, and none reaches the other byte. */
static void
_sgl_plsz_or(uint32_t shift, uint16_t value)
{
	const uint32_t byte = (shift < SGL_BYTE_BITS) ? SGL_BYTE_MASK : (SGL_BYTE_MASK << SGL_BYTE_BITS);

	_sgl_field_or(PLSZ, (uint16_t)(SGL_PLSZ_FIELD << shift), ((uint32_t)value << shift) & byte);
}

void
slPlaneNbg0(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_NBG0_SHIFT, size);
}

void
slPlaneNbg1(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_NBG1_SHIFT, size);
}

void
slPlaneNbg2(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_NBG2_SHIFT, size);
}

void
slPlaneNbg3(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_NBG3_SHIFT, size);
}

void
slPlaneRA(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_RA_SHIFT, size);
}

void
slPlaneRB(uint16_t size)
{
	_sgl_plsz_or(SGL_PLSZ_RB_SHIFT, size);
}

void
slOverRA(uint16_t mode)
{
	_sgl_plsz_or(SGL_PLSZ_RA_OVER_SHIFT, mode);
}

void
slOverRB(uint16_t mode)
{
	_sgl_plsz_or(SGL_PLSZ_RB_OVER_SHIFT, mode);
}

/* Each argument bit is the register's, round 2. */
void
slOverPatRA(uint16_t pattern)
{
	*_sgl_vdp2_reg(OVPNRA) = pattern;
}

void
slOverPatRB(uint16_t pattern)
{
	*_sgl_vdp2_reg(OVPNRB) = pattern;
}

/* -- Maps, pages and bit maps (#270: the rules are scroll.md's) -- */

/* A page's size in bytes, as a shift: 2000H with one-word pattern names and 1 by 1 cells, twice that with two
 * words, and a quarter with 2 by 2 cells. The registers are read when the call is made, as slChar and slPage
 * left them, and the plane size changes nothing. */
#define SGL_PAGE_SHIFT		13
#define SGL_PAGE_2WORD_SHIFT	1
#define SGL_PAGE_2X2_SHIFT	2
#define SGL_PNC_1WORD		0x8000	/* PNCNx and PNCR's bit 15 (ST-058-R2) */
/* The character size bits of CHCTLA and CHCTLB (ST-058-R2) */
#define SGL_NBG0_2X2		0x0001
#define SGL_NBG1_2X2		0x0100
#define SGL_NBG2_2X2		0x0001
#define SGL_NBG3_2X2		0x0010
#define SGL_RBG0_2X2		0x0100

#define SGL_PLANE_MASK		0x3F	/* a plane's number in MPxxxx, 6 bits (ST-058-R2) */
#define SGL_PLANE_BITS		6
#define SGL_PLANE_PAIR_SHIFT	8	/* the second plane of each pair is in the high byte */

/* The map offsets, four bits apart with three used: NBG0, NBG1 and NBG3's in MPOFN, rotation parameter A and
 * B's in MPOFR (ST-058-R2). A map call clears the fourth. */
#define SGL_MAP_OFFSET_FIELD	0x000F
#define SGL_MAP_OFFSET_MASK	0x0007
#define SGL_MPOFN_NBG0_SHIFT	0
#define SGL_MPOFN_NBG1_SHIFT	4
#define SGL_MPOFN_NBG3_SHIFT	12
#define SGL_MPOFR_RA_SHIFT	0
#define SGL_MPOFR_RB_SHIFT	4
#define SGL_ROTATION_PLANES	16

/* RAMCTL's use of the four VRAM banks, two bits each from A0's (ST-058-R2, RAMCTL): pattern names and character
 * patterns of RBG0. The bank of an address is its bits 18 and 17. */
#define SGL_BANK_COUNT		4
#define SGL_BANK_FIELD_BITS	2
#define SGL_BANK_FIELD		0x0003
#define SGL_BANK_PATTERN_NAME	2
#define SGL_BANK_CHARACTER	3
#define SGL_BANK_ADDRESS_SHIFT	17

static uint32_t
_sgl_page_shift(uint32_t pnc, uint32_t chctl, uint16_t size_bit)
{
	uint32_t shift = SGL_PAGE_SHIFT;

	if ((*_sgl_vdp2_reg(pnc) & SGL_PNC_1WORD) == 0) {
		shift += SGL_PAGE_2WORD_SHIFT;
	}
	if ((*_sgl_vdp2_reg(chctl) & size_bit) != 0) {
		shift -= SGL_PAGE_2X2_SHIFT;
	}

	return shift;
}

static uint32_t
_sgl_address(const void *address)
{
	return (uint32_t)(uintptr_t)address;
}

static void
_sgl_map_offset(uint32_t reg, uint32_t shift, uint32_t value)
{
	_sgl_field_or(reg, (uint16_t)(SGL_MAP_OFFSET_FIELD << shift), (value & SGL_MAP_OFFSET_MASK) << shift);
}

/* Each bank field that holds the use goes to 0, and then the bank's gets it, whatever it held. */
static void
_sgl_bank_use(uint32_t bank, uint32_t use)
{
	uint16_t * const ramctl = _sgl_vdp2_reg(RAMCTL);

	for (uint32_t k = 0; k < SGL_BANK_COUNT; k++) {
		const uint32_t shift = k * SGL_BANK_FIELD_BITS;

		if (((*ramctl >> shift) & SGL_BANK_FIELD) == use) {
			*ramctl &= (uint16_t)~(SGL_BANK_FIELD << shift);
		}
	}

	const uint32_t shift = (bank & (SGL_BANK_COUNT - 1)) * SGL_BANK_FIELD_BITS;

	*ramctl = (uint16_t)((*ramctl & ~(SGL_BANK_FIELD << shift)) | (use << shift));
}

/* The four planes of a normal screen, and the map offset, which is the first plane's alone. The whole address
 * is divided, not its place in VRAM: 25E00000H has offset 4 with pages of 2000H. */
static void
_sgl_map_nbg(uint32_t mpab, uint32_t offset_shift, uint32_t page_shift, const void *a, const void *b, const void *c,
    const void *d)
{
	const uint32_t page = _sgl_address(a) >> page_shift;

	*_sgl_vdp2_reg(mpab) = (uint16_t)((((_sgl_address(b) >> page_shift) & SGL_PLANE_MASK) << SGL_PLANE_PAIR_SHIFT) |
	    (page & SGL_PLANE_MASK));
	*_sgl_vdp2_reg(mpab + sizeof(uint16_t)) = (uint16_t)(
	    (((_sgl_address(d) >> page_shift) & SGL_PLANE_MASK) << SGL_PLANE_PAIR_SHIFT) |
	    ((_sgl_address(c) >> page_shift) & SGL_PLANE_MASK));
	_sgl_map_offset(MPOFN, offset_shift, page >> SGL_PLANE_BITS);
}

void
slMapNbg0(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(MPABN0, SGL_MPOFN_NBG0_SHIFT, _sgl_page_shift(PNCN0, CHCTLA, SGL_NBG0_2X2), a, b, c, d);
}

void
slMapNbg1(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(MPABN1, SGL_MPOFN_NBG1_SHIFT, _sgl_page_shift(PNCN1, CHCTLA, SGL_NBG1_2X2), a, b, c, d);
}

void
slMapNbg3(void *a, void *b, void *c, void *d)
{
	_sgl_map_nbg(MPABN3, SGL_MPOFN_NBG3_SHIFT, _sgl_page_shift(PNCN3, CHCTLB, SGL_NBG3_2X2), a, b, c, d);
}

/* All 16 planes of a rotation parameter at one address, and its pattern name bank. */
static void
_sgl_map_rotation_1(uint32_t mpab, uint32_t offset_shift, const void *map)
{
	const uint32_t page = _sgl_address(map) >> _sgl_page_shift(PNCR, CHCTLB, SGL_RBG0_2X2);
	const uint32_t plane = page & SGL_PLANE_MASK;

	for (uint32_t k = 0; k < SGL_ROTATION_PLANES; k += 2) {
		*_sgl_vdp2_reg(mpab + k) = (uint16_t)((plane << SGL_PLANE_PAIR_SHIFT) | plane);
	}
	_sgl_map_offset(MPOFR, offset_shift, page >> SGL_PLANE_BITS);
	_sgl_bank_use(_sgl_address(map) >> SGL_BANK_ADDRESS_SHIFT, SGL_BANK_PATTERN_NAME);
}

void
sl1MapRA(void *map)
{
	_sgl_map_rotation_1(MPABRA, SGL_MPOFR_RA_SHIFT, map);
}

void
sl1MapRB(void *map)
{
	_sgl_map_rotation_1(MPABRB, SGL_MPOFR_RB_SHIFT, map);
}

/* sl16MapRA and sl16MapRB's bytes count units of 800H bytes, so a bank has 64 of them. */
#define SGL_LAYOUT_UNIT_SHIFT	11
#define SGL_LAYOUT_BANK_SHIFT	(SGL_BANK_ADDRESS_SHIFT - SGL_LAYOUT_UNIT_SHIFT)

/* The 16 planes of a rotation parameter from 16 bytes, not limited to 6 bits. first is the first byte as the
 * map offset takes it: 0 to 255 for sl16MapRA and -128 to 127 for sl16MapRB, where a division rounds down. */
static void
_sgl_map_rotation_16(uint32_t mpab, uint32_t offset_shift, const uint8_t *layout, int32_t first)
{
	const uint32_t shift = _sgl_page_shift(PNCR, CHCTLB, SGL_RBG0_2X2) - SGL_LAYOUT_UNIT_SHIFT;

	for (uint32_t k = 0; k < SGL_ROTATION_PLANES; k += 2) {
		*_sgl_vdp2_reg(mpab + k) = (uint16_t)(((uint32_t)(layout[k + 1] >> shift) << SGL_PLANE_PAIR_SHIFT) |
		    (uint32_t)(layout[k] >> shift));
	}
	_sgl_map_offset(MPOFR, offset_shift, (uint32_t)(first >> (shift + SGL_PLANE_BITS)));
	_sgl_bank_use((uint32_t)layout[0] >> SGL_LAYOUT_BANK_SHIFT, SGL_BANK_PATTERN_NAME);
}

void
sl16MapRA(uint8_t *layout)
{
	_sgl_map_rotation_16(MPABRA, SGL_MPOFR_RA_SHIFT, layout, layout[0]);
}

void
sl16MapRB(uint8_t *layout)
{
	_sgl_map_rotation_16(MPABRB, SGL_MPOFR_RB_SHIFT, layout, (int8_t)layout[0]);
}

/* slPage's bits of PNCNx and PNCR, 7 to 5 for the palette and 4 to 0 for the character (ST-058-R2, the pattern
 * name supplement). Which address bits they are doesn't depend on the character number's size, as it does for
 * the VDP2 (liblayer2d's pattern_name.h has that rule): scroll.md's is SGL's, so it is the one here. */
#define SGL_PAGE_PALETTE_MASK		0x00E0
#define SGL_PAGE_PALETTE_SHIFT		4	/* bits 11 to 9 of the color address, a color of 2 bytes */
#define SGL_PAGE_PALETTE_4BYTE_SHIFT	5	/* bits 12 to 10, a color of 4 */
#define SGL_PAGE_CHAR_SHIFT		15	/* 1 by 1: bits 19 to 15 of the cell address */
#define SGL_PAGE_CHAR_MASK		0x001F
#define SGL_PAGE_CHAR_2X2_MASK		0x001C	/* 2 by 2: bits 19 to 17 in 4 to 2 */
#define SGL_PAGE_CHAR_2X2_LOW_SHIFT	5	/* and bits 6 and 5 in 1 and 0 */
#define SGL_PAGE_CHAR_2X2_LOW_MASK	0x0003
#define SGL_RAMCTL_CRMD1		0x2000	/* color RAM mode 2 or 3, 4 bytes a color (ST-058-R2, RAMCTL) */

static void
_sgl_page(uint32_t pnc, uint32_t chctl, uint16_t size_bit, const void *cells, const void *colors, uint16_t data)
{
	const uint32_t cell = _sgl_address(cells);
	const uint32_t palette_shift = ((*_sgl_vdp2_reg(RAMCTL) & SGL_RAMCTL_CRMD1) != 0) ?
	    SGL_PAGE_PALETTE_4BYTE_SHIFT : SGL_PAGE_PALETTE_SHIFT;
	const uint32_t palette = (_sgl_address(colors) >> palette_shift) & SGL_PAGE_PALETTE_MASK;
	uint32_t character = cell >> SGL_PAGE_CHAR_SHIFT;

	if ((*_sgl_vdp2_reg(chctl) & size_bit) == 0) {
		character &= SGL_PAGE_CHAR_MASK;
	} else {
		character = (character & SGL_PAGE_CHAR_2X2_MASK) |
		    ((cell >> SGL_PAGE_CHAR_2X2_LOW_SHIFT) & SGL_PAGE_CHAR_2X2_LOW_MASK);
	}

	*_sgl_vdp2_reg(pnc) = (uint16_t)(data | palette | character);
}

void
slPageNbg0(void *cells, void *colors, uint16_t data)
{
	_sgl_page(PNCN0, CHCTLA, SGL_NBG0_2X2, cells, colors, data);
}

void
slPageNbg1(void *cells, void *colors, uint16_t data)
{
	_sgl_page(PNCN1, CHCTLA, SGL_NBG1_2X2, cells, colors, data);
}

void
slPageNbg2(void *cells, void *colors, uint16_t data)
{
	_sgl_page(PNCN2, CHCTLB, SGL_NBG2_2X2, cells, colors, data);
}

/* //? The other four functions' rule: it gives each of this one's records (round 1, round 2 and the calls in
 * slMapNbg3's run), but its two addresses and the cell size haven't been swept (#380). */
void
slPageNbg3(void *cells, void *colors, uint16_t data)
{
	_sgl_page(PNCN3, CHCTLB, SGL_NBG3_2X2, cells, colors, data);
}

void
slPageRbg0(void *cells, void *colors, uint16_t data)
{
	_sgl_page(PNCR, CHCTLB, SGL_RBG0_2X2, cells, colors, data);
	_sgl_bank_use(_sgl_address(cells) >> SGL_BANK_ADDRESS_SHIFT, SGL_BANK_CHARACTER);
}

/* The bits slBitMap clears before its two arguments are ORed in whole (scroll.md): 6 to 1 of NBG0's CHCTLA,
 * 13 to 9 for NBG1's, 14 to 9 of RBG0's CHCTLB. The map offset is the address's bits 20 to 17, all four
 * bits of the field; RBG0's MPOFR gets the address from bit 17 on, whole. */
#define SGL_BITMAP_NBG0		0x007E
#define SGL_BITMAP_NBG1		0x3E00
#define SGL_BITMAP_RBG0		0x7E00
#define SGL_BITMAP_OFFSET_SHIFT	17

static void
_sgl_bitmap_nbg(uint16_t field, uint32_t char_shift, uint32_t offset_shift, uint32_t mode, const void *bitmap)
{
	_sgl_field_or(CHCTLA, field, mode << char_shift);
	_sgl_field_or(MPOFN, (uint16_t)(SGL_MAP_OFFSET_FIELD << offset_shift),
	    ((_sgl_address(bitmap) >> SGL_BITMAP_OFFSET_SHIFT) & SGL_MAP_OFFSET_FIELD) << offset_shift);
}

void
slBitMapNbg0(uint16_t type, uint16_t size, void *bitmap)
{
	_sgl_bitmap_nbg(SGL_BITMAP_NBG0, 0, SGL_MPOFN_NBG0_SHIFT, type | size, bitmap);
}

void
slBitMapNbg1(uint16_t type, uint16_t size, void *bitmap)
{
	_sgl_bitmap_nbg(SGL_BITMAP_NBG1, SGL_CHAR_NBG1_SHIFT, SGL_MPOFN_NBG1_SHIFT, type | size, bitmap);
}

void
slBitMapRbg0(uint16_t type, uint16_t size, void *bitmap)
{
	_sgl_field_or(CHCTLB, SGL_BITMAP_RBG0, (uint32_t)(type | size) << SGL_CHAR_RBG0_SHIFT);
	*_sgl_vdp2_reg(MPOFR) = (uint16_t)(_sgl_address(bitmap) >> SGL_BITMAP_OFFSET_SHIFT);
}

/* The byte slBMPalette writes keeps bits 5 and 4, the priority and color calculation bits of BMPNA's bytes
 * (ST-058-R2, BMPNA): round 2, 001FH and then 0 left 10H, and 0020H and then 0040H left 30H and 70H. */
#define SGL_BMP_KEEP	0x0030

/* //? Which screen a number is for isn't what the records read as: 0 is BMPNA's high byte, NBG1's, and 1 its
 * low one, NBG0's. */
void
slBMPalette(uint16_t number, uint16_t palette)
{
	_sgl_byte_or((int32_t)BMPNA + number, SGL_BMP_KEEP, palette);
}

/* -- The scroll position and scale -- */

/* //? The fraction goes whole to SCXDNx and SCYDNx, as slScrScaleNbg0's does to ZMXDN0 (AAAA). The records have
 * fractions of 0, .5 and .75 only, so whether the low byte, which the VDP2 ignores, is written isn't in
 * spec/ (#380). */
static void
_sgl_fixed_write(uint32_t offset, FIXED value)
{
	*_sgl_vdp2_reg(offset) = (uint16_t)((uint32_t)value >> SGL_FIXED_BITS);
	*_sgl_vdp2_reg(offset + sizeof(uint16_t)) = (uint16_t)value;
}

void
slScrPosNbg0(FIXED x, FIXED y)
{
	_sgl_fixed_write(SCXIN0, x);
	_sgl_fixed_write(SCYIN0, y);
}

void
slScrPosNbg1(FIXED x, FIXED y)
{
	_sgl_fixed_write(SCXIN1, x);
	_sgl_fixed_write(SCYIN1, y);
}

/* NBG2 and NBG3 have whole dots alone: 12.5 gives 000C and -100.25 FF9B, rounded down. */
void
slScrPosNbg2(FIXED x, FIXED y)
{
	*_sgl_vdp2_reg(SCXN2) = (uint16_t)((uint32_t)x >> SGL_FIXED_BITS);
	*_sgl_vdp2_reg(SCYN2) = (uint16_t)((uint32_t)y >> SGL_FIXED_BITS);
}

void
slScrPosNbg3(FIXED x, FIXED y)
{
	*_sgl_vdp2_reg(SCXN3) = (uint16_t)((uint32_t)x >> SGL_FIXED_BITS);
	*_sgl_vdp2_reg(SCYN3) = (uint16_t)((uint32_t)y >> SGL_FIXED_BITS);
}

#define SGL_ONE_OVER_FIXED	((int64_t)1 << (2 * SGL_FIXED_BITS))

/* The step for each dot is 1 / scale, cut toward zero: 1.5 gives 0000.AAAA and -100.25 FFFF.FD73. A scale of 0
 * gives 7FFF.FFFF. //? A scale so near 0 that 1 / scale doesn't fit isn't measured (#380): the nearest value
 * that fits, as for 0. */
static FIXED
_sgl_scale_step(FIXED scale)
{
	if (scale == 0) {
		return INT32_MAX;
	}

	const int64_t step = SGL_ONE_OVER_FIXED / scale;

	if (step > INT32_MAX) {
		return INT32_MAX;
	}

	return (step < INT32_MIN) ? INT32_MIN : (FIXED)step;
}

void
slScrScaleNbg0(FIXED x, FIXED y)
{
	_sgl_fixed_write(ZMXIN0, _sgl_scale_step(x));
	_sgl_fixed_write(ZMYIN0, _sgl_scale_step(y));
}

void
slScrScaleNbg1(FIXED x, FIXED y)
{
	_sgl_fixed_write(ZMXIN1, _sgl_scale_step(x));
	_sgl_fixed_write(ZMYIN1, _sgl_scale_step(y));
}

/* Byte number of ZMCTL: 0 its high byte, 1 its low one (round 2; the byte is replaced whole). */
void
slZoomMode(uint16_t number, uint16_t mode)
{
	_sgl_byte_or((int32_t)ZMCTL + number, 0, mode);
}

/* -- Priority, color calculation and color offset -- */

/* Byte number of PRINA and PRINB, and before and after them: -1 is PRISD's low byte (round 2). */
void
slPriority(int16_t number, uint16_t priority)
{
	_sgl_byte_or((int32_t)PRINA + number, 0, priority);
}

/* Byte number of CCRNA and CCRNB, and before and after them: -1 is CCRSD's low byte (round 2). */
void
slColRate(int16_t number, uint16_t rate)
{
	_sgl_byte_or((int32_t)CCRNA + number, 0, rate);
}

#define SGL_BGON_TRANSPARENT		0xFF00	/* BGON's high byte, the transparent display bits (ST-058-R2) */
#define SGL_BGON_TRANSPARENT_SHIFT	8

void
slScrTransparent(uint16_t screens)
{
	_sgl_field_or(BGON, SGL_BGON_TRANSPARENT,
	    ((uint32_t)screens << SGL_BGON_TRANSPARENT_SHIFT) & SGL_BGON_TRANSPARENT);
}

#define SGL_SPCTL_CC_NUMBER		0x0700	/* SPCTL's color calculation number, bits 10 to 8 (ST-058-R2) */
#define SGL_SPCTL_CC_CONDITION		0x3000	/* and its condition, bits 13 and 12 */
#define SGL_SPCTL_CONDITION_SHIFT	4	/* the condition's place in the high byte */

static uint16_t
_sgl_swap_bytes(uint16_t value)
{
	return (uint16_t)((value << SGL_BYTE_BITS) | (value >> SGL_BYTE_BITS));
}

/* The argument with its two bytes swapped, ORed into SPCTL: its low byte reaches the high one, where the number
 * is, and its high byte the low one, the sprite type and window bits (round 2: 0400H to bit 2, 8000H to bit 7). */
void
slSpriteCCalcNum(uint16_t number)
{
	_sgl_field_or(SPCTL, SGL_SPCTL_CC_NUMBER, _sgl_swap_bytes(number));
}

/* As slSpriteCCalcNum, four bits to the left first: 0008H to bit 15, 0040H to bit 2 and 0800H to bit 7, and bits
 * 12 to 15 nowhere (round 2). */
void
slSpriteCCalcCond(uint16_t condition)
{
	_sgl_field_or(SPCTL, SGL_SPCTL_CC_CONDITION,
	    _sgl_swap_bytes((uint16_t)((uint32_t)condition << SGL_SPCTL_CONDITION_SHIFT)));
}

#define SGL_CCCTL_REPLACED	0x0FFF	/* round 2: 1000H, 2000H and 4000H stay through the calls that follow */
#define SGL_CCCTL_ENABLES	0x00FF	/* CCCTL's low byte, the screens' enable bits (ST-058-R2, CCCTL) */

void
slColorCalc(uint16_t mode)
{
	_sgl_field_or(CCCTL, SGL_CCCTL_REPLACED, mode);
}

/* //? The high byte is 0 in all of its records, so whether it stays or goes to 0 isn't in spec/ (#380). */
void
slColorCalcOn(uint16_t screens)
{
	_sgl_field_or(CCCTL, SGL_CCCTL_ENABLES, screens & SGL_CCCTL_ENABLES);
}

#define SGL_RAMCTL_COLOR_MODE		0x3000	/* RAMCTL's color RAM mode, bits 13 and 12 (ST-058-R2) */
#define SGL_RAMCTL_COLOR_MODE_SHIFT	12

/* The argument's bits 2 and 3 reach RAMCTL's 14 and 15, and stay (round 2: 4 and then 8 give 4327 and C327). */
void
slColRAMMode(uint16_t mode)
{
	_sgl_field_or(RAMCTL, SGL_RAMCTL_COLOR_MODE,
	    (uint32_t)(uint16_t)((uint32_t)mode << SGL_RAMCTL_COLOR_MODE_SHIFT));
}

void
slColOffsetA(int16_t red, int16_t green, int16_t blue)
{
	*_sgl_vdp2_reg(COAR) = (uint16_t)red;
	*_sgl_vdp2_reg(COAG) = (uint16_t)green;
	*_sgl_vdp2_reg(COAB) = (uint16_t)blue;
}

void
slColOffsetB(int16_t red, int16_t green, int16_t blue)
{
	*_sgl_vdp2_reg(COBR) = (uint16_t)red;
	*_sgl_vdp2_reg(COBG) = (uint16_t)green;
	*_sgl_vdp2_reg(COBB) = (uint16_t)blue;
}

void
slColOffsetOn(uint16_t screens)
{
	*_sgl_vdp2_reg(CLOFEN) = screens;
}

/* ORed into CLOFEN (round 2: 1, 0, 2 and 4 give 0001, 0001, 0003 and 0007). //? CLOFSL, the choice of offset,
 * is 0 in all of its records, so whether the screens' bits go to 0 there isn't in spec/ (#380). */
void
slColOffsetAUse(uint16_t screens)
{
	*_sgl_vdp2_reg(CLOFEN) |= screens;
}

/* The argument in CLOFEN, and ORed into CLOFSL (round 2: 1, 0 and 2 give 0001, 0001 and 0003 there). */
void
slColOffsetBUse(uint16_t screens)
{
	*_sgl_vdp2_reg(CLOFEN) = screens;
	*_sgl_vdp2_reg(CLOFSL) |= screens;
}

/* -- Rotation and the back screen -- */

void
slRparaMode(uint16_t mode)
{
	*_sgl_vdp2_reg(RPMD) = mode;
}

/* The color at the address, and the address in words in BKTAU and BKTAL: 25E3FFFEH gives 12F1 and FFFF, which is
 * BKTAL's base value. Round 1 gives the color at two addresses. //? One address's registers are measured, so
 * whether the address is cut to the 18 bits the VDP2 reads, or BKTAU's bit 15 stays, isn't in spec/ (#380). */
void
slBack1ColSet(void *address, uint16_t color)
{
	const uint32_t words = _sgl_address(address) / sizeof(uint16_t);

	_sgl_bus_write16(_sgl_address(address), color);
	*_sgl_vdp2_reg(BKTAU) = (uint16_t)(words >> SGL_FIXED_BITS);
	*_sgl_vdp2_reg(BKTAL) = (uint16_t)words;
}
