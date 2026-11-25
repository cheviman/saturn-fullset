/* -*- mode: c -*- */

/**
 *    Name:         utf8.inc
 *    Description:  The debug console's UTF-8 decoder (#38): the bytes a program prints become the default
 *                  font's glyphs, code page 437's layout, before the VT100 parser sees them. cons.c holds
 *                  the state and gives the two ways out, ASCII to the parser and a glyph to the screen.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

// What a valid sequence draws when code page 437 lacks its character.
#define UTF8_GLYPH_MISSING	'?'

// Below 0x80 a byte is an ASCII character of its own (UTF-8's one-byte form) and goes to the parser.
#define UTF8_ASCII_END		0x80

// A continuation byte's range and the 6 bits it carries (The Unicode Standard, chapter 3, 3.9, Table 3-7,
// "Well-Formed UTF-8 Byte Sequences").
#define UTF8_CONT_MIN		0x80
#define UTF8_CONT_MAX		0xBF
#define UTF8_CONT_BITS		6
#define UTF8_CONT_MASK		0x3F

// The bytes of a sequence held until it completes: the longest (Table 3-7) is a lead byte and 3
// continuation bytes, and the third continuation byte completes it instead of being held.
#define UTF8_HELD_MAX		3

// Code page 437's characters 0x80-0xFF in Unicode, from Unicode's own mapping of it:
// https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/PC/CP437.TXT (as Python's cp437 codec, generated
// from that file, carries it; sdk/tests/dbgio_utf8 checks the table against that codec). The default font
// (font/default_font.c) has code page 437's layout, so the byte is the glyph. 0x00-0x7F are ASCII in the
// mapping: they never reach this table.
//ok, 24-11-2026
#define CP437_HIGH_FIRST	0x80
#define CP437_HIGH_COUNT	128

static const uint16_t _cp437_high[CP437_HIGH_COUNT] = {
	0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,	// 0x80
	0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,	// 0x88
	0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,	// 0x90
	0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,	// 0x98
	0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,	// 0xA0
	0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,	// 0xA8
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,	// 0xB0
	0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,	// 0xB8
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,	// 0xC0
	0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,	// 0xC8
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,	// 0xD0
	0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,	// 0xD8
	0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,	// 0xE0
	0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,	// 0xE8
	0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,	// 0xF0
	0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0	// 0xF8
};

// The well-formed lead bytes of Table 3-7, one row a range: the payload bits of the lead byte, how many
// continuation bytes follow, and the range the first of them must be in. That first range is what keeps
// out overlong forms (E0, F0), surrogates (ED) and code points past U+10FFFF (F4); the other continuation
// bytes take UTF8_CONT_MIN-UTF8_CONT_MAX. 0x80-0xC1 and 0xF5-0xFF start no sequence.
//ok, 24-11-2026
typedef struct {
	uint8_t first;
	uint8_t last;
	uint8_t mask;
	uint8_t cont_count;
	uint8_t cont_min;
	uint8_t cont_max;
} utf8_lead_t;

static const utf8_lead_t _utf8_leads[] = {
	{ 0xC2, 0xDF, 0x1F, 1, 0x80, 0xBF },	// U+0080-U+07FF
	{ 0xE0, 0xE0, 0x0F, 2, 0xA0, 0xBF },	// U+0800-U+0FFF
	{ 0xE1, 0xEC, 0x0F, 2, 0x80, 0xBF },	// U+1000-U+CFFF
	{ 0xED, 0xED, 0x0F, 2, 0x80, 0x9F },	// U+D000-U+D7FF
	{ 0xEE, 0xEF, 0x0F, 2, 0x80, 0xBF },	// U+E000-U+FFFF
	{ 0xF0, 0xF0, 0x07, 3, 0x90, 0xBF },	// U+10000-U+3FFFF
	{ 0xF1, 0xF3, 0x07, 3, 0x80, 0xBF },	// U+40000-U+FFFFF
	{ 0xF4, 0xF4, 0x07, 3, 0x80, 0x8F }	// U+100000-U+10FFFF
};

#define UTF8_LEAD_COUNT		(sizeof(_utf8_leads) / sizeof(_utf8_leads[0]))

typedef void (*utf8_ascii_t)(uint8_t ch);
typedef void (*utf8_glyph_t)(uint8_t glyph);

typedef struct {
	uint8_t held[UTF8_HELD_MAX];	// the sequence's bytes read so far, lead first
	uint8_t held_count;
	uint8_t cont_left;		// continuation bytes still to come; 0 between sequences
	uint8_t cont_min;		// the range the next continuation byte must be in
	uint8_t cont_max;
	uint32_t code_point;
} utf8_t;

static void
_utf8_init(utf8_t *utf8)
{
	utf8->held_count = 0;
	utf8->cont_left = 0;
}

// The glyph of a valid sequence's character: its byte in code page 437, else UTF8_GLYPH_MISSING. A linear
// search: 128 entries, only for characters past ASCII.
static uint8_t
_utf8_cp437_glyph(uint32_t code_point)
{
	for (uint32_t i = 0; i < CP437_HIGH_COUNT; i++) {
		if (_cp437_high[i] == code_point) {
			return CP437_HIGH_FIRST + i;
		}
	}

	return UTF8_GLYPH_MISSING;
}

// The held bytes of a sequence that broke, or that a flush cut short: each is drawn as its own glyph, as
// any byte that is not UTF-8 is, so a program that prints "\x82" still gets code page 437's é.
//ok, 24-11-2026
static void
_utf8_held_draw(utf8_t *utf8, utf8_glyph_t glyph)
{
	for (uint32_t i = 0; i < utf8->held_count; i++) {
		glyph(utf8->held[i]);
	}

	_utf8_init(utf8);
}

// One byte in. A sequence is taken whole or not at all: at the first byte that can't continue it, the
// bytes held so far are drawn one by one and that byte starts over, the rule Unicode calls maximal subparts
// (3.9) with each byte kept instead of one U+FFFD. Python's UTF-8 decoder splits a broken sequence at the
// same bytes, which is what the test's oracle uses. ASCII goes to the parser; a character past ASCII is
// drawn at once, also inside an escape sequence, since the parser is fed ASCII alone.
//ok, 24-11-2026
static void
_utf8_byte(utf8_t *utf8, uint8_t byte, utf8_ascii_t ascii, utf8_glyph_t glyph)
{
	if (utf8->cont_left > 0) {
		if ((byte >= utf8->cont_min) && (byte <= utf8->cont_max)) {
			utf8->code_point = (utf8->code_point << UTF8_CONT_BITS) | (byte & UTF8_CONT_MASK);
			utf8->cont_left--;

			if (utf8->cont_left == 0) {
				_utf8_init(utf8);
				glyph(_utf8_cp437_glyph(utf8->code_point));
				return;
			}

			utf8->held[utf8->held_count++] = byte;
			utf8->cont_min = UTF8_CONT_MIN;
			utf8->cont_max = UTF8_CONT_MAX;
			return;
		}

		_utf8_held_draw(utf8, glyph);
	}

	if (byte < UTF8_ASCII_END) {
		ascii(byte);
		return;
	}

	for (uint32_t i = 0; i < UTF8_LEAD_COUNT; i++) {
		const utf8_lead_t * const lead = &_utf8_leads[i];

		if ((byte >= lead->first) && (byte <= lead->last)) {
			utf8->held[0] = byte;
			utf8->held_count = 1;
			utf8->cont_left = lead->cont_count;
			utf8->cont_min = lead->cont_min;
			utf8->cont_max = lead->cont_max;
			utf8->code_point = byte & lead->mask;
			return;
		}
	}

	glyph(byte);
}
