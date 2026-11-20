/**
 *    Name:         rows.c
 *    Description:  The rows of a function for the symbol table: its source lines from DWARF's line
 *                  rows, and how to unwind it from DWARF's call frame information.
 *    Version:      0.1.0
 *    Created:      19-11-2026
 *    Modified:     19-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rows.h"

// The SH-2's stack pointer is register 15 and its frame pointer is register 14; these are their
// DWARF register numbers (the SH-2's DWARF register map, fixed by the compiler's target).
#define SH2_SP_REG	15u
#define SH2_FP_REG	14u

// The arrays double from here.
#define LINES_FIRST_CAPACITY	8u

// A segment's order in the sort: the row index in dwarf_line_t.rows that made it. Ties in start are
// broken by this, keeping the order .debug_line gives them (the earlier sequence wins).
typedef struct rows_sort_key {
	rows_segment_t segment;
	uint32_t order;
} rows_sort_key_t;

static int rows_sort_compare(const void *a, const void *b)
{
	const rows_sort_key_t *x = (const rows_sort_key_t *)a;
	const rows_sort_key_t *y = (const rows_sort_key_t *)b;

	if (x->segment.start < y->segment.start)
		return -1;
	if (x->segment.start > y->segment.start)
		return 1;
	if (x->order < y->order)
		return -1;
	if (x->order > y->order)
		return 1;
	return 0;
}

bool rows_segments(const dwarf_line_t *lines, rows_segment_t **out, uint32_t *count)
{
	rows_sort_key_t *keys = NULL;
	uint32_t key_count = 0;
	uint32_t key_capacity = 0;
	uint32_t i;
	uint32_t kept = 0;
	uint32_t last_end = 0;
	bool have_last = false;
	rows_segment_t *result = NULL;

	*out = NULL;
	*count = 0;

	if (lines == NULL || lines->rows == NULL || lines->row_count == 0)
		return true;

	key_capacity = 16;
	keys = (rows_sort_key_t *)malloc((size_t)key_capacity * sizeof(rows_sort_key_t));
	if (keys == NULL)
		return false;

	for (i = 0; i + 1 < lines->row_count; i++) {
		const dwarf_line_row_t *row = &lines->rows[i];
		const dwarf_line_row_t *next = &lines->rows[i + 1];

		// A row holds up to the next row of its sequence (addr2line's rule, measured on two
		// programs); the end_sequence row ends the sequence, so it makes no segment, and a row
		// whose next address is not greater makes an empty range (of several rows at the same
		// address the last one wins, since the earlier ones make empty ranges).
		if (row->end_sequence || next->address <= row->address)
			continue;

		if (key_count == key_capacity) {
			rows_sort_key_t *grown;

			key_capacity *= 2;
			grown = (rows_sort_key_t *)realloc(keys, (size_t)key_capacity * sizeof(rows_sort_key_t));
			if (grown == NULL) {
				free(keys);
				return false;
			}
			keys = grown;
		}

		keys[key_count].segment.start = row->address;
		keys[key_count].segment.end = next->address;
		keys[key_count].segment.file = row->file;
		keys[key_count].segment.line = row->line;
		keys[key_count].order = i;
		key_count++;
	}

	if (key_count == 0) {
		free(keys);
		return true;
	}

	qsort(keys, (size_t)key_count, sizeof(rows_sort_key_t), rows_sort_compare);

	result = (rows_segment_t *)malloc((size_t)key_count * sizeof(rows_segment_t));
	if (result == NULL) {
		free(keys);
		return false;
	}

	for (i = 0; i < key_count; i++) {
		rows_segment_t seg = keys[i].segment;

		//? Which of two overlapping sequences addr2line picks was not measured; the earlier
		// start wins here, and of two with the same start the one that comes first in
		// .debug_line.
		if (have_last && seg.start < last_end)
			seg.start = last_end;
		if (seg.start >= seg.end)
			continue;

		result[kept++] = seg;
		last_end = seg.end;
		have_last = true;
	}

	free(keys);

	if (kept == 0) {
		free(result);
		return true;
	}

	*out = result;
	*count = kept;
	return true;
}

static bool lines_push(jsym_write_line_t **rows, uint32_t *count, uint32_t *capacity, uint32_t address,
	uint32_t file, uint32_t line)
{
	if (*count == *capacity) {
		jsym_write_line_t *grown;
		uint32_t new_capacity;

		if (*capacity == 0)
			new_capacity = LINES_FIRST_CAPACITY;
		else
			new_capacity = *capacity * 2;

		if (new_capacity < *capacity)
			return false;

		if ((size_t)new_capacity * sizeof(jsym_write_line_t) / sizeof(jsym_write_line_t) != (size_t)new_capacity)
			return false;

		grown = (jsym_write_line_t *)realloc(*rows, (size_t)new_capacity * sizeof(jsym_write_line_t));
		if (grown == NULL) {
			free(*rows);
			*rows = NULL;
			return false;
		}
		*rows = grown;
		*capacity = new_capacity;
	}

	(*rows)[*count].address = address;
	(*rows)[*count].file = file;
	(*rows)[*count].line = line;
	(*count)++;
	return true;
}

bool rows_lines(const rows_segment_t *segments, uint32_t segment_count, uint32_t start, uint32_t end,
	jsym_write_line_t **out, uint32_t *count)
{
	jsym_write_line_t *rows = NULL;
	uint32_t row_count = 0;
	uint32_t row_capacity = 0;
	uint32_t lo, hi, mid, i;
	uint32_t cur;
	uint32_t state_line = 0;
	uint32_t state_file = 0;
	bool have_file = false;

	*out = NULL;
	*count = 0;

	if (start >= end || segments == NULL || segment_count == 0)
		return true;

	// The first segment whose end > start: everything before it ends at or below start, so it
	// holds no address of the function.
	lo = 0;
	hi = segment_count;
	while (lo < hi) {
		mid = lo + (hi - lo) / 2;
		if (segments[mid].end <= start)
			lo = mid + 1;
		else
			hi = mid;
	}

	cur = start;
	for (i = lo; i < segment_count && segments[i].start < end; i++) {
		const rows_segment_t *seg = &segments[i];
		uint32_t a;
		uint32_t b;

		if (seg->start > start)
			a = seg->start;
		else
			a = start;

		if (a > cur && state_line != 0) {
			if (!lines_push(&rows, &row_count, &row_capacity, cur, state_file, 0))
				return false;
			state_line = 0;
		}

		if (seg->line == 0) {
			if (state_line != 0) {
				if (!lines_push(&rows, &row_count, &row_capacity, a, state_file, 0))
					return false;
				state_line = 0;
			}
		} else {
			if (state_line != seg->line || !have_file || state_file != seg->file) {
				if (!lines_push(&rows, &row_count, &row_capacity, a, seg->file, seg->line))
					return false;
				state_line = seg->line;
				state_file = seg->file;
				have_file = true;
			}
		}

		if (seg->end < end)
			b = seg->end;
		else
			b = end;
		cur = b;
	}

	if (cur < end && state_line != 0) {
		if (!lines_push(&rows, &row_count, &row_capacity, cur, state_file, 0))
			return false;
	}

	if (row_count == 0) {
		free(rows);
		return true;
	}

	*out = rows;
	*count = row_count;
	return true;
}

static bool unwind_from_frame(const dwarf_frame_row_t *row, uint32_t address, jsym_write_unwind_t *out)
{
	if (row->cfa_register != SH2_SP_REG && row->cfa_register != SH2_FP_REG)
		return false;
	if (row->cfa_offset < 0)
		return false;
	if ((row->ra_saved && row->ra_offset == 0) || (row->r14_saved && row->r14_offset == 0))
		return false;

	out->address = address;
	out->cfa_r14 = (row->cfa_register == SH2_FP_REG);
	out->cfa_offset = (uint32_t)row->cfa_offset;
	out->pr_offset = row->ra_saved ? row->ra_offset : 0;
	out->r14_offset = row->r14_saved ? row->r14_offset : 0;
	return true;
}

static bool unwinds_push(jsym_write_unwind_t **rows, uint32_t *count, uint32_t *capacity,
	const jsym_write_unwind_t *item)
{
	if (*count == *capacity) {
		jsym_write_unwind_t *grown;
		uint32_t new_capacity;

		if (*capacity == 0)
			new_capacity = LINES_FIRST_CAPACITY;
		else
			new_capacity = *capacity * 2;

		if (new_capacity < *capacity)
			return false;

		if ((size_t)new_capacity * sizeof(jsym_write_unwind_t) / sizeof(jsym_write_unwind_t) != (size_t)new_capacity)
			return false;

		grown = (jsym_write_unwind_t *)realloc(*rows, (size_t)new_capacity * sizeof(jsym_write_unwind_t));
		if (grown == NULL) {
			free(*rows);
			*rows = NULL;
			return false;
		}
		*rows = grown;
		*capacity = new_capacity;
	}

	(*rows)[*count] = *item;
	(*count)++;
	return true;
}

bool rows_unwind(const dwarf_frame_t *frames, uint32_t start, uint32_t end,
	jsym_write_unwind_t **out, uint32_t *count)
{
	jsym_write_unwind_t *rows = NULL;
	uint32_t row_count = 0;
	uint32_t row_capacity = 0;
	const dwarf_frame_fde_t *fde = NULL;
	uint32_t i, j;

	*out = NULL;
	*count = 0;

	if (start >= end || frames == NULL || frames->fdes == NULL || frames->fde_count == 0)
		return true;

	for (i = 0; i < frames->fde_count; i++) {
		if (frames->fdes[i].start <= start && end <= frames->fdes[i].end) {
			fde = &frames->fdes[i];
			break;
		}
	}

	if (fde == NULL || fde->unsupported || fde->row_count == 0)
		return true;

	row_capacity = LINES_FIRST_CAPACITY;
	rows = (jsym_write_unwind_t *)malloc((size_t)row_capacity * sizeof(jsym_write_unwind_t));
	if (rows == NULL)
		return false;

	// The row in effect at start is the last one with loc <= start (the first is at fde.start,
	// which is <= start); it becomes the first output row at address start.
	for (j = 0; j < fde->row_count; j++) {
		const dwarf_frame_row_t *row = &fde->rows[j];

		if (row->loc > start)
			break;
	}
	if (j == 0) {
		free(rows);
		return true;
	}
	j--;
	{
		const dwarf_frame_row_t *row = &fde->rows[j];
		jsym_write_unwind_t item;

		if (!unwind_from_frame(row, start, &item)) {
			free(rows);
			return true;
		}
		rows[0] = item;
		row_count = 1;
	}

	// Every later row with start < loc < end becomes an output row at its loc.
	for (j = 0; j < fde->row_count; j++) {
		const dwarf_frame_row_t *row = &fde->rows[j];
		jsym_write_unwind_t item;

		if (row->loc <= start || row->loc >= end)
			continue;

		if (!unwind_from_frame(row, row->loc, &item)) {
			free(rows);
			return true;
		}

		if (!unwinds_push(&rows, &row_count, &row_capacity, &item))
			return false;
	}

	if (row_count == 0) {
		free(rows);
		return true;
	}

	*out = rows;
	*count = row_count;
	return true;
}
