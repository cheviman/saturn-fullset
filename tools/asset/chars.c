/**
 *    Name:         chars.c
 *    Description:  A font's characters file read as UTF-8 (#38), and the UTF-8 decoder satasset's font
 *                  and strings formats share.
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (0.2.0: Shift-JIS files, #696)
 *    Author:       Sebastian Toyos
 */

#include "chars.h"
#include "sjis.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The Unicode Standard 3.9, Table 3-7: UTF-8 Format of Unicode Code Points.
#define UTF8_1BYTE_MAX        0x7F
#define UTF8_2BYTE_FIRST_MIN  0xC2
#define UTF8_2BYTE_FIRST_MAX  0xDF
#define UTF8_CONT_MIN         0x80
#define UTF8_CONT_MAX         0xBF
#define UTF8_3BYTE_E0_FIRST   0xE0
#define UTF8_3BYTE_E0_SECOND_MIN 0xA0
#define UTF8_3BYTE_E0_SECOND_MAX 0xBF
#define UTF8_3BYTE_E1_FIRST_MIN  0xE1
#define UTF8_3BYTE_E1_FIRST_MAX  0xEC
#define UTF8_3BYTE_E1_SECOND_MIN 0x80
#define UTF8_3BYTE_E1_SECOND_MAX 0xBF
#define UTF8_3BYTE_ED_FIRST   0xED
#define UTF8_3BYTE_ED_SECOND_MIN 0x80
#define UTF8_3BYTE_ED_SECOND_MAX 0x9F
#define UTF8_3BYTE_EE_FIRST_MIN  0xEE
#define UTF8_3BYTE_EE_FIRST_MAX  0xEF
#define UTF8_3BYTE_EE_SECOND_MIN 0x80
#define UTF8_3BYTE_EE_SECOND_MAX 0xBF
#define UTF8_4BYTE_F0_FIRST   0xF0
#define UTF8_4BYTE_F0_SECOND_MIN 0x90
#define UTF8_4BYTE_F0_SECOND_MAX 0xBF
#define UTF8_4BYTE_F1_FIRST_MIN  0xF1
#define UTF8_4BYTE_F1_FIRST_MAX  0xF3
#define UTF8_4BYTE_F1_SECOND_MIN 0x80
#define UTF8_4BYTE_F1_SECOND_MAX 0xBF
#define UTF8_4BYTE_F4_FIRST   0xF4
#define UTF8_4BYTE_F4_SECOND_MIN 0x80
#define UTF8_4BYTE_F4_SECOND_MAX 0x8F

// The lead byte's payload by sequence length (5, 4 and 3 bits), and a continuation byte's 6 (Table 3-7).
#define UTF8_MASK_2BYTE       0x1F
#define UTF8_MASK_3BYTE       0x0F
#define UTF8_MASK_4BYTE       0x07
#define UTF8_MASK_CONT        0x3F

#define UTF8_SHIFT_CONT       6

// The control characters a font has no glyph for: C0 (LF and CR aside, which end lines) and DEL with C1
// (chars.h).
#define CTRL_LOW_MAX          0x1F
#define CTRL_HIGH_MIN         0x7F
#define CTRL_HIGH_MAX         0x9F

// The Unicode BOM (U+FEFF) in UTF-8.
#define BOM_BYTE_0            0xEF
#define BOM_BYTE_1            0xBB
#define BOM_BYTE_2            0xBF
#define BOM_LENGTH            3

// The arrays' first size: a font's characters file holds tens of characters, and they double from there.
#define CHARS_FIRST_CAPACITY  16

// Line endings (ASCII).
#define BYTE_LF               0x0A
#define BYTE_CR               0x0D

// The characters files' encoding (chars_encoding_set).
#define UTF8_NAME "utf-8"
static int chars_sjis;

