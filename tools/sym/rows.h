/**
 *    Name:         rows.h
 *    Description:  A function's rows for the symbol table: its source lines from DWARF's line rows, and
 *                  how to unwind it from DWARF's call frame information.
 *    Version:      0.1.0
 *    Created:      19-11-2026
 *    Modified:     19-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_ROWS_H
#define SATSYM_ROWS_H

#include <stdbool.h>
#include <stdint.h>

#include "dwarf_frame.h"
#include "dwarf_line.h"
#include "jsym_write.h"

// The code from start up to end (not included) comes from this line of this file.
typedef struct rows_segment {
	uint32_t start;
	uint32_t end;
	uint32_t file;			// index into dwarf_line_t.files
	uint32_t line;			// 0: DWARF's "no source line"
} rows_segment_t;

// Every stretch of code the line programs describe, sorted by start and not overlapping. *out comes
// from malloc and the caller frees it. false: no memory.
bool rows_segments(const dwarf_line_t *lines, rows_segment_t **out, uint32_t *count);

// The line rows of the function at start..end (end not included), with file still DWARF's index.
// *count 0 with *out NULL when no segment with a line touches it. *out comes from malloc and the
// caller frees it. false: no memory.
bool rows_lines(const rows_segment_t *segments, uint32_t segment_count, uint32_t start, uint32_t end,
	jsym_write_line_t **out, uint32_t *count);

// The unwind rows of the function at start..end (end not included). *count 0 with *out NULL when no
// FDE holds the whole function or the table can't encode one of its rules. *out comes from malloc and
// the caller frees it. false: no memory.
bool rows_unwind(const dwarf_frame_t *frames, uint32_t start, uint32_t end,
	jsym_write_unwind_t **out, uint32_t *count);

#endif
