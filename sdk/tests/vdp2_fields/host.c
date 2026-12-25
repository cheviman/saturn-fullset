/**
 *    Name:         host.c
 *    Description:  Janus's vdp2/fields.h (#542) on the PC, included on its own: every function it has, and the field
 *                  values beside them, against ST-058-R2's tables, each case naming its section, figure or table
 *                  and page. sdk/tests/vdp2_fields.py builds and runs it, and breaks each function in a copy of the
 *                  header to see this program name it.
 *    Version:      0.2.0
 *    Created:      10-12-2026
 *    Modified:     25-12-2026 (0.2.0: a coefficient from a scale, #947);
 *                  13-12-2026 (0.1.1: Figure 4.10 in figure_4_10.h, shared with vdp2_test, #671)
 *    Author:       Sebastian Toyos
 *
 *    What each case expects is written here from the manual (htmlsaturn's docs/ST-058-R2-060194.md, its pages as
 *    the copy's footers number them): the bit places, sizes and units are this file's own copies of the manual's
 *    tables, never fields.h's macros, so a wrong macro or a wrong rule in the header shows as a difference. Where the
 *    manual gives no number (a rounding the header chose, KTAOS and KAst together), the case says where its rule
 *    comes from instead: the header's stated arithmetic, worked out here with exact integers, or spec/.
 *
 *    It prints the first failures of each function, then one line per function, "<name>: N cases, M failed", and
 *    last "ok vdp2_fields: N cases" or "FAIL vdp2_fields: M of N cases"; it exits 0 only when nothing failed.
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <vdp2/fields.h>

#include "figure_4_10.h"

// The failures printed for each function, the rest counted.
#define PRINTED_PER_FUNCTION	6

enum function {
	F_VRAM_BANK,
	F_RDBS_GET,
	F_RDBS_SET,
	F_PAGE_SHIFT,
	F_PAGE_NUMBER,
	F_PLANE,
	F_MAP_OFFSET,
	F_VRAM_PLACE,
	F_MAP_UNIT_PLACE,
	F_PLANE_PAIR,
	F_BITMAP_MAP_OFFSET,
	F_CHARACTER_NUMBER,
	F_PALETTE_NUMBER,
	F_PNC_SUPPLEMENT,
	F_CHAR_CONTROL,
	F_CHAR_CONTROL_IN_B,
	F_CHAR_CONTROL_GET,
	F_BGON_TPON,
	F_CRMD_FOUR_BYTES,
	F_WORD_ADDRESS,
	F_COEFFICIENT_NUMBER,
	F_KTAOS,
	F_KAST,
	F_REDUCTION_STEP,
	F_RPT_PAIR,
	F_COEFF_PERSPECTIVE,
	F_COEFF_SCALE,
	F_COEFF_SCALE_WORD,
	F_FIELDS,
	F_COUNT
};

// The functions as fields.h names them; "fields" is the header's field macros, checked beside them.
static const char *const NAMES[F_COUNT] = {
	"vdp2_fields_vram_bank",
	"vdp2_fields_rdbs_get",
	"vdp2_fields_rdbs_set",
	"vdp2_fields_page_shift",
	"vdp2_fields_page_number",
	"vdp2_fields_plane",
	"vdp2_fields_map_offset",
	"vdp2_fields_vram_place",
	"vdp2_fields_map_unit_place",
	"vdp2_fields_plane_pair",
	"vdp2_fields_bitmap_map_offset",
	"vdp2_fields_character_number",
	"vdp2_fields_palette_number",
	"vdp2_fields_pnc_supplement",
	"vdp2_fields_char_control",
	"vdp2_fields_char_control_in_b",
	"vdp2_fields_char_control_get",
	"vdp2_fields_bgon_tpon",
	"vdp2_fields_crmd_four_bytes",
	"vdp2_fields_word_address",
	"vdp2_fields_coefficient_number",
	"vdp2_fields_ktaos",
	"vdp2_fields_kast",
	"vdp2_fields_reduction_step",
	"vdp2_fields_rpt_pair",
	"vdp2_fields_coeff_perspective",
	"vdp2_fields_coeff_scale",
	"vdp2_fields_coeff_scale_word",
	"fields"
};

static unsigned long _cases[F_COUNT];
static unsigned long _failed[F_COUNT];

/// One case: got must be want. The case's words are formatted only when it fails.
static void
expect(enum function f, unsigned long got, unsigned long want, const char *where, const char *format, ...)
{
	_cases[f]++;

	if (got == want) {
		return;
	}

	_failed[f]++;

	if (_failed[f] > PRINTED_PER_FUNCTION) {
		return;
	}

	char what[160];
	va_list args;

	va_start(args, format);
	vsnprintf(what, sizeof(what), format, args);
	va_end(args);

	printf("FAIL %s: %s (%s): got %lX, expected %lX\n", NAMES[f], what, where, got, want);
}

/* -- The manual's facts, as this file keeps them -- */

// ST-058-R2 3.1, Figure 3.1 (p. 26-27): 4 Mbit of VRAM, 000000H to 07FFFFH, in four banks of 20000H: A0, A1, B0, B1.
#define VRAM_SIZE		0x80000UL
#define BANK_SIZE		0x20000UL
#define BANKS			4

// Manual Notations, Address: the VDP2's VRAM is at 5E00000H; the SH-2 also reaches it 20000000H higher, the
// cache-through mirror Janus writes through. A rule of an address's place must give the same for both.
#define VRAM_ABSOLUTE		0x05E00000UL
#define VRAM_CACHE_THROUGH	0x25E00000UL

// RAMCTL (3.4, p. 45; 6.2, the rotation data bank select table, p. 149): each bank's RDBS field is two bits, A0 in
// bits 1-0, A1 in 3-2, B0 in 5-4, B1 in 7-6; 00B not used by RBG0, 01B the coefficient table, 10B pattern names, 11B
// character patterns (or a bit map).
static const unsigned RDBS_LOW_BIT[BANKS] = { 0, 2, 4, 6 };
#define RDBS_VALUES		4
// RAMCTL's color RAM mode, CRMD1 and CRMD0 in bits 13 and 12 (3.4, p. 45; the register list, p. 333).
#define CRMD_LOW_BIT		12

static const struct table_4_8 {
	bool two_words;
	bool two_by_two;
	unsigned pages;		// the plane's pages: 1 by 1, 2 by 1, 2 by 2
	unsigned high;		// the value's bits high to low...
	unsigned low;
	uint32_t unit;		// ...times this
} TABLE_4_8[] = {
	// 4.8, Table 4.8 (p. 83): a plane's address from the 9-bit value of its map register (bits 5-0) and the map
	// offset register (bits 8-6), by plane size, pattern name data size and character size.
	{ false, false, 1, 6, 0, 0x2000 },
	{ false, true, 1, 8, 0, 0x800 },
	{ true, false, 1, 5, 0, 0x4000 },
	{ true, true, 1, 7, 0, 0x1000 },
	{ false, false, 2, 6, 1, 0x4000 },
	{ false, true, 2, 8, 1, 0x1000 },
	{ true, false, 2, 5, 1, 0x8000 },
	{ true, true, 2, 7, 1, 0x2000 },
	{ false, false, 4, 6, 2, 0x8000 },
	{ false, true, 4, 8, 2, 0x2000 },
	{ true, false, 4, 5, 2, 0x10000 },
	{ true, true, 4, 7, 2, 0x4000 },
};
#define TABLE_4_8_ROWS		(sizeof(TABLE_4_8) / sizeof(TABLE_4_8[0]))

// A map register's planes (Normal Scroll Screen Map Register, p. 87; Rotation Scroll Surface Map Register, p. 89):
// the first plane's six bits in bits 5-0, the second's in bits 13-8. The map offset register (p. 85) holds bits 8-6
// of the value in three bits.
#define MAP_PLANE_BITS		6
#define MAP_SECOND_LOW_BIT	8
#define MAP_OFFSET_BITS		3