// The code points chars_full_width takes, block by block (UAX #11's W and F).
static const uint32_t FULL_WIDTH[][2] = {
	{ 0x2E80, 0x303E },   // CJK radicals, the ideographic space and punctuation
	{ 0x3041, 0x33FF },   // hiragana, katakana, bopomofo, enclosed and squared CJK
	{ 0x3400, 0x4DBF },   // CJK ideographs, extension A
	{ 0x4E00, 0x9FFF },   // CJK ideographs
	{ 0xF900, 0xFAFF },   // CJK compatibility ideographs
	{ 0xFE30, 0xFE4F },   // CJK compatibility forms
	{ 0xFF01, 0xFF60 },   // full-width forms
	{ 0xFFE0, 0xFFE6 },   // full-width signs
	{ 0x20000, 0x3FFFD }, // the supplementary ideographic planes
};

int
chars_full_width(uint32_t point)
{
	for (size_t i = 0; i < sizeof(FULL_WIDTH) / sizeof(FULL_WIDTH[0]); i++) {
		if (point >= FULL_WIDTH[i][0] && point <= FULL_WIDTH[i][1]) {
			return 1;
		}
	}
	return 0;
}

int
chars_encoding_set(const char *name)
{
	chars_sjis = sjis_named(name, strlen(name));
	return !chars_sjis && strcmp(name, UTF8_NAME) != 0;
}

int
chars_find(const Chars *chars, uint32_t point)
{
	for (int i = 0; i < chars->count; i++) {
		if (chars->points[i] == point) {
			return i;
		}
	}
	return -1;
}

static void
error_path(const char *path)
{
	fprintf(stderr, "satasset: %s: cannot read\n", path);
}

static void
error_pos(const char *path, int line, int column, const char *fmt, ...)
{
	va_list args;
	fprintf(stderr, "satasset: %s:%d:%d: ", path, line, column);
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fprintf(stderr, "\n");
}

// Table 3-7 rows: for a lead byte in [first, last], the sequence length and the allowed range of the
// second byte.
typedef struct {
	int first;
	int last;
	int length;
	int second_min;
	int second_max;
} Utf8Row;

static const Utf8Row utf8_rows[] = {
	{ UTF8_2BYTE_FIRST_MIN,  UTF8_2BYTE_FIRST_MAX,  2, UTF8_CONT_MIN,        UTF8_CONT_MAX        },
	{ UTF8_3BYTE_E0_FIRST,   UTF8_3BYTE_E0_FIRST,   3, UTF8_3BYTE_E0_SECOND_MIN, UTF8_3BYTE_E0_SECOND_MAX },
	{ UTF8_3BYTE_E1_FIRST_MIN, UTF8_3BYTE_E1_FIRST_MAX, 3, UTF8_3BYTE_E1_SECOND_MIN, UTF8_3BYTE_E1_SECOND_MAX },
	{ UTF8_3BYTE_ED_FIRST,   UTF8_3BYTE_ED_FIRST,   3, UTF8_3BYTE_ED_SECOND_MIN, UTF8_3BYTE_ED_SECOND_MAX },
	{ UTF8_3BYTE_EE_FIRST_MIN, UTF8_3BYTE_EE_FIRST_MAX, 3, UTF8_3BYTE_EE_SECOND_MIN, UTF8_3BYTE_EE_SECOND_MAX },
	{ UTF8_4BYTE_F0_FIRST,   UTF8_4BYTE_F0_FIRST,   4, UTF8_4BYTE_F0_SECOND_MIN, UTF8_4BYTE_F0_SECOND_MAX },
	{ UTF8_4BYTE_F1_FIRST_MIN, UTF8_4BYTE_F1_FIRST_MAX, 4, UTF8_4BYTE_F1_SECOND_MIN, UTF8_4BYTE_F1_SECOND_MAX },
	{ UTF8_4BYTE_F4_FIRST,   UTF8_4BYTE_F4_FIRST,   4, UTF8_4BYTE_F4_SECOND_MIN, UTF8_4BYTE_F4_SECOND_MAX },
};

