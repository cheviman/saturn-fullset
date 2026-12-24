/**
 *    Name:         sjis.c
 *    Description:  Shift-JIS text into UTF-8 (#696), from Windows code page 932's table (sjis_table.inc).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Code page 932 and not JIS X 0201's bare Shift-JIS: it is what the tools that name their files "Shift_JIS" write
 *    (the WHATWG's Encoding Standard decodes that name so too), and its bytes 5CH and 7EH are '\' and '~', where JIS X
 *    0201 has the yen sign and the overline: a PO file's escapes need the backslash (docs/decisions.md).
 */

#include "sjis.h"
#include "chars.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// One byte: ASCII, and JIS X 0201's half-width katakana, A1H to DFH, which are U+FF61 to U+FF9F.
#define ASCII_MAX 0x7F
#define KANA_FIRST 0xA1
#define KANA_LAST 0xDF
#define KANA_POINT 0xFF61
// Two bytes: a lead of 81H to 9FH or E0H to FCH, and a trail of 40H to FCH (7FH never is one: the table has 0 there).
#define LEAD_LOW_FIRST 0x81
#define LEAD_LOW_LAST 0x9F
#define LEAD_HIGH_FIRST 0xE0
#define LEAD_HIGH_LAST 0xFC
#define LEAD_LOW_COUNT (LEAD_LOW_LAST - LEAD_LOW_FIRST + 1)
#define LEADS (LEAD_LOW_COUNT + LEAD_HIGH_LAST - LEAD_HIGH_FIRST + 1)
#define TRAIL_FIRST 0x40
#define TRAIL_LAST 0xFC
#define TRAILS (TRAIL_LAST - TRAIL_FIRST + 1)
// The most UTF-8 bytes a byte of Shift-JIS becomes: a half-width katakana's three (every character is under U+10000).
#define UTF8_MOST 3

static const uint16_t TABLE[LEADS][TRAILS] = {
#include "sjis_table.inc"
};

static const char *const NAMES[] = { "shift_jis", "shift-jis", "sjis", "x-sjis", "cp932", "ms932", "windows-31j" };

int
sjis_named(const char *name, size_t len)
{
	for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
		size_t k = 0;
		while (k < len && NAMES[i][k]) {
			char c = name[k];
			c = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
			if (c != NAMES[i][k]) {
				break;
			}
			k++;
		}
		if (k == len && NAMES[i][k] == '\0') {
			return 1;
		}
	}
	return 0;
}

// The character at s (left bytes, one at least): its bytes, 1 or 2, or 0 when they are no character of the code page.
static int
sjis_decode(const unsigned char *s, size_t left, uint32_t *point)
{
	if (s[0] <= ASCII_MAX) {
		*point = s[0];
		return 1;
	}
	if (s[0] >= KANA_FIRST && s[0] <= KANA_LAST) {
		*point = (uint32_t)(KANA_POINT + s[0] - KANA_FIRST);
		return 1;
	}
	int row = (s[0] >= LEAD_LOW_FIRST && s[0] <= LEAD_LOW_LAST) ? s[0] - LEAD_LOW_FIRST :
		(s[0] >= LEAD_HIGH_FIRST && s[0] <= LEAD_HIGH_LAST) ? LEAD_LOW_COUNT + s[0] - LEAD_HIGH_FIRST : -1;
	if (row < 0 || left < 2 || s[1] < TRAIL_FIRST || s[1] > TRAIL_LAST) {
		return 0;
	}
	*point = TABLE[row][s[1] - TRAIL_FIRST];
	return *point ? 2 : 0;
}

char *
sjis_to_utf8(const char *path, const char *in, size_t n, size_t *out_n)
{
	const unsigned char *s = (const unsigned char *)in;
	char *out = (char *)malloc(n * UTF8_MOST + 1);
	if (!out) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	size_t o = 0;
	int line = 1;
	int column = 1;
	for (size_t i = 0; i < n; column++) {
		uint32_t point = 0;
		int len = sjis_decode(s + i, n - i, &point);
		if (len == 0) {
			fprintf(stderr, "satasset: %s:%d:%d: byte 0x%02X starts no Shift-JIS character\n", path, line, column, s[i]);
			free(out);
			return NULL;
		}
		i += (size_t)len;
		o += (size_t)utf8_encode(point, out + o);
		if (point == '\n') {
			line++;
			column = 0;
		}
	}
	out[o] = '\0';
	*out_n = o;
	return out;
}