// 4.3 (p. 53): a cell's data is stored on a 20H boundary. Pattern Name Data (p. 69): a character number is 15 bits,
// a palette number 7.
#define CELL_BOUNDARY		0x20UL
#define CHARACTER_BITS		15
#define PALETTE_BITS		7

// Figure 4.18 (p. 111): a palette number stands above a 16-color dot's 4 bits, so a palette is 16 colors; Figure
// 3.10 (p. 45): a color is 2 bytes in color RAM modes 0 and 1 and 4 bytes in mode 2. Color RAM is at 100000H, 5F00000H
// absolute.
#define PALETTE_COLORS		16
#define COLOR_RAM_ABSOLUTE	0x25F00000UL
#define COLOR_RAM_SIZE		0x1000UL

// 4.9, Bit Map Pattern (p. 95): a bit map starts on a 20000H boundary, which the map offset register's 3 bits name.
#define BITMAP_BOUNDARY		0x20000UL

/* -- VRAM banks -- */

static void
check_vram_bank(void)
{
	static const char *const where = "3.1, Figure 3.1, p. 26-27";
	static const uint32_t bases[] = { 0, VRAM_ABSOLUTE, VRAM_CACHE_THROUGH };

	for (unsigned b = 0; b < BANKS; b++) {
		const uint32_t first = b * BANK_SIZE;
		const uint32_t places[] = { first, first + 0x1234, first + BANK_SIZE - 2, first + BANK_SIZE - 1 };

		for (unsigned i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
			for (unsigned p = 0; p < sizeof(places) / sizeof(places[0]); p++) {
				const uint32_t address = bases[i] + places[p];

				expect(F_VRAM_BANK, vdp2_fields_vram_bank(address), b, where, "address %08lX",
				    (unsigned long)address);
			}
		}
	}
}

static void
check_rdbs(void)
{
	static const char *const where = "RAMCTL, 3.4 p. 45 and 6.2 p. 149";
	// The other banks' fields all ones, all zeros, and in between.
	static const uint16_t backgrounds[] = { 0x0000, 0xFFFF, 0xA5C3, 0x7F00 };

	for (unsigned b = 0; b < BANKS; b++) {
		const uint16_t field = (uint16_t)(0x3U << RDBS_LOW_BIT[b]);

		for (unsigned v = 0; v < RDBS_VALUES; v++) {
			for (unsigned i = 0; i < sizeof(backgrounds) / sizeof(backgrounds[0]); i++) {
				const uint16_t ramctl = (uint16_t)((backgrounds[i] & ~field) | (v << RDBS_LOW_BIT[b]));

				expect(F_RDBS_GET, vdp2_fields_rdbs_get(ramctl, b), v, where, "bank %u in RAMCTL %04X", b,
				    ramctl);
				expect(F_RDBS_SET, vdp2_fields_rdbs_set(backgrounds[i], b, v), ramctl, where,
				    "bank %u to %u in RAMCTL %04X", b, v, backgrounds[i]);
			}
		}
	}

	// The values the header names are the table's codes.
	expect(F_FIELDS, VDP2_FIELDS_RDBS_UNUSED, 0, where, "VDP2_FIELDS_RDBS_UNUSED");
	expect(F_FIELDS, VDP2_FIELDS_RDBS_COEFFICIENT, 1, where, "VDP2_FIELDS_RDBS_COEFFICIENT");
	expect(F_FIELDS, VDP2_FIELDS_RDBS_PATTERN_NAME, 2, where, "VDP2_FIELDS_RDBS_PATTERN_NAME");
	expect(F_FIELDS, VDP2_FIELDS_RDBS_CHARACTER, 3, where, "VDP2_FIELDS_RDBS_CHARACTER");
	expect(F_FIELDS, VDP2_FIELDS_BANK_COUNT, BANKS, where, "VDP2_FIELDS_BANK_COUNT");
}

/* -- Pages, planes and maps -- */

static unsigned
log2_of(uint32_t power)
{
	unsigned n = 0;

	while ((power >> n) > 1) {
		n++;
	}

	return n;
}

static void
check_pages(void)
{
	static const char *const where = "4.8, Table 4.8, p. 83";

	// A page is the 1 by 1 plane's unit.
	for (unsigned r = 0; r < 4; r++) {
		const struct table_4_8 *row = &TABLE_4_8[r];

		expect(F_PAGE_SHIFT, 1UL << vdp2_fields_page_shift(row->two_words, row->two_by_two), row->unit, where,
		    "page size, %s pattern names, %s cells", row->two_words ? "2-word" : "1-word",
		    row->two_by_two ? "2x2" : "1x1");
	}

	// Every plane of every size in VRAM: the value Table 4.8 reads it from has bits high to low the address over the
	// row's unit, and the bits below at 0, ignored; the map register gets its bits 5-0, the map offset its bits 8-6.
	for (unsigned r = 0; r < TABLE_4_8_ROWS; r++) {
		const struct table_4_8 *row = &TABLE_4_8[r];
		const unsigned page_shift = log2_of(row->unit / row->pages);

		for (uint32_t address = 0; address < VRAM_SIZE; address += row->unit) {
			const uint32_t value = (address / row->unit) << row->low;

			expect(F_PAGE_NUMBER, vdp2_fields_page_number(address, page_shift), value, where,
			    "address %05lX, %s, %s, %u pages", (unsigned long)address,
			    row->two_words ? "2-word" : "1-word", row->two_by_two ? "2x2" : "1x1", row->pages);
			expect(F_PLANE, vdp2_fields_plane(value), value & ((1U << MAP_PLANE_BITS) - 1),
			    "Map Registers, p. 87 and 89", "value %03lX", (unsigned long)value);
			expect(F_MAP_OFFSET, vdp2_fields_map_offset(value),
			    (value >> MAP_PLANE_BITS) & ((1U << MAP_OFFSET_BITS) - 1), "Map Offset Register, p. 85",
			    "value %03lX", (unsigned long)value);
		}
	}

	// Bits past a field: six in a map register, three in the map offset register.
	static const uint32_t pages[] = { 0x3F, 0x40, 0x1C0, 0x1FF, 0x200, 0xFFFFFFFF };
	static const uint32_t planes[] = { 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x3F };
	static const uint32_t offsets[] = { 0, 1, 7, 7, 0, 7 };

	for (unsigned i = 0; i < sizeof(pages) / sizeof(pages[0]); i++) {
		expect(F_PLANE, vdp2_fields_plane(pages[i]), planes[i], "Map Registers, p. 87", "page %lX",
		    (unsigned long)pages[i]);
		expect(F_MAP_OFFSET, vdp2_fields_map_offset(pages[i]), offsets[i], "Map Offset Register, p. 85",
		    "page %lX", (unsigned long)pages[i]);
	}
}

static void
check_vram_place(void)
{
	static const char *const where = "3.1, Figure 3.1, p. 26-27; Manual Notations, Address";
	static const uint32_t places[] = { 0, 1, 0x1FFFF, 0x20000, 0x40000, 0x60000, 0x12345, 0x7FFFE, 0x7FFFF };
	static const uint32_t bases[] = { 0, VRAM_ABSOLUTE, VRAM_CACHE_THROUGH };

	for (unsigned i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
		for (unsigned p = 0; p < sizeof(places) / sizeof(places[0]); p++) {
			expect(F_VRAM_PLACE, vdp2_fields_vram_place(bases[i] + places[p]), places[p], where,
			    "address %08lX", (unsigned long)(bases[i] + places[p]));
		}
	}
}

static void
check_map_unit_place(void)
{
	// Table 4.8's smallest page: 1-word pattern names, 2 by 2 cells, 1 by 1 plane, the value times 800H.
	static const char *const where = "4.8, Table 4.8, p. 83";

	for (uint32_t unit = 0; unit < VRAM_SIZE / TABLE_4_8[1].unit; unit++) {
		expect(F_MAP_UNIT_PLACE, vdp2_fields_map_unit_place(unit), unit * TABLE_4_8[1].unit, where, "unit %lu",
		    (unsigned long)unit);
	}
}

