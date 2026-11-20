/**
 *    Name:         dwarf_line.h
 *    Description:  A reader for DWARF's line number programs (.debug_line, versions 2 to 5): every row
 *                  of every sequence, with the file's full path.
 *    Version:      0.1.0
 *    Created:      18-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_DWARF_LINE_H
#define SATSYM_DWARF_LINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct dwarf_line_row {
	uint32_t address;
	uint32_t file;			// index into dwarf_line_t.files
	uint32_t line;
	bool is_stmt;
	bool end_sequence;		// the row DW_LNE_end_sequence makes: its address is the first one past the sequence
} dwarf_line_row_t;

typedef struct dwarf_line {
	char **files;			// full paths with '/' separators, each one once (the units' tables merged)
	uint32_t file_count;
	dwarf_line_row_t *rows;	// every row of every sequence of every unit, in the order the programs make them
	uint32_t row_count;
} dwarf_line_t;

// Reads every unit of .debug_line. line_str is .debug_line_str and str is .debug_str: both may be NULL
// with size 0 when the ELF has none. On failure it returns false with a message in error and leaves
// out empty; dwarf_line_free is safe on it either way.
bool dwarf_line_read(dwarf_line_t *out,
	const uint8_t *debug_line, size_t debug_line_size,
	const uint8_t *line_str, size_t line_str_size,
	const uint8_t *str, size_t str_size,
	char *error, size_t error_size);
void dwarf_line_free(dwarf_line_t *lines);

#endif
