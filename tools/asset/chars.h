/**
 *    Name:         chars.h
 *    Description:  A font's characters file read as UTF-8 (#38): the code points in the order the sheet draws
 *                  their glyphs, each with where it is in the file, for satasset's font and strings formats.
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (0.2.0: Shift-JIS files, and the characters a font draws in a whole glyph, #696)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_CHARS_H
#define SATASSET_CHARS_H

#include <stddef.h>
#include <stdint.h>

// The characters of a font, in the file's order: points[i] is the character of glyph i.
typedef struct {
	uint32_t *points;
	int *lines;      // the line each is on, from 1
	int *columns;    // its column on that line, counted in characters, from 1
	int count;
} Chars;

// Decodes the well-formed UTF-8 sequence at s (n bytes left, n > 0): returns its length (1 to 4) and sets
// *point, or 0 when the bytes at s start no well-formed sequence (The Unicode Standard, 3.9, Table 3-7: no
// overlong form, no surrogate, nothing past U+10FFFF, no sequence cut short).
int utf8_decode(const unsigned char *s, size_t n, uint32_t *point);

// Reads path, fills chars and returns 0; or prints "satasset: <path>:<line>:<column>: <why>" (or
// "satasset: <path>: <why>" when no place applies) to stderr and returns 1. A UTF-8 byte order mark at the
// file's start is skipped; LF and CR LF end a line and are not characters; every other character is one,
// a space among them. Refused: bytes that are not well-formed UTF-8, a control character (U+0000-U+001F
// other than LF, U+007F-U+009F; a CR not followed by LF is one), a character already in the file (the
// message names where), and a file with no characters.
//
// After chars_encoding_set("shift_jis") the file is Shift-JIS (sjis.h) and is read as the UTF-8 it says.
int chars_read(const char *path, Chars *chars);

// The encoding of the characters files read from here on: "utf-8" (what it is to begin with) or one of Shift-JIS's
// names. 0, or 1 when name is neither.
int chars_encoding_set(const char *name);

// Where point is in chars, or -1.
int chars_find(const Chars *chars, uint32_t point);

// 1 for a character whose glyph takes the whole width of its cell whatever its dots reach: the full-width forms, the
// kana, the CJK ideographs and their punctuation (The Unicode Standard Annex #11, East Asian Width W and F, in the
// blocks code page 932 and Japanese fonts have). Its half-width counterpart takes what its dots do.
int chars_full_width(uint32_t point);

void chars_free(Chars *chars);

// The most bytes utf8_encode writes.
#define UTF8_ENCODED_MAX 4
// Writes point's UTF-8 at out (The Unicode Standard, 3.9, Table 3-6) and returns its length.
int utf8_encode(uint32_t point, char *out);

#endif