static void
check_plane_pair(void)
{
	// Manual Notations, An undefined bit: a 0 goes in a register's bit that holds nothing (bits 15, 14, 7 and 6).
	static const char *const where = "Map Registers, p. 87 and 89; Manual Notations";
	const uint32_t mask = (1U << MAP_PLANE_BITS) - 1;

	for (uint32_t first = 0; first < 0x200; first++) {
		const uint32_t second = (first * 7 + 0x55) & 0x1FF;
		const uint32_t want = ((second & mask) << MAP_SECOND_LOW_BIT) | (first & mask);

		expect(F_PLANE_PAIR, vdp2_fields_plane_pair(first, second), want, where, "pages %03lX and %03lX",
		    (unsigned long)first, (unsigned long)second);
	}

	expect(F_PLANE_PAIR, vdp2_fields_plane_pair(0x12, 0x34), 0x3412, where, "pages 12 and 34");
	expect(F_PLANE_PAIR, vdp2_fields_plane_pair(0xFFFFFFFF, 0xFFFFFFFF), 0x3F3F, where, "every bit");
}

static void
check_bitmap_map_offset(void)
{
	static const char *const where = "4.9, Bit Map Pattern, p. 95; Map Offset Register, p. 85";

	for (uint32_t k = 0; k < (1U << MAP_OFFSET_BITS); k++) {
		const uint32_t first = k * BITMAP_BOUNDARY;

		expect(F_BITMAP_MAP_OFFSET, vdp2_fields_bitmap_map_offset(first), k, where, "place %06lX",
		    (unsigned long)first);
		expect(F_BITMAP_MAP_OFFSET, vdp2_fields_bitmap_map_offset(first + BITMAP_BOUNDARY - 1), k, where,
		    "place %06lX", (unsigned long)(first + BITMAP_BOUNDARY - 1));
	}

	expect(F_BITMAP_MAP_OFFSET, vdp2_fields_bitmap_map_offset(VRAM_CACHE_THROUGH + 0x40000), 2, where,
	    "the CPU's address of B0");
	expect(F_BITMAP_MAP_OFFSET, vdp2_fields_bitmap_map_offset(BITMAP_BOUNDARY << MAP_OFFSET_BITS), 0, where,
	    "past the field's 3 bits");
}

static void
check_character_number(void)
{
	static const char *const where = "4.3, p. 53; Pattern Name Data, p. 69";

	for (uint32_t n = 0; n < (1U << CHARACTER_BITS); n++) {
		const uint32_t place = n * CELL_BOUNDARY;

		expect(F_CHARACTER_NUMBER, vdp2_fields_character_number(place), n, where, "place %05lX",
		    (unsigned long)place);
		expect(F_CHARACTER_NUMBER, vdp2_fields_character_number(place + CELL_BOUNDARY - 1), n, where,
		    "place %05lX", (unsigned long)(place + CELL_BOUNDARY - 1));
	}
}

static void
check_palette_number(void)
{
	static const char *const where = "Figure 4.18, p. 111; Figure 3.10, p. 45";

	for (unsigned bytes = 2; bytes <= 4; bytes += 2) {
		const uint32_t palette_size = PALETTE_COLORS * bytes;

		for (uint32_t n = 0; n < COLOR_RAM_SIZE / palette_size; n++) {
			const uint32_t addresses[] = { n * palette_size, n * palette_size + palette_size - bytes,
				COLOR_RAM_ABSOLUTE + n * palette_size };

			for (unsigned i = 0; i < 3; i++) {
				expect(F_PALETTE_NUMBER, vdp2_fields_palette_number(addresses[i], bytes == 4),
				    n & ((1U << PALETTE_BITS) - 1), where, "address %08lX, %u-byte colors",
				    (unsigned long)addresses[i], bytes);
			}
		}
	}
}

/* -- The pattern name control register's supplement -- */

static void
check_pnc_supplement(void)
{
	static const char *const where = "4.6, Figure 4.10, p. 71-73";

	// The figure is figure_4_10.h's, shared with vdp2_test's check of vdp2_scrn_pnd_set (#671).
	for (unsigned f = 0; f < FIGURE_4_10_FORMS; f++) {
		const uint32_t read = figure_4_10_read(&FIGURE_4_10[f]);

		for (uint32_t character = 0; character < (1U << CHARACTER_BITS); character++) {
			const uint32_t palette = (character * 37 + 11) & ((1U << PALETTE_BITS) - 1);
			const uint32_t want = figure_4_10_supplement(&FIGURE_4_10[f], character, palette);

			// Only the bits the VDP2 reads are the manual's: the others it ignores.
			const uint32_t got = vdp2_fields_pnc_supplement(character, palette, FIGURE_4_10[f].two_by_two,
			    FIGURE_4_10[f].mode1, FIGURE_4_10[f].sixteen_colors);

			expect(F_PNC_SUPPLEMENT, got & read, want, where, "%s, character %04lX, palette %02lX",
			    FIGURE_4_10[f].name, (unsigned long)character, (unsigned long)palette);
			// The supplement is bits 7 to 0: nothing above them.
			expect(F_PNC_SUPPLEMENT, got >> 8, 0, where, "%s, character %04lX, bits above 7",
			    FIGURE_4_10[f].name, (unsigned long)character);
		}
	}
}

/* -- A screen's character control -- */

// 4.5, Character Control Register (p. 60-63): where each screen's fields are in CHCTLA (180028H) or CHCTLB
// (18002AH), as pairs (the bit in a byte laid out as CHCTLA's low byte, NBG0's: color count 6-4, bit map size 3-2,
// bit map enable 1, character size 0; the bit in the register). A screen with fewer bits of a field has its low ones:
// NBG1 two of the color count, NBG2 and NBG3 one (16 or 256 colors), RBG0 one of the bit map size (R0BMSZ).
// //? htmlsaturn's copy of p. 62's bit map size table is unreadable (every row 512 by 512); 4.9 (p. 93) lists the
// sizes 512x256, 512x512, 1024x256, 1024x512, and R0BMSZ's own table gives 0 for 512x256 and 1 for 512x512, so
// R0BMSZ is the low bit of NBG0's two if they count in 4.9's order.
static const struct {
	bool in_b;
	unsigned pairs;
	unsigned from[7];
	unsigned to[7];
} CHCTL[5] = {
	// NBG0: N0CHCN2-0, N0BMSZ1-0, N0BMEN, N0CHSZ
	{ false, 7, { 6, 5, 4, 3, 2, 1, 0 }, { 6, 5, 4, 3, 2, 1, 0 } },
	// NBG1: N1CHCN1-0, N1BMSZ1-0, N1BMEN, N1CHSZ
	{ false, 6, { 5, 4, 3, 2, 1, 0 }, { 13, 12, 11, 10, 9, 8 } },
	// NBG2: N2CHCN, N2CHSZ
	{ true, 2, { 4, 0 }, { 1, 0 } },
	// NBG3: N3CHCN, N3CHSZ
	{ true, 2, { 4, 0 }, { 5, 4 } },
	// RBG0: R0CHCN2-0, R0BMSZ, R0BMEN, R0CHSZ
	{ true, 6, { 6, 5, 4, 2, 1, 0 }, { 14, 13, 12, 10, 9, 8 } },
};