int
utf8_decode(const unsigned char *s, size_t n, uint32_t *point)
{
	if (n < 1) {
		return 0;
	}

	unsigned char b0 = s[0];

	// 1-byte sequence: 0000 0000-0000 007F
	if (b0 <= UTF8_1BYTE_MAX) {
		*point = b0;
		return 1;
	}

	// Find the row matching the lead byte.
	const Utf8Row *row = NULL;
	for (size_t i = 0; i < sizeof(utf8_rows) / sizeof(utf8_rows[0]); i++) {
		if (b0 >= utf8_rows[i].first && b0 <= utf8_rows[i].last) {
			row = &utf8_rows[i];
			break;
		}
	}
	if (!row) {
		return 0;
	}

	if (n < (size_t)row->length) {
		return 0;
	}

	// Check the second byte.
	unsigned char b1 = s[1];
	if (b1 < (unsigned char)row->second_min || b1 > (unsigned char)row->second_max) {
		return 0;
	}

	// Check remaining continuation bytes.
	for (int i = 2; i < row->length; i++) {
		unsigned char b = s[i];
		if (b < UTF8_CONT_MIN || b > UTF8_CONT_MAX) {
			return 0;
		}
	}

	// Build the code point from the lead byte's payload and 6 bits from each continuation.
	uint32_t mask;
	if (row->length == 2) {
		mask = UTF8_MASK_2BYTE;
	} else if (row->length == 3) {
		mask = UTF8_MASK_3BYTE;
	} else {
		mask = UTF8_MASK_4BYTE;
	}

	*point = ((uint32_t)(b0 & mask) << (UTF8_SHIFT_CONT * (row->length - 1)));
	for (int i = 1; i < row->length; i++) {
		*point |= ((uint32_t)(s[i] & UTF8_MASK_CONT) << (UTF8_SHIFT_CONT * (row->length - 1 - i)));
	}
	return row->length;
}

int
utf8_encode(uint32_t point, char *out)
{
	// The lead byte's bits by length, and what the lead holds of the point.
	static const unsigned char leads[UTF8_ENCODED_MAX + 1] = { 0, 0x00, 0xC0, 0xE0, 0xF0 };
	int length = point < 0x80 ? 1 : point < 0x800 ? 2 : point < 0x10000 ? 3 : 4;
	for (int i = length - 1; i > 0; i--) {
		out[i] = (char)(UTF8_CONT_MIN | (point & UTF8_MASK_CONT));
		point >>= UTF8_SHIFT_CONT;
	}
	out[0] = (char)(leads[length] | point);
	return length;
}

static void
chars_clear(Chars *chars)
{
	free(chars->points);
	free(chars->lines);
	free(chars->columns);
	chars->points = NULL;
	chars->lines = NULL;
	chars->columns = NULL;
	chars->count = 0;
}

void
chars_free(Chars *chars)
{
	chars_clear(chars);
}

typedef struct {
	uint32_t point;
	int index;
} SortEntry;

static int
sort_cmp(const void *a, const void *b)
{
	const SortEntry *ea = (const SortEntry *)a;
	const SortEntry *eb = (const SortEntry *)b;
	if (ea->point < eb->point) {
		return -1;
	}
	if (ea->point > eb->point) {
		return 1;
	}
	if (ea->index < eb->index) {
		return -1;
	}
	if (ea->index > eb->index) {
		return 1;
	}
	return 0;
}

