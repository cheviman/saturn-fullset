/**
 *    Name:         cases.h
 *    Description:  The cases of the dbgio UTF-8 test (#38): what main.c prints, one case a console row, and
 *                  what dbgio_utf8.py reads back to work out each row's glyphs by itself.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DBGIO_UTF8_CASES_H
#define DBGIO_UTF8_CASES_H

// dbgio_utf8.py reads this file: one CASE line each, X(name, mode, text), the text one or more C string
// literals with no escape but \xHH, and each \xHH ends its literal, so it can't swallow the next character.
// The file is UTF-8 and GCC keeps a literal's UTF-8 bytes as they are.
//
// Case i is printed at the console's row CASE_ROW_FIRST + i (counting from 0), column 0. CASE_WHOLE prints
// the text with one dbgio_puts; CASE_BYTES with one dbgio_puts a byte, so a sequence arrives split. Each
// case ends with a dbgio_flush.
#define CASE_ROW_FIRST		2
#define CASE_WHOLE		0
#define CASE_BYTES		1

#define CASES(X) \
	X(ascii,	CASE_WHOLE,	"Janus 0123 ~!") \
	X(accents,	CASE_WHOLE,	"áéíóúüñ¿¡ÁÉÍÓÚÜÑ") \
	X(raw_byte,	CASE_WHOLE,	"\x82") \
	X(missing,	CASE_WHOLE,	"ã") \
	X(three_bytes,	CASE_WHOLE,	"≡╔═╗€") \
	X(four_bytes,	CASE_WHOLE,	"😀") \
	X(nbsp,		CASE_WHOLE,	"\xC2\xA0") \
	X(c1_utf8,	CASE_WHOLE,	"\xC2\x82") \
	X(c1_raw,	CASE_WHOLE,	"\x9B" "1m") \
	X(overlong,	CASE_WHOLE,	"\xC0\xAF") \
	X(surrogate,	CASE_WHOLE,	"\xED\xA0\x80") \
	X(truncated,	CASE_WHOLE,	"\xE2\x82" "A") \
	X(above_max,	CASE_WHOLE,	"\xF4\x90\x80\x80") \
	X(never_lead,	CASE_WHOLE,	"\xF5\xFF") \
	X(split,	CASE_BYTES,	"é") \
	X(pending,	CASE_WHOLE,	"\xC3") \
	X(done,		CASE_WHOLE,	"done")

// The control disc (DBGIO_UTF8_CONTROL=1) prints this in place of case `missing`'s text: a character the
// default font has, so dbgio_utf8.py --control must fail on that case's first cell and nowhere else.
#define CASE_CONTROL_NAME	missing
#define CASE_CONTROL_TEXT	"ä"

#endif /* DBGIO_UTF8_CASES_H */