static void
check_char_control(void)
{
	static const char *const where = "4.5, Character Control Register, p. 60-63";

	for (unsigned screen = 0; screen < 5; screen++) {
		uint16_t field_want = 0;

		for (unsigned p = 0; p < CHCTL[screen].pairs; p++) {
			field_want |= (uint16_t)(1U << CHCTL[screen].to[p]);
		}

		expect(F_CHAR_CONTROL_IN_B, vdp2_fields_char_control_in_b(screen), CHCTL[screen].in_b, where,
		    "screen %u", screen);

		for (uint32_t control = 0; control < 0x1000; control++) {
			uint16_t want = 0;

			for (unsigned p = 0; p < CHCTL[screen].pairs; p++) {
				want |= (uint16_t)(((control >> CHCTL[screen].from[p]) & 1U) << CHCTL[screen].to[p]);
			}

			uint16_t field = 0;
			const uint16_t got = vdp2_fields_char_control(screen, control, &field);

			expect(F_CHAR_CONTROL, got, want, where, "screen %u, byte %03lX", screen,
			    (unsigned long)control);
			expect(F_CHAR_CONTROL, field, field_want, where, "screen %u's bits", screen);
		}

		for (uint32_t chctl = 0; chctl < 0x10000; chctl++) {
			uint32_t want = 0;

			for (unsigned p = 0; p < CHCTL[screen].pairs; p++) {
				want |= ((chctl >> CHCTL[screen].to[p]) & 1U) << CHCTL[screen].from[p];
			}

			expect(F_CHAR_CONTROL_GET, vdp2_fields_char_control_get(screen, (uint16_t)chctl), want, where,
			    "screen %u, register %04lX", screen, (unsigned long)chctl);
		}
	}

	// The byte's own groups, laid out as NBG0's: bit map (bits 6-1) and color count (6-4).
	expect(F_FIELDS, VDP2_FIELDS_CHCTL_BITMAP, 0x7E, where, "VDP2_FIELDS_CHCTL_BITMAP");
	expect(F_FIELDS, VDP2_FIELDS_CHCTL_CHCN, 0x70, where, "VDP2_FIELDS_CHCTL_CHCN");
	expect(F_FIELDS, VDP2_FIELDS_SCREEN_RBG0, 4, "fields.h's numbering", "VDP2_FIELDS_SCREEN_RBG0");
}

/* -- Registers of one field each -- */

static void
check_bgon_tpon(void)
{
	// 4.1, Screen Display Enable Register (p. 48): N0TPON to R0TPON in bits 8 to 12; RBG1 has none.
	static const char *const where = "4.1, Screen Display Enable Register, p. 48";
	static const unsigned TPON_BIT[5] = { 8, 9, 10, 11, 12 };
	static const uint16_t bgons[] = { 0x0000, 0xFFFF, 0x00FF, 0xE03F, 0x1F00, 0x5A5A };
	uint16_t tpon = 0;

	for (unsigned s = 0; s < 5; s++) {
		tpon |= (uint16_t)(1U << TPON_BIT[s]);
	}

	for (unsigned i = 0; i < sizeof(bgons) / sizeof(bgons[0]); i++) {
		for (uint32_t screens = 0; screens < 0x40; screens++) {
			uint16_t want = bgons[i] & (uint16_t)~tpon;

			for (unsigned s = 0; s < 5; s++) {
				want |= (uint16_t)(((screens >> s) & 1U) << TPON_BIT[s]);
			}

			expect(F_BGON_TPON, vdp2_fields_bgon_tpon(bgons[i], screens), want, where,
			    "BGON %04X, screens %02lX", bgons[i], (unsigned long)screens);
		}
	}
}

static void
check_crmd(void)
{
	// Mode 0 and 1 keep a color in 2 bytes, mode 2 in 4 (Figure 3.10, p. 45); 11B isn't a mode (p. 333): fields.h
	// takes it as mode 2 (its //?), which this test doesn't judge.
	static const char *const where = "3.4, p. 43-45; register list, p. 333";
	static const uint16_t others[] = { 0x0000, 0xCFFF, 0x83FF };
	static const bool four_bytes[3] = { false, false, true };

	for (unsigned i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
		for (unsigned mode = 0; mode < 3; mode++) {
			const uint16_t ramctl = (uint16_t)(others[i] | (mode << CRMD_LOW_BIT));

			expect(F_CRMD_FOUR_BYTES, vdp2_fields_crmd_four_bytes(ramctl), four_bytes[mode], where,
			    "mode %u in RAMCTL %04X", mode, ramctl);
		}
	}
}

/* -- Table addresses -- */

// 6.3, Rotation Parameter Table Address Register (p. 159): RPTAU bits 2-0 are RPTA18-16 and RPTAL bits 15-1 RPTA15-1;
// rotation parameter A's table starts at the value's highest 12 bits (RPTA18-7) times 100H plus its lowest 5
// (RPTA5-1) times 4H, and B's 80H after: RPTA6 is A's or B's, whatever is written. With 4 Mbit the address's highest
// bit is ignored.
static uint32_t
rpta_lead(uint32_t pair, bool b)
{
	const uint32_t value = pair & 0x7FFFEUL;

	return (((value >> 7) * 0x100UL) + (((value >> 1) & 0x1FUL) * 0x4UL) + (b ? 0x80UL : 0)) & (VRAM_SIZE - 1);
}

// 7.2, Back Screen Table Address (p. 176-177): BKTAU bits 2-0 are BKTA18-16 and BKTAL bits 15-0 BKTA15-0; the table
// starts at the 19-bit value times 2, its highest bit ignored with 4 Mbit.
static uint32_t
bkta_lead(uint32_t pair)
{
	return ((pair & 0x7FFFFUL) * 2UL) & (VRAM_SIZE - 1);
}

static void
check_word_address(void)
{
	static const uint32_t bases[] = { 0, VRAM_CACHE_THROUGH };

	// The manual's example: 00130H or 00170H puts A at 00260H and B at 002E0H.
	expect(F_WORD_ADDRESS, rpta_lead(0x130, false), 0x260, "6.3, p. 159", "the manual's example, read here");
	expect(F_WORD_ADDRESS, rpta_lead(0x170, true), 0x2E0, "6.3, p. 159", "the manual's example, read here");
	expect(F_WORD_ADDRESS, vdp2_fields_word_address(0x260) & ~0x40UL, 0x130, "6.3, p. 159", "A at 00260H");

	for (unsigned i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
		// Every place a rotation parameter table can start: a longword with RPTA6 0.
		for (uint32_t place = 0; place < VRAM_SIZE; place += 4) {
			if ((place & 0x80) != 0) {
				continue;
			}

			const uint32_t pair = vdp2_fields_word_address(bases[i] + place);

			expect(F_WORD_ADDRESS, rpta_lead(pair, false), place, "6.3, p. 159", "A's table at %08lX",
			    (unsigned long)(bases[i] + place));
			expect(F_WORD_ADDRESS, rpta_lead(pair, true), place + 0x80, "6.3, Figure 6.4, p. 157-159",
			    "B's table after A's at %08lX", (unsigned long)(bases[i] + place));
		}

		// Every word a back screen table can start at.
		for (uint32_t place = 0; place < VRAM_SIZE; place += 2) {
			expect(F_WORD_ADDRESS, bkta_lead(vdp2_fields_word_address(bases[i] + place)), place,
			    "7.2, p. 176-177", "back screen table at %08lX", (unsigned long)(bases[i] + place));
		}
	}

	// The whole address in words: BKTAU and BKTAL 12F1 FFFF for the CPU's 25E3FFFEH (#581).
	expect(F_WORD_ADDRESS, vdp2_fields_word_address(0x25E3FFFEUL), 0x12F1FFFFUL, "7.2, p. 176-177",
	    "25E3FFFEH in words");
}

/* -- Rotation parameters and coefficients -- */

