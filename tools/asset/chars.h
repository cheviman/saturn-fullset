/**
 *    Name:         chars.h
 *    Description:  A font's characters file read as UTF-8 (#38): the code points in the order the sheet draws
 *                  their glyphs, each with where it is in the file, for satasset's font and strings formats.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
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
int chars_read(const char *path, Chars *chars);

void chars_free(Chars *chars);

#endif