static void *
alloc_or_die(size_t size)
{
	void *p = malloc(size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

static void *
grow_or_die(void *old, size_t size)
{
	void *p = realloc(old, size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

int
chars_read(const char *path, Chars *chars)
{
	memset(chars, 0, sizeof(*chars));

	FILE *f = fopen(path, "rb");
	if (!f) {
		error_path(path);
		return 1;
	}

	fseek(f, 0, SEEK_END);
	long file_size = ftell(f);
	if (file_size < 0) {
		fclose(f);
		error_path(path);
		return 1;
	}
	fseek(f, 0, SEEK_SET);

	size_t alloc_size = file_size > 0 ? (size_t)file_size : 1;
	unsigned char *buf = alloc_or_die(alloc_size);

	size_t bytes_read = fread(buf, 1, alloc_size, f);
	fclose(f);
	if (bytes_read != (size_t)file_size) {
		free(buf);
		error_path(path);
		return 1;
	}

	if (chars_sjis) {
		unsigned char *utf8 = (unsigned char *)sjis_to_utf8(path, (const char *)buf, bytes_read, &bytes_read);
		free(buf);
		if (!utf8) {
			return 1;
		}
		buf = utf8;
	}

	size_t offset = 0;

	// Skip BOM at offset 0 only.
	if (bytes_read >= BOM_LENGTH &&
	    buf[0] == BOM_BYTE_0 &&
	    buf[1] == BOM_BYTE_1 &&
	    buf[2] == BOM_BYTE_2) {
		offset = BOM_LENGTH;
	}

	int line = 1;
	int column = 0;
	int count = 0;
	int capacity = 0;

	uint32_t *points = NULL;
	int *lines = NULL;
	int *columns = NULL;
	SortEntry *entries = NULL;

	while (offset < bytes_read) {
		unsigned char b = buf[offset];

		// LF ends the line.
		if (b == BYTE_LF) {
			line++;
			column = 0;
			offset++;
			continue;
		}

		// CR followed by LF is skipped (no column increment).
		if (b == BYTE_CR) {
			if (offset + 1 < bytes_read && buf[offset + 1] == BYTE_LF) {
				offset += 2;
				line++;
				column = 0;
				continue;
			}
			// Lone CR: fall through to be treated as a character.
		}

		// Any other byte sequence is a character.
		column++;
		uint32_t point = 0;
		int len = utf8_decode(buf + offset, bytes_read - offset, &point);

		if (len == 0) {
			error_pos(path, line, column, "byte 0x%02X starts no well-formed UTF-8 sequence", b);
			goto fail;
		}

		// Check for control characters.
		if (point <= CTRL_LOW_MAX ||
		    (point >= CTRL_HIGH_MIN && point <= CTRL_HIGH_MAX)) {
			error_pos(path, line, column, "U+%04X is a control character, not a glyph", (unsigned)point);
			goto fail;
		}

		// Append the character.
		if (count >= capacity) {
			int new_cap = capacity == 0 ? CHARS_FIRST_CAPACITY : capacity * 2;
			points = grow_or_die(points, (size_t)new_cap * sizeof(uint32_t));
			lines = grow_or_die(lines, (size_t)new_cap * sizeof(int));
			columns = grow_or_die(columns, (size_t)new_cap * sizeof(int));
			capacity = new_cap;
		}

		points[count] = point;
		lines[count] = line;
		columns[count] = column;
		count++;

		offset += (size_t)len;
	}

	free(buf);
	buf = NULL;

	if (count == 0) {
		fprintf(stderr, "satasset: %s: no characters\n", path);
		goto fail;
	}

	// Check for duplicates: sort a copy of the indices by code point, ties by index.
	entries = alloc_or_die((size_t)count * sizeof(SortEntry));

	for (int i = 0; i < count; i++) {
		entries[i].point = points[i];
		entries[i].index = i;
	}

	qsort(entries, (size_t)count, sizeof(SortEntry), sort_cmp);

	int dup_found = 0;
	int dup_later_index = -1;
	int dup_earlier_index = -1;

	for (int i = 1; i < count; i++) {
		if (entries[i].point == entries[i - 1].point) {
			if (!dup_found || entries[i].index < dup_later_index) {
				dup_found = 1;
				dup_later_index = entries[i].index;
				dup_earlier_index = entries[i - 1].index;
			}
		}
	}

	if (dup_found) {
		uint32_t dup_point = points[dup_later_index];
		int dup_later_line = lines[dup_later_index];
		int dup_later_col = columns[dup_later_index];
		int dup_earlier_line = lines[dup_earlier_index];
		int dup_earlier_col = columns[dup_earlier_index];
		error_pos(path, dup_later_line, dup_later_col,
		          "U+%04X is already at %d:%d", (unsigned)dup_point,
		          dup_earlier_line, dup_earlier_col);
		goto fail;
	}

	free(entries);
	entries = NULL;

	chars->points = points;
	chars->lines = lines;
	chars->columns = columns;
	chars->count = count;
	return 0;

fail:
	free(buf);
	free(points);
	free(lines);
	free(columns);
	free(entries);
	return 1;
}