static void
check_coefficients(void)
{
	// 6.4, Figure 6.7 (p. 165): a coefficient is 2 words (4 bytes) or 1 word (2 bytes).
	static const char *const where = "6.4, Figure 6.7, p. 165";

	for (uint32_t n = 0; n < VRAM_SIZE / 4; n++) {
		expect(F_COEFFICIENT_NUMBER, vdp2_fields_coefficient_number(n * 4, false), n, where,
		    "2-word coefficient at %05lX", (unsigned long)(n * 4));
	}

	for (uint32_t n = 0; n < VRAM_SIZE / 2; n++) {
		expect(F_COEFFICIENT_NUMBER, vdp2_fields_coefficient_number(n * 2, true), n, where,
		    "1-word coefficient at %05lX", (unsigned long)(n * 2));
	}

	// KTAOS is 3 bits (RAKTAOS2-0 in KTAOF's bits 2-0, B's in 10-8: 6.4, p. 169; the register list, p. 365) and KAst
	// a 16-bit integer part in the table's first word with its fraction in the second (Figure 6.2, p. 154). How they
	// add up isn't in htmlsaturn's copy: spec/sgl/scroll.md's measurement (#380) gives KTAOS the number's bits 18-16
	// and KAst's integer part its bits 15-0, so a number below 80000H is KTAOS times 10000H plus KAst's integer part.
	static const char *const kast_where = "6.4, p. 169; Figure 6.2, p. 154; spec/sgl/scroll.md (#380)";

	for (uint32_t number = 0; number < 0x80000; number++) {
		const uint32_t ktaos = vdp2_fields_ktaos(number);
		const uint32_t kast = vdp2_fields_kast(number);

		expect(F_KTAOS, ktaos, number >> 16, kast_where, "number %05lX", (unsigned long)number);
		expect(F_KAST, kast, (number & 0xFFFFUL) << 16, kast_where, "number %05lX", (unsigned long)number);
	}

	expect(F_KTAOS, vdp2_fields_ktaos(0xFFFFFFFFUL), 7, kast_where, "every bit: KTAOS's 3");
	expect(F_KAST, vdp2_fields_kast(0xFFFFFFFFUL), 0xFFFF0000UL, kast_where, "every bit: no fraction");
}

// The coordinate increment for a scale (5.2, Coordinate Increment Register, p. 127): the source's dots a screen dot
// steps over, so one over the scale. The register holds 3 integer bits (NxZMXI2-0) and 8 of the fraction
// (NxZMXD1-8), so a 16.16 value's bits 18 to 8. The rounding is fields.h's own (cut toward zero, the nearest that fits
// past 32 bits): the literals below are that rule worked out with exact fractions (sdk/tests/vdp2_fields.py's
// LITERALS lists how), never the code's output.
static void
check_reduction_step(void)
{
	static const char *const where = "5.2, p. 127; fields.h's rounding";
	static const struct {
		int32_t scale;
		uint32_t step;
	} literals[] = {
		{ 0x10000, 0x00010000 },	// 1.0
		{ 0x20000, 0x00008000 },	// 2.0
		{ 0x8000, 0x00020000 },		// 0.5
		{ 0x4000, 0x00040000 },		// 0.25, ZMCTL's quarter
		{ 0x18000, 0x0000AAAA },	// 1.5: 0.6666 cut
		{ 0x30000, 0x00005555 },	// 3.0
		{ 0x50000, 0x00003333 },	// 5.0
		{ 0x1999A, 0x00009FFF },	// 1.6 and a bit
		{ -0x10000, 0xFFFF0000 },	// -1.0
		{ -0x644000, 0xFFFFFD73 },	// -100.25: -653.72 cut toward zero
		{ 0x7FF, 0x00200400 },
		{ 0x1234, 0x000E1042 },
		{ 1, 0x7FFFFFFF },		// 2^32: past 32 bits, the nearest that fits
		{ 2, 0x7FFFFFFF },		// 2^31: the same
		{ 3, 0x55555555 },
		{ -1, 0x80000000 },		// -2^32
		{ -2, 0x80000000 },		// -2^31, which fits
		{ INT32_MIN, 0xFFFFFFFE },	// -32768.0
		{ INT32_MAX, 0x00000002 },
		{ 0, 0x7FFFFFFF },		// no reciprocal: the largest
	};

	for (unsigned i = 0; i < sizeof(literals) / sizeof(literals[0]); i++) {
		expect(F_REDUCTION_STEP, (uint32_t)vdp2_fields_reduction_step(literals[i].scale), literals[i].step, where,
		    "scale %08lX", (unsigned long)(uint32_t)literals[i].scale);
	}

	// Every scale from 2^-8 to 128 in steps of 7/65536: the step s is the reciprocal cut toward zero, s * scale <=
	// 2^32 < (s + 1) * scale, the negative scale's is its negative, and the register's bits 18 to 8 are the exact
	// reciprocal cut at 2^-8.
	for (int64_t scale = 0x100; scale <= 0x800000; scale += 7) {
		const int64_t s = vdp2_fields_reduction_step((int32_t)scale);
		const int64_t one = (int64_t)1 << 32;
		const bool cut = (s * scale <= one) && ((s + 1) * scale > one);

		expect(F_REDUCTION_STEP, cut, true, where, "scale %06lX cut toward zero", (unsigned long)scale);
		expect(F_REDUCTION_STEP, (uint32_t)vdp2_fields_reduction_step((int32_t)-scale), (uint32_t)-s, where,
		    "scale -%06lX", (unsigned long)scale);
		expect(F_REDUCTION_STEP, ((uint32_t)s >> 8) & 0x7FF, (uint32_t)((((int64_t)1 << 24) / scale) & 0x7FF),
		    where, "scale %06lX, the register's 11 bits", (unsigned long)scale);
	}
}

static void
check_rpt_pair(void)
{
	// 6.3, Figure 6.3 (p. 156): Px at +34H and Py at +36H, Cx at +3CH and Cy at +3EH, Pz at +38H and Cz at +40H with an
	// ignored word after; the longword's first word is its high one (SH-2, big-endian), each a sign and 13 bits of
	// whole dots (Figure 6.2, p. 154).
	static const char *const where = "6.3, Figure 6.3, p. 156";
	static const uint32_t words[] = { 0x0000, 0x0001, 0x1FFF, 0xE000, 0xFFFF, 0x12345, 0xABCDE, 0xFFFFFFFF };

	for (unsigned h = 0; h < sizeof(words) / sizeof(words[0]); h++) {
		for (unsigned l = 0; l < sizeof(words) / sizeof(words[0]); l++) {
			const uint32_t want = ((words[h] & 0xFFFFUL) << 16) | (words[l] & 0xFFFFUL);

			expect(F_RPT_PAIR, vdp2_fields_rpt_pair(words[h], words[l]), want, where, "high %lX, low %lX",
			    (unsigned long)words[h], (unsigned long)words[l]);
		}
	}

	expect(F_RPT_PAIR, vdp2_fields_rpt_pair(0x12345, 0xABCDE), 0x2345BCDEUL, where, "#615's case");
}

// A perspective coefficient (6.4, Figure 6.7, p. 165, two words): the transparency bit 31, the line color screen
// data in bits 30 to 24, a sign, 7 integer bits and 16 of fraction in bits 23 to 0. What goes in them is #615's rule as
// fields.h states it: transparent with all seven line bits below n = 2; 128 / n to the nearest 1/65536 and the line
// color 127 - floor((n + 6) / 8), not below 0, from 2 on. The literals are that rule worked out with exact fractions.
static void
check_coeff_perspective(void)
{
	static const char *const where = "6.4, Figure 6.7, p. 165; fields.h's rule (#615)";
	static const struct {
		int32_t n;
		uint32_t longword;
	} literals[] = {
		{ -100, 0xFF000000 },
		{ -1, 0xFF000000 },
		{ 0, 0xFF000000 },
		{ 1, 0xFF000000 },
		{ 2, 0x7E400000 },		// 64.0, line 126
		{ 3, 0x7E2AAAAB },		// 42.6667 up
		{ 4, 0x7E200000 },
		{ 5, 0x7E19999A },
		{ 7, 0x7E124925 },
		{ 10, 0x7D0CCCCD },
		{ 100, 0x720147AE },
		{ 128, 0x6F010000 },		// 1.0
		{ 1001, 0x020020BC },
		{ 1002, 0x010020B4 },
		{ 1009, 0x0100207A },
		{ 1010, 0x00002072 },		// the line color reaches 0
		{ 4096, 0x00000800 },
		{ 65535, 0x00000080 },
		{ 65536, 0x00000080 },
		{ 1 << 20, 0x00000008 },
	};
	static const uint32_t middles[] = { 16384, 100, 0x40000 };

	for (unsigned m = 0; m < sizeof(middles) / sizeof(middles[0]); m++) {
		for (unsigned i = 0; i < sizeof(literals) / sizeof(literals[0]); i++) {
			const uint32_t number = (uint32_t)((int64_t)middles[m] + literals[i].n);

			expect(F_COEFF_PERSPECTIVE, vdp2_fields_coeff_perspective(number, middles[m]), literals[i].longword,
			    where, "n %ld, middle %lu", (long)literals[i].n, (unsigned long)middles[m]);
		}
	}

	// From n = 2 to 2^20: not transparent, the sign 0, the line color the rule's, and the coefficient within half a
	// unit of 2^23 / n.
	for (int64_t n = 2; n <= (1 << 20); n += (n < 4096) ? 1 : 97) {
		const uint32_t got = vdp2_fields_coeff_perspective((uint32_t)(16384 + n), 16384);
		const int64_t line = (127 - (n + 6) / 8 < 0) ? 0 : 127 - (n + 6) / 8;
		const int64_t value = got & 0xFFFFFF;
		const int64_t error = value * n - ((int64_t)1 << 23);

		expect(F_COEFF_PERSPECTIVE, got >> 23, (uint32_t)(line << 1), where, "n %ld, bits 31 to 23",
		    (long)n);
		expect(F_COEFF_PERSPECTIVE, (2 * error <= n) && (2 * error >= -n), true, where,
		    "n %ld, the nearest 1/65536", (long)n);
	}
}

