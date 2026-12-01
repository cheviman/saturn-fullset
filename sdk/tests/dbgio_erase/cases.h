/**
 *    Name:         cases.h
 *    Description:  The cases of dbgio's erase in line test (#383): each writes LINE_TEXT on its console row, puts
 *                  the cursor in a column and erases with ESC [ Ps K. dbgio_erase.py reads this file to work out
 *                  the cells each row must keep.
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DBGIO_ERASE_CASES_H
#define DBGIO_ERASE_CASES_H

// dbgio_erase.py reads this file: the #defines below as they are written, and one CASE line each,
// X(name, column, ps), with ps CASE_PS_NONE or 0 to 2.
//
// Case i is on the console's row CASE_ROW_FIRST + i (counting from 0). main.c writes LINE_TEXT from column 0,
// moves the cursor to the case's column (counting from 0) and sends ESC [ ps K, or ESC [ K for
// CASE_PS_NONE. Erase in line (ECMA-48, 5th edition, 8.3.41, EL) erases, with the cursor in column c:
//   ps 0 (and none): c to the end of the line, both included;
//   ps 1: the start of the line to c, both included;
//   ps 2: the whole line.
// An erased cell holds the font's glyph 0, as a cleared page (the console's '\0').
#define CASE_ROW_FIRST		2
#define CASE_PS_NONE		(-1)
#define LINE_TEXT		"ABCDEFGHIJKL"

// The row after the cases: main.c writes DONE_TEXT there once every case is done, so a program that stopped on
// one (address 0 before #383's fix) is told apart from a wrong erase.
#define DONE_TEXT		"done"

#define CASES(X) \
	X(el0_col0,	0,	0) \
	X(el0_col5,	5,	0) \
	X(el0_last,	11,	0) \
	X(el_none_col5,	5,	CASE_PS_NONE) \
	X(el1_col0,	0,	1) \
	X(el1_col5,	5,	1) \
	X(el1_last,	11,	1) \
	X(el2_col0,	0,	2) \
	X(el2_col5,	5,	2)

// The control disc (DBGIO_ERASE_CONTROL=1) writes CONTROL_CHAR in column CONTROL_COLUMN of case CONTROL_NAME's
// row after its erase, a cell the erase must leave empty: dbgio_erase.py --control must fail on that cell only.
#define CONTROL_NAME		el0_col5
#define CONTROL_COLUMN		7
#define CONTROL_CHAR		'Z'

#endif /* DBGIO_ERASE_CASES_H */
