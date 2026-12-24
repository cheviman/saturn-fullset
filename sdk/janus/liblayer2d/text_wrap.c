/**
 *    Name:         text_wrap.c
 *    Description:  A string broken into lines of a width (#696), by the rules of Japanese text: text.h's text_wrap.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <string.h>

#include "text.h"
#include "text-internal.h"

typedef struct _range {
	uint16_t first;
	uint16_t last;
} _range_t;

// The characters no line begins with (JIS X 4051's; UAX #14's classes CL, CP, EX, IS, NS and CJ among code page 932's
// characters and ASCII's), ascending.
static const _range_t _never_first[] = {
	{ 0x0021, 0x0021 }, { 0x0029, 0x0029 }, { 0x002C, 0x002C }, { 0x002E, 0x002E }, // ! ) , .
	{ 0x003A, 0x003B }, { 0x003F, 0x003F }, { 0x005D, 0x005D }, { 0x007D, 0x007D }, // : ; ? ] }
	{ 0x00BB, 0x00BB }, { 0x2019, 0x2019 }, { 0x201D, 0x201D },                     // the closing quotes
	{ 0x3001, 0x3002 }, { 0x3005, 0x3005 },                                         // the comma, the full stop, 3005
	{ 0x3009, 0x3009 }, { 0x300B, 0x300B }, { 0x300D, 0x300D }, { 0x300F, 0x300F }, // the closing brackets
	{ 0x3011, 0x3011 }, { 0x3015, 0x3015 }, { 0x3017, 0x3017 }, { 0x3019, 0x3019 },
	{ 0x301C, 0x301C }, { 0x301F, 0x301F },                                         // the wave dash, the low quote
	{ 0x3041, 0x3041 }, { 0x3043, 0x3043 }, { 0x3045, 0x3045 }, { 0x3047, 0x3047 }, // the small hiragana
	{ 0x3049, 0x3049 }, { 0x3063, 0x3063 }, { 0x3083, 0x3083 }, { 0x3085, 0x3085 },
	{ 0x3087, 0x3087 }, { 0x308E, 0x308E }, { 0x3095, 0x3096 },
	{ 0x309B, 0x309E },                                                             // the sound and iteration marks
	{ 0x30A0, 0x30A1 }, { 0x30A3, 0x30A3 }, { 0x30A5, 0x30A5 }, { 0x30A7, 0x30A7 }, // the small katakana
	{ 0x30A9, 0x30A9 }, { 0x30C3, 0x30C3 }, { 0x30E3, 0x30E3 }, { 0x30E5, 0x30E5 },
	{ 0x30E7, 0x30E7 }, { 0x30EE, 0x30EE }, { 0x30F5, 0x30F6 },
	{ 0x30FB, 0x30FE },                                                             // the middle dot, the long sound
	{ 0x31F0, 0x31FF },                                                             // the small katakana for Ainu
	{ 0xFF01, 0xFF01 }, { 0xFF09, 0xFF09 }, { 0xFF0C, 0xFF0C }, { 0xFF0E, 0xFF0E }, // the full-width ones of ASCII's
	{ 0xFF1A, 0xFF1B }, { 0xFF1F, 0xFF1F }, { 0xFF3D, 0xFF3D }, { 0xFF5D, 0xFF5E },
	{ 0xFF61, 0xFF61 }, { 0xFF63, 0xFF65 }, { 0xFF67, 0xFF70 }, { 0xFF9E, 0xFF9F }  // the half-width ones
};

// The characters no line ends with: the opening marks (UAX #14's class OP).
static const _range_t _never_last[] = {
	{ 0x0028, 0x0028 }, { 0x005B, 0x005B }, { 0x007B, 0x007B }, { 0x00AB, 0x00AB }, { 0x2018, 0x2018 },
	{ 0x201C, 0x201C }, { 0x3008, 0x3008 }, { 0x300A, 0x300A }, { 0x300C, 0x300C }, { 0x300E, 0x300E },
	{ 0x3010, 0x3010 }, { 0x3014, 0x3014 }, { 0x3016, 0x3016 }, { 0x3018, 0x3018 }, { 0x301D, 0x301D },
	{ 0xFF08, 0xFF08 }, { 0xFF3B, 0xFF3B }, { 0xFF5B, 0xFF5B }, { 0xFF62, 0xFF62 }
};

// The characters a line may be broken beside with no space: the kana, the ideographs, the full-width and half-width
// forms (UAX #14's class ID, and the classes above beside it).
static const _range_t _breakable[] = {
	{ 0x2E80, 0xA4CF }, { 0xF900, 0xFAFF }, { 0xFE30, 0xFE4F }, { 0xFF01, 0xFFEF }
};

#define _RANGES(table) (table), (sizeof(table) / sizeof((table)[0]))
// The BMP's last: the ideographs past it (planes 2 and 3) are breakable, and in neither other table.
#define _BMP_LAST 0xFFFF
#define _IDEOGRAPHIC_PLANES_FIRST 0x20000

#define _SPACE 0x20
#define _IDEOGRAPHIC_SPACE 0x3000

static bool
_in(const _range_t *ranges, uint32_t count, uint32_t point)
{
	for (uint32_t i = 0; (i < count) && (point >= ranges[i].first); i++) {
		if (point <= ranges[i].last) {
			return true;
		}
	}
	return false;
}

static inline bool
_is_space(uint32_t point)
{
	return (point == _SPACE) || (point == _IDEOGRAPHIC_SPACE);
}

static inline bool
_is_breakable(uint32_t point)
{
	return (point <= _BMP_LAST) ? _in(_RANGES(_breakable), point) : (point >= _IDEOGRAPHIC_PLANES_FIRST);
}

// Whether a line may end between two characters with no space there.
static bool
_may_break(uint32_t before, uint32_t after)
{
	return (_is_breakable(before) || _is_breakable(after)) && !_in(_RANGES(_never_last), before) &&
	    !_in(_RANGES(_never_first), after);
}

bool
text_wrap(const text_font_t *font, uint8_t spacing, const char *utf8, uint16_t width, char *out, size_t size)
{
	assert((font != NULL) && (utf8 != NULL) && (out != NULL) && (size > 0));

	size_t length = 0;
	// The line being built: its first byte in out, and the pen and the character after its last one.
	size_t line = 0;
	uint32_t pen = 0;
	uint32_t before = TEXT_LINE_FEED;
	// The last place it may end at: the bytes at end up to next are the spaces an LF replaces, and the pen is at
	// next_pen after them. None while next is the line's own first byte.
	size_t end = 0;
	size_t next = 0;
	uint32_t next_pen = 0;
	// Where the spaces just before the pen begin.
	size_t spaces = 0;

	while (*utf8 != '\0') {
		uint32_t point;
		const char * const after = text_utf8_next(utf8, &point);
		const size_t bytes = (size_t)(after - utf8);

		if (point == TEXT_LINE_FEED) {
			if ((length + 1) >= size) {
				break;
			}
			out[length++] = '\n';
			line = end = next = length;
			pen = next_pen = 0;
			before = point;
			utf8 = after;
			continue;
		}

		const int32_t glyph = text_glyph_get(font, point);
		const uint32_t advance = text_glyph_advance(font, glyph, spacing);
		const uint32_t dots = advance - ((font->widths != NULL) ? spacing : 0);

		if (_is_space(point)) {
			// The spaces of a line's end hang past it: they are dropped with it.
			if (!_is_space(before)) {
				spaces = length;
			}
		} else if (length > line) {
			if (_is_space(before)) {
				// Spaces a line begins with are its own: no place to end it.
				if ((spaces > line) && !_in(_RANGES(_never_first), point)) {
					end = spaces;
					next = length;
					next_pen = pen;
				}
			} else if (_may_break(before, point)) {
				end = next = length;
				next_pen = pen;
			}
			while (((pen + dots) > width) && (length > line)) {
				// Its last place, or here when it had none.
				if (next == line) {
					end = (_is_space(before) && (spaces > line)) ? spaces : length;
					next = length;
					next_pen = pen;
				}
				if ((end == next) && ((length + 1) >= size)) {
					out[length] = '\0';
					return false;
				}
				memmove(&out[end + 1], &out[next], length - next);
				length = length - next + end + 1;
				out[end] = '\n';
				line = end + 1;
				// The spaces before the pen move with their line, or were the ones dropped.
				spaces = (spaces > next) ? (spaces - next + line) : line;
				end = next = line;
				pen -= next_pen;
				next_pen = 0;
			}
		}

		if ((length + bytes) >= size) {
			break;
		}
		memcpy(&out[length], utf8, bytes);
		length += bytes;
		pen += advance;
		before = point;
		utf8 = after;
	}
	out[length] = '\0';
	return *utf8 == '\0';
}