// A coefficient from a 16.16 scale (6.4, Figure 6.7, p. 165). Two words: the transparency bit 31, the line color in
// bits 30 to 24, a sign, 7 integer bits and 16 of fraction: up to 127.99998. One word: the transparency bit 15, a sign, 4
// integer bits and 10 of fraction: up to 15.99902, the scale's bits 19 to 6. Below 0 or past those, transparent.
static void
check_coeff_scale(void)
{
	static const char *const where = "6.4, Figure 6.7, p. 165; #947";
	static const struct {
		int32_t scale;
		uint32_t longword;
		uint16_t word;
	} literals[] = {
		{ 0, 0x00000000, 0x0000 },
		{ 0x3F, 0x0000003F, 0x0000 },		// under 1/1024
		{ 0x40, 0x00000040, 0x0001 },		// 1/1024
		{ 0x8000, 0x00008000, 0x0200 },		// 0.5
		{ 0x10000, 0x00010000, 0x0400 },	// 1.0
		{ 0xFFFFF, 0x000FFFFF, 0x3FFF },	// the largest of one word
		{ 0x100000, 0x00100000, 0x8000 },	// 16.0
		{ 0x7FFFFF, 0x007FFFFF, 0x8000 },	// the largest of two words
		{ 0x800000, 0x80000000, 0x8000 },	// 128.0
		{ INT32_MAX, 0x80000000, 0x8000 },
		{ -1, 0x80000000, 0x8000 },
		{ INT32_MIN, 0x80000000, 0x8000 },
	};

	for (unsigned i = 0; i < sizeof(literals) / sizeof(literals[0]); i++) {
		const unsigned long scale = (unsigned long)(uint32_t)literals[i].scale;

		expect(F_COEFF_SCALE, vdp2_fields_coeff_scale(literals[i].scale, 0), literals[i].longword, where,
		    "scale %08lX", scale);
		expect(F_COEFF_SCALE, vdp2_fields_coeff_scale(literals[i].scale, 0x55), literals[i].longword | 0x55000000,
		    where, "scale %08lX, line color 55H", scale);
		expect(F_COEFF_SCALE_WORD, vdp2_fields_coeff_scale_word(literals[i].scale), literals[i].word, where,
		    "scale %08lX", scale);
	}
	expect(F_COEFF_SCALE, vdp2_fields_coeff_scale(0x10000, 0xFF), 0x7F010000, where, "a line color past its 7 bits");
}

/* -- The field macros -- */

#define FIELD(name, want, where)	expect(F_FIELDS, (unsigned long)(name), (unsigned long)(want), where, "%s", #name)

