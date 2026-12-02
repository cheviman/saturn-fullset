/**
 *    Name:         jsym_write.h
 *    Description:  The writer of the symbol table jsym.h describes: from the functions with their line
 *                  and unwind rows, the table's bytes.
 *    Version:      0.2.0
 *    Created:      19-11-2026
 *    Modified:     02-12-2026 (#398: the table's version 2, with the inline rows)
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_JSYM_WRITE_H
#define SATSYM_JSYM_WRITE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// From this address to the next row's (or the function's end) the code comes from this line.
typedef struct jsym_write_line {
	uint32_t address;
	uint32_t file;			// index into jsym_write_table_t.files; not read when line is 0
	uint32_t line;			// 0: the code has no source line
} jsym_write_line_t;

// From this address to the next row's (or the function's end) this is how to find the caller's frame.
typedef struct jsym_write_unwind {
	uint32_t address;
	bool cfa_r14;			// the CFA is r14 + cfa_offset, not r15 + cfa_offset
	uint32_t cfa_offset;
	int32_t pr_offset;		// PR was saved at CFA + pr_offset; 0: PR still holds it
	int32_t r14_offset;		// r14 was saved at CFA + r14_offset; 0: r14 unchanged
} jsym_write_unwind_t;

// A range of code: from address, size bytes.
typedef struct jsym_write_range {
	uint32_t address;
	uint32_t size;
} jsym_write_range_t;

// A call GCC inlined into the function (#398).
typedef struct jsym_write_inline {
	uint32_t parent;		// the index of the call it is in, among the function's (before its own), or JSYM_NONE
	const char *name;		// the inlined function's
	uint32_t call_file;		// index into jsym_write_table_t.files; not read when call_line is 0
	uint32_t call_line;		// 0: no line for the call
	jsym_write_range_t *ranges;	// inside the function, none empty
	uint32_t range_count;
} jsym_write_inline_t;

typedef struct jsym_write_function {
	uint32_t start;
	uint32_t size;
	const char *name;
	jsym_write_line_t *lines;	// sorted by address, inside the function; the first one never has line 0
	uint32_t line_count;		// 0: the function has no line rows (JSYM_NONE)
	jsym_write_unwind_t *unwinds;	// sorted by address, inside the function
	uint32_t unwind_count;		// 0: the function has no unwind rows (JSYM_NONE)
	jsym_write_inline_t *inlines;	// each after its parent
	uint32_t inline_count;		// 0: the function has no inline rows (JSYM_NONE)
} jsym_write_function_t;

typedef struct jsym_write_table {
	const jsym_write_function_t *functions;	// sorted by start, not overlapping
	uint32_t function_count;
	const char *const *files;
	uint32_t file_count;
} jsym_write_table_t;

// Writes the table into a block from malloc the caller frees. The same input gives the same bytes. On
// failure (the input breaks one of the rules above, or no memory) it returns false with a message in
// error and leaves *out NULL.
bool jsym_write(const jsym_write_table_t *in, uint8_t **out, uint32_t *out_size,
	char *error, size_t error_size);

#endif