static void
check_fields(void)
{
	FIELD(VDP2_FIELDS_BANK_SHIFT, 17, "3.1, Figure 3.1, p. 26-27: banks of 20000H");
	FIELD(VDP2_FIELDS_BANK_MASK, 3, "3.1, Figure 3.1, p. 26-27: four banks");
	FIELD(VDP2_FIELDS_RDBS_BITS, 2, "6.2, p. 149");
	FIELD(VDP2_FIELDS_RDBS_MASK, 3, "6.2, p. 149");
	FIELD(VDP2_FIELDS_PAGE_SHIFT, 13, "Table 4.8, p. 83: 2000H");
	FIELD(VDP2_FIELDS_PAGE_2WORD_SHIFT, 1, "Table 4.8, p. 83: 4000H");
	FIELD(VDP2_FIELDS_PAGE_2X2_SHIFT, 2, "Table 4.8, p. 83: 800H");
	FIELD(VDP2_FIELDS_PNC_1WORD, 0x8000, "4.6, Pattern Name Control Register, p. 76: NxPNB, bit 15, 1 for one word");
	FIELD(VDP2_FIELDS_PNC_CNSM, 0x4000, "4.6, p. 76: NxCNSM, bit 14");
	FIELD(VDP2_FIELDS_PNC_SPECIAL, 0x0300, "4.6, p. 77: NxSPR bit 9, NxSCC bit 8");
	FIELD(VDP2_FIELDS_PNC_CONTROL, 0xC300, "4.6, p. 76-77");
	FIELD(VDP2_FIELDS_PNC_SUPPLEMENT, 0x00FF, "4.6, p. 77: NxSPLT bits 7-5, NxSCN bits 4-0");
	FIELD(VDP2_FIELDS_PNC_SPLT_SHIFT, 5, "4.6, p. 77");
	FIELD(VDP2_FIELDS_PNC_SPLT_PALETTE, 0x70, "4.6, p. 77: NxSPLT6-4");
	FIELD(VDP2_FIELDS_PNC_SPLT_FROM, 4, "4.6, p. 77: NxSPLT6-4");
	FIELD(VDP2_FIELDS_CHCTLA_N0CHSZ, 0x0001, "4.5, p. 63");
	FIELD(VDP2_FIELDS_CHCTLA_N1CHSZ, 0x0100, "4.5, p. 63");
	FIELD(VDP2_FIELDS_CHCTLB_N2CHSZ, 0x0001, "4.5, p. 63");
	FIELD(VDP2_FIELDS_CHCTLB_N3CHSZ, 0x0010, "4.5, p. 63");
	FIELD(VDP2_FIELDS_CHCTLB_R0CHSZ, 0x0100, "4.5, p. 63");
	FIELD(VDP2_FIELDS_CHCTLA_N0BMEN, 0x0002, "4.5, p. 62");
	FIELD(VDP2_FIELDS_CHCTLA_N1BMEN, 0x0200, "4.5, p. 62");
	FIELD(VDP2_FIELDS_CHCTLA_N0CHCN_SHIFT, 4, "4.5, p. 60");
	FIELD(VDP2_FIELDS_CHCTLA_N0CHCN_MASK, 0x7, "4.5, p. 60");
	FIELD(VDP2_FIELDS_CHCTLA_N1CHCN_SHIFT, 12, "4.5, p. 60");
	FIELD(VDP2_FIELDS_CHCTLA_N1CHCN_MASK, 0x3, "4.5, p. 60");
	FIELD(VDP2_FIELDS_CHCTLB_N2CHCN, 0x0002, "4.5, p. 60");
	FIELD(VDP2_FIELDS_CHCTLB_N3CHCN, 0x0020, "4.5, p. 60");
	FIELD(VDP2_FIELDS_ZMCTL_N0ZMHF, 0x0001, "5.2, Reduction Enable Register, p. 129");
	FIELD(VDP2_FIELDS_ZMCTL_N0ZMQT, 0x0002, "5.2, p. 129");
	FIELD(VDP2_FIELDS_ZMCTL_N1ZMHF, 0x0100, "5.2, p. 129");
	FIELD(VDP2_FIELDS_ZMCTL_N1ZMQT, 0x0200, "5.2, p. 129");
	FIELD(VDP2_FIELDS_RAMCTL_VRAMD, 0x0100, "3.2, RAM Control Register, p. 29");
	FIELD(VDP2_FIELDS_RAMCTL_VRBMD, 0x0200, "3.2, p. 29");
	FIELD(VDP2_FIELDS_PLANE_MASK, 0x3F, "Map Registers, p. 87");
	FIELD(VDP2_FIELDS_PLANE_BITS, 6, "Map Registers, p. 87");
	FIELD(VDP2_FIELDS_PLANE_PAIR_SHIFT, 8, "Map Registers, p. 87");
	FIELD(VDP2_FIELDS_MAP_OFFSET_MASK, 0x7, "Map Offset Register, p. 85");
	FIELD(VDP2_FIELDS_MAP_OFFSET_FIELD, 0xF, "Map Offset Register, p. 85: three bits in four");
	FIELD(VDP2_FIELDS_MPOFN_SHIFT(0), 0, "Map Offset Register, p. 85: N0MP8-6, bits 2-0");
	FIELD(VDP2_FIELDS_MPOFN_SHIFT(1), 4, "Map Offset Register, p. 85: N1MP8-6, bits 6-4");
	FIELD(VDP2_FIELDS_MPOFN_SHIFT(2), 8, "Map Offset Register, p. 85: N2MP8-6, bits 10-8");
	FIELD(VDP2_FIELDS_MPOFN_SHIFT(3), 12, "Map Offset Register, p. 85: N3MP8-6, bits 14-12");
	FIELD(VDP2_FIELDS_MPOFR_RA_SHIFT, 0, "Map Offset Register, p. 85: RAMP8-6, bits 2-0");
	FIELD(VDP2_FIELDS_MPOFR_RB_SHIFT, 4, "Map Offset Register, p. 85: RBMP8-6, bits 6-4");
	FIELD(VDP2_FIELDS_VRAM_MASK, 0x7FFFF, "3.1, Figure 3.1, p. 26-27");
	FIELD(VDP2_FIELDS_MAP_UNIT_SHIFT, 11, "Table 4.8, p. 83: 800H");
	FIELD(VDP2_FIELDS_BITMAP_OFFSET_SHIFT, 17, "4.9, p. 95: 20000H");
	FIELD(VDP2_FIELDS_CHAR_UNIT_SHIFT, 5, "4.3, p. 53: 20H");
	FIELD(VDP2_FIELDS_PALETTE_SHIFT, 5, "Figure 4.18, p. 111; Figure 3.10, p. 45: 16 colors of 2 bytes");
	FIELD(VDP2_FIELDS_PALETTE_4BYTE_SHIFT, 6, "Figure 3.10, p. 45: 16 colors of 4 bytes");
	FIELD(VDP2_FIELDS_PALETTE_MASK, 0x7F, "Pattern Name Data, p. 69: 7 bits");
	FIELD(VDP2_FIELDS_PLSZ_FIELD, 0x3, "4.7, Plane Size Register, p. 80");
	FIELD(VDP2_FIELDS_PLSZ_NBG_SHIFT(0), 0, "4.7, p. 80: N0PLSZ1-0, bits 1-0");
	FIELD(VDP2_FIELDS_PLSZ_NBG_SHIFT(1), 2, "4.7, p. 80: N1PLSZ1-0, bits 3-2");
	FIELD(VDP2_FIELDS_PLSZ_NBG_SHIFT(2), 4, "4.7, p. 80: N2PLSZ1-0, bits 5-4");
	FIELD(VDP2_FIELDS_PLSZ_NBG_SHIFT(3), 6, "4.7, p. 80: N3PLSZ1-0, bits 7-6");
	FIELD(VDP2_FIELDS_PLSZ_RA_SHIFT, 8, "4.7, p. 80: RAPLSZ1-0, bits 9-8");
	FIELD(VDP2_FIELDS_PLSZ_RA_OVER_SHIFT, 10, "4.7, p. 81: RAOVR1-0, bits 11-10");
	FIELD(VDP2_FIELDS_PLSZ_RB_SHIFT, 12, "4.7, p. 80: RBPLSZ1-0, bits 13-12");
	FIELD(VDP2_FIELDS_PLSZ_RB_OVER_SHIFT, 14, "4.7, p. 81: RBOVR1-0, bits 15-14");
	FIELD(VDP2_FIELDS_CHCTL_NBG0, 0x007F, "4.5, p. 60: CHCTLA bits 6-0");
	FIELD(VDP2_FIELDS_CHCTL_NBG1, 0x3F00, "4.5, p. 60: CHCTLA bits 13-8");
	FIELD(VDP2_FIELDS_CHCTL_NBG2, 0x0003, "4.5, p. 60: CHCTLB bits 1-0");
	FIELD(VDP2_FIELDS_CHCTL_NBG3, 0x0030, "4.5, p. 60: CHCTLB bits 5-4");
	FIELD(VDP2_FIELDS_CHCTL_RBG0, 0x7700, "4.5, p. 60: CHCTLB bits 14-12 and 10-8");
	FIELD(VDP2_FIELDS_BGON_ON, 0x3F, "4.1, p. 48: N0ON to R1ON, bits 5-0");
	FIELD(VDP2_FIELDS_BGON_TPON, 0x1F, "4.1, p. 48: N0TPON to R0TPON");
	FIELD(VDP2_FIELDS_BGON_TPON_SHIFT, 8, "4.1, p. 48: bits 12-8");
	FIELD(VDP2_FIELDS_SPCTL_SPCCN, 0x7, "9.2, Sprite Control Register, p. 207: SPCCN2-0");
	FIELD(VDP2_FIELDS_SPCTL_SPCCN_SHIFT, 8, "9.2, p. 207: bits 10-8");
	FIELD(VDP2_FIELDS_SPCTL_SPCCCS, 0x3, "9.2, p. 207: SPCCCS1-0");
	FIELD(VDP2_FIELDS_SPCTL_SPCCCS_SHIFT, 12, "9.2, p. 207: bits 13-12");
	FIELD(VDP2_FIELDS_CCCTL_ENABLES, 0x007F, "12, Color Calculation Control Register, p. 240: N0CCEN to SPCCEN");
	FIELD(VDP2_FIELDS_CCCTL_ENABLES_MODES, 0x077F, "12, p. 240: and CCMD, CCRTMD, EXCCEN, bits 10-8");
	FIELD(VDP2_FIELDS_RAMCTL_CRMD, 0x3, "3.4, p. 45: CRMD1-0");
	FIELD(VDP2_FIELDS_RAMCTL_CRMD_SHIFT, 12, "3.4, p. 45: bits 13-12");
	FIELD(VDP2_FIELDS_RAMCTL_CRMD1, 0x2, "3.4, p. 45: CRMD1");
	FIELD(VDP2_FIELDS_RPMD, 0x0003, "6.3, Rotation Parameter Mode Register, p. 162: RPMD1-0");
	FIELD(VDP2_FIELDS_CLOF_SCREENS, 0x007F, "13.1, p. 251-252: N0COEN to SPCOEN, bits 6-0");
	FIELD(VDP2_FIELDS_COLOR_OFFSET, 0x01FF, "13.1, Color Offset Register, p. 253: COxxD8-0");

	// The byte groups, numbered from a register's high byte in the CPU's order (SH7604 Hardware Manual 2.2.2,
	// p. 18: big-endian) from the group's own first register: PRISA 1800F0H to PRIR 1800FCH-1800FDH, from PRINA's
	// 1800F8H (9.2, p. 209; 11.1, p. 225); CCRSA 180100H to CCRLB 18010EH-18010FH, from CCRNA's 180108H (12, p. 243);
	// ZMCTL 180098H's two bytes (5.2, p. 129); BMPNA 18002CH and BMPNB 18002EH (4.9, p. 112).
	FIELD(VDP2_FIELDS_PRI_FIRST, (long)0x1800F0 - (long)0x1800F8, "9.2, p. 209; 11.1, p. 225: PRISA");
	FIELD(VDP2_FIELDS_PRI_LAST, (long)0x1800FD - (long)0x1800F8, "11.1, p. 225: PRIR's low byte");
	FIELD(VDP2_FIELDS_CCR_FIRST, (long)0x180100 - (long)0x180108, "12, p. 243: CCRSA");
	FIELD(VDP2_FIELDS_CCR_LAST, (long)0x18010F - (long)0x180108, "12, p. 243: CCRLB's low byte");
	FIELD(VDP2_FIELDS_ZMCTL_FIRST, 0, "5.2, p. 129");
	FIELD(VDP2_FIELDS_ZMCTL_LAST, 1, "5.2, p. 129");
	FIELD(VDP2_FIELDS_BMPN_FIRST, 0, "4.9, p. 112: BMPNA");
	FIELD(VDP2_FIELDS_BMPN_LAST, (long)0x18002F - (long)0x18002C, "4.9, p. 112: BMPNB's low byte");

	// The rotation parameter table, in longwords from +00H (6.3, Figure 6.3, p. 156), B's 80H after A's (Figure 6.4,
	// p. 157).
	FIELD(VDP2_FIELDS_RPT_XST, 0x00 / 4, "Figure 6.3, p. 156: +00H");
	FIELD(VDP2_FIELDS_RPT_YST, 0x04 / 4, "Figure 6.3, p. 156: +04H");
	FIELD(VDP2_FIELDS_RPT_ZST, 0x08 / 4, "Figure 6.3, p. 156: +08H");
	FIELD(VDP2_FIELDS_RPT_DXST, 0x0C / 4, "Figure 6.3, p. 156: +0CH");
	FIELD(VDP2_FIELDS_RPT_DYST, 0x10 / 4, "Figure 6.3, p. 156: +10H");
	FIELD(VDP2_FIELDS_RPT_DX, 0x14 / 4, "Figure 6.3, p. 156: +14H");
	FIELD(VDP2_FIELDS_RPT_DY, 0x18 / 4, "Figure 6.3, p. 156: +18H");
	FIELD(VDP2_FIELDS_RPT_A, 0x1C / 4, "Figure 6.3, p. 156: +1CH");
	FIELD(VDP2_FIELDS_RPT_B, 0x20 / 4, "Figure 6.3, p. 156: +20H");
	FIELD(VDP2_FIELDS_RPT_C, 0x24 / 4, "Figure 6.3, p. 156: +24H");
	FIELD(VDP2_FIELDS_RPT_D, 0x28 / 4, "Figure 6.3, p. 156: +28H");
	FIELD(VDP2_FIELDS_RPT_E, 0x2C / 4, "Figure 6.3, p. 156: +2CH");
	FIELD(VDP2_FIELDS_RPT_F, 0x30 / 4, "Figure 6.3, p. 156: +30H");
	FIELD(VDP2_FIELDS_RPT_PX_PY, 0x34 / 4, "Figure 6.3, p. 156: +34H");
	FIELD(VDP2_FIELDS_RPT_PZ, 0x38 / 4, "Figure 6.3, p. 156: +38H");
	FIELD(VDP2_FIELDS_RPT_CX_CY, 0x3C / 4, "Figure 6.3, p. 156: +3CH");
	FIELD(VDP2_FIELDS_RPT_CZ, 0x40 / 4, "Figure 6.3, p. 156: +40H");
	FIELD(VDP2_FIELDS_RPT_MX, 0x44 / 4, "Figure 6.3, p. 156: +44H");
	FIELD(VDP2_FIELDS_RPT_MY, 0x48 / 4, "Figure 6.3, p. 156: +48H");
	FIELD(VDP2_FIELDS_RPT_KX, 0x4C / 4, "Figure 6.3, p. 156: +4CH");
	FIELD(VDP2_FIELDS_RPT_KY, 0x50 / 4, "Figure 6.3, p. 156: +50H");
	FIELD(VDP2_FIELDS_RPT_KAST, 0x54 / 4, "Figure 6.3, p. 156: +54H");
	FIELD(VDP2_FIELDS_RPT_DKAST, 0x58 / 4, "Figure 6.3, p. 156: +58H");
	FIELD(VDP2_FIELDS_RPT_DKAX, 0x5C / 4, "Figure 6.3, p. 156: +5CH");
	FIELD(VDP2_FIELDS_RPT_LONGS, 0x60 / 4, "6.3, p. 155: 60H a table");
	FIELD(VDP2_FIELDS_RPT_B_OFFSET, 0x80, "Figure 6.4, p. 157");
	FIELD(VDP2_FIELDS_RPT_HIGH_SHIFT, 16, "Figure 6.2, p. 153-154: the integer part's word first");
	FIELD(VDP2_FIELDS_RPT_WORD_MASK, 0xFFFF, "Figure 6.3, p. 156");
	FIELD(VDP2_FIELDS_RPTAU_MASK, 0x0007, "6.3, p. 159: RPTA18-16, bits 2-0");
	FIELD(VDP2_FIELDS_RPTAL_MASK, 0xFFFE, "6.3, p. 159: RPTA15-1, bits 15-1");
	FIELD(VDP2_FIELDS_KTCTL_RA_MASK, 0x00FF, "6.4, p. 168-169: A's in bits 4-0");
	FIELD(VDP2_FIELDS_KTCTL_RB_SHIFT, 8, "6.4, p. 168-169: B's in bits 12-8");
	FIELD(VDP2_FIELDS_KTCTL_KDBS, 0x0002, "6.4, p. 169: RxKDBS, bit 1, 1 for one word");
	FIELD(VDP2_FIELDS_KTCTL_FIELDS, 0x001F, "6.4, p. 168-169: RxKTE, RxKDBS, RxKMD1-0, RxKLCE");
	FIELD(VDP2_FIELDS_KTAOS_MASK, 0x7, "6.4, p. 169: RxKTAOS2-0");
	FIELD(VDP2_FIELDS_KTAOF_RB_SHIFT, 8, "6.4, p. 169; p. 365: RBKTAOS2-0, bits 10-8");
	FIELD(VDP2_FIELDS_COEFF_2WORD_SHIFT, 2, "6.4, Figure 6.7, p. 165: 4 bytes");
	FIELD(VDP2_FIELDS_COEFF_1WORD_SHIFT, 1, "6.4, Figure 6.7, p. 165: 2 bytes");
	FIELD(VDP2_FIELDS_KAST_INDEX_MASK, 0xFFFF, "Figure 6.2, p. 154: KAst's 16-bit integer part");
	FIELD(VDP2_FIELDS_COEFF_TRANSPARENT, 0x80000000UL, "6.4, Figure 6.7, p. 165: bit 31");
	FIELD(VDP2_FIELDS_COEFF_LINE_SHIFT, 24, "6.4, Figure 6.7, p. 165: bits 30-24");
	FIELD(VDP2_FIELDS_COEFF_VALUE_MASK, 0x00FFFFFFUL, "6.4, Figure 6.7, p. 165: bits 23-0");
	FIELD(VDP2_FIELDS_COEFF_LINE_ALL, 0x7F, "6.4, Figure 6.7, p. 165: seven line color bits");
}

int
main(void)
{
	check_vram_bank();
	check_rdbs();
	check_pages();
	check_vram_place();
	check_map_unit_place();
	check_plane_pair();
	check_bitmap_map_offset();
	check_character_number();
	check_palette_number();
	check_pnc_supplement();
	check_char_control();
	check_bgon_tpon();
	check_crmd();
	check_word_address();
	check_coefficients();
	check_reduction_step();
	check_rpt_pair();
	check_coeff_perspective();
	check_coeff_scale();
	check_fields();

	unsigned long cases = 0;
	unsigned long failed = 0;

	for (unsigned f = 0; f < F_COUNT; f++) {
		printf("%s: %lu cases, %lu failed\n", NAMES[f], _cases[f], _failed[f]);
		cases += _cases[f];
		failed += _failed[f];
	}

	if (failed != 0) {
		printf("FAIL vdp2_fields: %lu of %lu cases\n", failed, cases);
		return 1;
	}

	printf("ok vdp2_fields: %lu cases\n", cases);
	return 0;
}
