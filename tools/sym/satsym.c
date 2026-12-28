/**
 *    Name:         satsym.c
 *    Description:  The command line of satsym: it turns the ELF of a Saturn program into the symbol
 *                  table its crash screen reads (build), checks a table against its ELF (verify),
 *                  looks up addresses in a table (lookup), and puts the table in the program's own
 *                  binary (embed), which is how it gets to the console. And the program's size by memory,
 *                  function and file (size, size.c), and the order of its functions that misses the cache
 *                  least (order, order.c).
 *    Version:      0.9.0
 *    Created:      19-11-2026
 *    Modified:     02-12-2026 (#398: the inlined calls, from .debug_info)
 *                  14-12-2026 (0.5.0: embed's --limit takes a symbol of the ELF too, #552)
 *                  21-12-2026 (0.6.0: embed's origin leaves out low work RAM's and the overlays' code, #905)
 *                  24-12-2026 (0.7.0: size, #692)
 *                  24-12-2026 (0.8.0: order, #703)
 *                  24-12-2026 (0.8.1: embed asks for the symbols' reader in the program, #1033)
 *                  28-12-2026 (0.9.0: embed refuses a table that reaches a stack in high work RAM, #1128)
 *    Author:       Sebastian Toyos
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debug.h"
#include "dwarf_frame.h"
#include "dwarf_info.h"
#include "dwarf_line.h"
#include "elf.h"
#include "functions.h"
#include "jsym.h"
#include "jsym_write.h"
#include "order.h"
#include "rows.h"
#include "size.h"

#define EXIT_OK		0
#define EXIT_ERROR	1
#define EXIT_USAGE	2

// High work RAM's end, 1 MB at 06000000H (SCU User's Manual, figure 1.3, p. 4), and an address's partition bits,
// A31-A29 (SH7604 hardware manual, table 8.2, p. 216): embed's check of the stacks (stack_limit).
#define HWRAM_END		0x06100000u
#define PARTITION_MASK		0xE0000000u

// The longest line lookup reads from stdin; enough for a 32-bit hex address with whitespace.
#define LOOKUP_LINE_SIZE	64u

// The maximum file size a single buffer can hold: the largest uint32_t.
#define MAX_FILE_SIZE		0xFFFFFFFFu

// The sentinel for "no file index" in the DWARF-to-table mapping, from jsym.h.
#define FILE_MAP_NONE		JSYM_NONE

// The start of the names janus.x gives low work RAM's sections (.lwram, .lwram.bss, #502), which saturn.cmake's
// binary leaves out as it does the overlays' (FUNCTIONS_OVERLAY_PREFIX).
#define EMBED_LWRAM_PREFIX	".lwram"

typedef struct build_stats {
	uint32_t functions;
	uint32_t functions_with_lines;
	uint32_t functions_with_unwinds;
	uint32_t inlines;
	uint32_t files;
	uint32_t bytes;
} build_stats_t;

// The table's files as they are added: the DWARF files some line row or inlined call uses, by their stored names.
typedef struct file_table {
	const dwarf_line_t *lines;
	const char *root;		// normalized, or NULL
	uint32_t *map;			// for each DWARF file, its index in files, or FILE_MAP_NONE
	const char **files;
	uint32_t count;
} file_table_t;

// A piece of an inlined call's code inside one function (#398).
typedef struct inline_piece {
	uint32_t function;
	uint32_t call;			// index into dwarf_info_t.inlines
	uint32_t low;
	uint32_t high;
} inline_piece_t;

static void usage(void)
{
	fprintf(stderr, "usage: satsym build <elf> <table> [--root <dir>]\n");
	fprintf(stderr, "       satsym verify <elf> <table> [--root <dir>]\n");
	fprintf(stderr, "       satsym lookup <table>\n");
	fprintf(stderr, "       satsym embed <elf> <binary> [--root <dir>] [--limit <address or symbol>]\n");
	size_usage();
	order_usage();
}

static void fail(const char *msg)
{
	fprintf(stderr, "satsym: error: %s\n", msg);
}

// Reads the whole file at path into a malloc'd buffer the caller frees. *size is its byte count.
// false when the file is missing, unreadable, or larger than MAX_FILE_SIZE.
static bool read_file(const char *path, uint8_t **out, size_t *size, char *error, size_t error_size)
{
	FILE *f;
	long len;
	size_t read;
	uint8_t *buf;

	*out = NULL;
	*size = 0;

	f = fopen(path, "rb");
	if (f == NULL) {
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "cannot open %s", path);
		return false;
	}

	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "cannot seek %s", path);
		return false;
	}

	len = ftell(f);
	if (len < 0) {
		fclose(f);
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "cannot size %s", path);
		return false;
	}

	if ((size_t)len > MAX_FILE_SIZE) {
		fclose(f);
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "%s is too large", path);
		return false;
	}

	if (fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "cannot seek %s", path);
		return false;
	}

	buf = malloc((size_t)len > 0 ? (size_t)len : 1u);
	if (buf == NULL) {
		fclose(f);
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "no memory for %s", path);
		return false;
	}

	if (len > 0) {
		read = fread(buf, 1, (size_t)len, f);
		if (read != (size_t)len) {
			free(buf);
			fclose(f);
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "cannot read %s", path);
			return false;
		}
	}

	fclose(f);
	*out = buf;
	*size = (size_t)len;
	return true;
}

// Returns the part of path after its last '/', or path itself when it has none.
static const char *bare_name(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash != NULL ? slash + 1 : path;
}

// Whether a starts with b, ignoring ASCII case (Windows paths: the compiler and the caller may spell
// a folder's letters differently).
static bool str_istarts(const char *a, const char *b)
{
	while (*a != '\0' && *b != '\0') {
		char ca = *a;
		char cb = *b;
		if (ca >= 'A' && ca <= 'Z')
			ca = (char)(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z')
			cb = (char)(cb + ('a' - 'A'));
		if (ca != cb)
			return false;
		a++;
		b++;
	}
	return *b == '\0';
}

// Computes the stored name of a DWARF file path for the table.
// Without root: the bare file name.
// With root: if path starts with root (case-insensitive), the remainder after the prefix;
//            otherwise the bare file name.
// Returns a pointer into path (no copy).
static const char *stored_name(const char *path, const char *root)
{
	if (root == NULL || root[0] == '\0')
		return bare_name(path);

	// root is already normalized: '/' separators, one trailing '/'.
	{
		size_t root_len = strlen(root);
		if (str_istarts(path, root))
			return path + root_len;
	}

	return bare_name(path);
}

// Normalizes a root directory string: backslashes to slashes, one trailing slash.
// Returns a malloc'd string the caller frees, or NULL on allocation failure.
static char *normalize_root(const char *root)
{
	size_t len = strlen(root);
	size_t i;
	char *buf;
	size_t pos;

	buf = malloc(len + 2); // +1 for possible trailing slash, +1 for NUL
	if (buf == NULL)
		return NULL;

	pos = 0;
	for (i = 0; i < len; i++) {
		if (root[i] == '\\')
			buf[pos++] = '/';
		else
			buf[pos++] = root[i];
	}

	// Ensure exactly one trailing slash.
	if (pos > 0 && buf[pos - 1] != '/')
		buf[pos++] = '/';

	buf[pos] = '\0';
	return buf;
}

// The table's index of a DWARF file, adding its stored name when it is new. Two DWARF files with the same stored
// name are one file of the table.
static bool file_table_index(file_table_t *t, uint32_t dwarf_file, uint32_t *out, char *error, size_t error_size)
{
	const char *name;
	const char **files;

	if (dwarf_file >= t->lines->file_count) {
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "file index %" PRIu32 " out of range", dwarf_file);
		return false;
	}
	if (t->map[dwarf_file] != FILE_MAP_NONE) {
		*out = t->map[dwarf_file];
		return true;
	}
	name = stored_name(t->lines->files[dwarf_file], t->root);
	for (uint32_t k = 0; k < t->count; k++) {
		if (strcmp(t->files[k], name) == 0) {
			t->map[dwarf_file] = k;
			*out = k;
			return true;
		}
	}
	files = realloc(t->files, (t->count + 1) * sizeof(char *));
	if (files == NULL) {
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "no memory for file list");
		return false;
	}
	t->files = files;
	t->files[t->count] = name;
	t->map[dwarf_file] = t->count;
	*out = t->count;
	t->count++;
	return true;
}

static int uint32_compare(const void *a, const void *b)
{
	uint32_t x = *(const uint32_t *)a;
	uint32_t y = *(const uint32_t *)b;

	return x < y ? -1 : (x > y ? 1 : 0);
}

static int inline_piece_compare(const void *a, const void *b)
{
	const inline_piece_t *x = a;
	const inline_piece_t *y = b;

	if (x->function != y->function)
		return x->function < y->function ? -1 : 1;
	if (x->call != y->call)
		return x->call < y->call ? -1 : 1;
	if (x->low != y->low)
		return x->low < y->low ? -1 : 1;
	return 0;
}

// The inlined calls of each function (#398): every range of every call cut at the functions' edges and given to
// the function it is in, then for each function its calls and the calls around them, in DWARF's order (so a call's
// parent comes before it), their parents renumbered among the function's own.
static bool inlines_assign(const dwarf_info_t *info, const functions_function_t *funcs, uint32_t func_count,
	jsym_write_function_t *write_funcs, file_table_t *files, uint32_t *total, char *error, size_t error_size)
{
	inline_piece_t *pieces = NULL;
	uint32_t piece_count = 0;
	uint32_t piece_capacity = 0;
	uint32_t *local = NULL;
	uint32_t *ids = NULL;
	bool ok = false;

	*total = 0;
	if (info->inline_count == 0 || func_count == 0)
		return true;
	local = malloc(info->inline_count * sizeof(uint32_t));
	ids = malloc(info->inline_count * sizeof(uint32_t));
	if (local == NULL || ids == NULL)
		goto nomem;
	for (uint32_t i = 0; i < info->inline_count; i++)
		local[i] = FILE_MAP_NONE;

	for (uint32_t c = 0; c < info->inline_count; c++) {
		const dwarf_info_inline_t *call = &info->inlines[c];

		for (uint32_t r = 0; r < call->range_count; r++) {
			const dwarf_info_range_t *range = &info->ranges[call->range_first + r];
			uint32_t lo = 0, hi = func_count;

			// The first function that ends after the range's start.
			while (lo < hi) {
				uint32_t mid = lo + (hi - lo) / 2;

				if (funcs[mid].start + funcs[mid].size <= range->low)
					lo = mid + 1;
				else
					hi = mid;
			}
			for (uint32_t f = lo; f < func_count && funcs[f].start < range->high; f++) {
				uint32_t low = range->low > funcs[f].start ? range->low : funcs[f].start;
				uint32_t end = funcs[f].start + funcs[f].size;
				uint32_t high = range->high < end ? range->high : end;

				if (high <= low)
					continue;
				if (piece_count == piece_capacity) {
					uint32_t next = piece_capacity ? piece_capacity * 2 : 256;
					inline_piece_t *p = realloc(pieces, next * sizeof(*pieces));

					if (p == NULL)
						goto nomem;
					pieces = p;
					piece_capacity = next;
				}
				pieces[piece_count].function = f;
				pieces[piece_count].call = c;
				pieces[piece_count].low = low;
				pieces[piece_count].high = high;
				piece_count++;
			}
		}
	}
	if (piece_count == 0) {
		ok = true;
		goto done;
	}
	qsort(pieces, piece_count, sizeof(*pieces), inline_piece_compare);

	for (uint32_t first = 0; first < piece_count;) {
		uint32_t f = pieces[first].function;
		uint32_t last = first;
		uint32_t id_count = 0;
		jsym_write_inline_t *calls;

		while (last < piece_count && pieces[last].function == f)
			last++;
		// The function's calls and every call around one of them, marked, then numbered in DWARF's order. The pieces
		// are sorted by call, so the marked calls come out sorted only after the walks up: they are sorted below.
		for (uint32_t k = first; k < last; k++) {
			for (uint32_t c = pieces[k].call; c != DWARF_INFO_NONE && local[c] == FILE_MAP_NONE;
			    c = info->inlines[c].parent) {
				local[c] = 0;
				ids[id_count++] = c;
			}
		}
		qsort(ids, id_count, sizeof(uint32_t), uint32_compare);
		for (uint32_t k = 0; k < id_count; k++)
			local[ids[k]] = k;
		calls = calloc(id_count, sizeof(*calls));
		if (calls == NULL)
			goto nomem;
		write_funcs[f].inlines = calls;
		write_funcs[f].inline_count = id_count;
		for (uint32_t k = 0; k < id_count; k++) {
			const dwarf_info_inline_t *call = &info->inlines[ids[k]];

			calls[k].parent = (call->parent != DWARF_INFO_NONE) ? local[call->parent] : JSYM_NONE;
			calls[k].name = (call->name != NULL) ? call->name : "?";
			calls[k].call_line = 0;
			if (call->call_line != 0 && call->call_file != DWARF_INFO_NONE) {
				if (!file_table_index(files, call->call_file, &calls[k].call_file, error, error_size))
					goto done;
				calls[k].call_line = call->call_line;
			}
		}
		// The ranges, each piece to its call.
		for (uint32_t k = first; k < last; k++) {
			jsym_write_inline_t *call = &calls[local[pieces[k].call]];
			jsym_write_range_t *r = realloc(call->ranges, (call->range_count + 1) * sizeof(*r));

			if (r == NULL)
				goto nomem;
			call->ranges = r;
			r[call->range_count].address = pieces[k].low;
			r[call->range_count].size = pieces[k].high - pieces[k].low;
			call->range_count++;
		}
		for (uint32_t k = 0; k < id_count; k++)
			local[ids[k]] = FILE_MAP_NONE;
		*total += id_count;
		first = last;
	}
	ok = true;
	goto done;

nomem:
	if (error != NULL && error_size > 0)
		snprintf(error, error_size, "no memory for the inlined calls");
done:
	free(pieces);
	free(local);
	free(ids);
	return ok;
}

static bool table_build(const char *elf_path, const char *root, uint8_t **table, uint32_t *size,
	build_stats_t *stats, char *error, size_t error_size)
{
	elf_t elf;
	functions_function_t *funcs = NULL;
	uint32_t func_count = 0;
	dwarf_line_t lines;
	dwarf_frame_t frames;
	dwarf_info_t info;
	file_table_t file_table;
	rows_segment_t *segments = NULL;
	uint32_t segment_count = 0;
	jsym_write_function_t *write_funcs = NULL;
	jsym_write_table_t write_table;
	uint32_t i;
	char *norm_root = NULL;
	const elf_section_t *sec_frame;
	bool ok = false;

	*table = NULL;
	*size = 0;
	stats->functions = 0;
	stats->functions_with_lines = 0;
	stats->functions_with_unwinds = 0;
	stats->inlines = 0;
	stats->files = 0;
	stats->bytes = 0;

	memset(&elf, 0, sizeof(elf));
	memset(&lines, 0, sizeof(lines));
	memset(&frames, 0, sizeof(frames));
	memset(&info, 0, sizeof(info));
	memset(&file_table, 0, sizeof(file_table));

	// 1. Load the ELF.
	if (!elf_load(&elf, elf_path, error, error_size))
		goto cleanup;

	// 2. Read the functions.
	if (!functions_read(&elf, &funcs, &func_count, error, error_size))
		goto cleanup;

	// 3. Read the line programs and the inlined calls (#398).
	if (!debug_read(&elf, &lines, &info, error, error_size))
		goto cleanup;

	// 4. Read the frame info. Only when the section exists and has data. .debug_frame first, then .eh_frame (#397):
	// libgcc's functions, assembly with .cfi lines and C++ with exceptions have their rows only there. A function
	// with rows in both takes the first FDE that covers it (rows_unwind), which is .debug_frame's: both come from the
	// same .cfi lines.
	sec_frame = elf_section_find(&elf, ".debug_frame");
	if (sec_frame != NULL && sec_frame->data != NULL && sec_frame->size > 0) {
		if (!dwarf_frame_read(&frames, sec_frame->data, sec_frame->size, error, error_size))
			goto cleanup;
	}
	sec_frame = elf_section_find(&elf, ".eh_frame");
	if (sec_frame != NULL && sec_frame->data != NULL && sec_frame->size > 0) {
		if (!dwarf_frame_read_eh(&frames, sec_frame->data, sec_frame->size, sec_frame->addr, error, error_size))
			goto cleanup;
	}

	// 5. Build the line segments.
	if (!rows_segments(&lines, &segments, &segment_count)) {
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "no memory for line segments");
		goto cleanup;
	}

	// 6. Build the write functions.
	write_funcs = malloc(func_count > 0 ? func_count * sizeof(jsym_write_function_t) : 1u);
	if (write_funcs == NULL) {
		if (error != NULL && error_size > 0)
			snprintf(error, error_size, "no memory for functions");
		goto cleanup;
	}

	for (i = 0; i < func_count; i++) {
		jsym_write_line_t *wlines = NULL;
		jsym_write_unwind_t *wunwinds = NULL;
		uint32_t wline_count = 0;
		uint32_t wunwind_count = 0;
		uint32_t start = funcs[i].start;
		uint32_t end = start + funcs[i].size;

		memset(&write_funcs[i], 0, sizeof(jsym_write_function_t));
		write_funcs[i].start = start;
		write_funcs[i].size = funcs[i].size;
		write_funcs[i].name = funcs[i].name;

		if (!rows_lines(segments, segment_count, start, end, &wlines, &wline_count)) {
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "no memory for line rows of %s", funcs[i].name);
			goto cleanup;
		}
		write_funcs[i].lines = wlines;
		write_funcs[i].line_count = wline_count;
		if (wline_count > 0)
			stats->functions_with_lines++;

		if (!rows_unwind(&frames, start, end, &wunwinds, &wunwind_count)) {
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "no memory for unwind rows of %s", funcs[i].name);
			goto cleanup;
		}
		write_funcs[i].unwinds = wunwinds;
		write_funcs[i].unwind_count = wunwind_count;
		if (wunwind_count > 0)
			stats->functions_with_unwinds++;
	}

	// 7. Build the file table: only the files some line row or inlined call uses, the line rows' first.
	if (lines.file_count > 0) {
		file_table.map = malloc(lines.file_count * sizeof(uint32_t));
		if (file_table.map == NULL) {
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "no memory for file map");
			goto cleanup;
		}
		for (i = 0; i < lines.file_count; i++)
			file_table.map[i] = FILE_MAP_NONE;
	}

	// Normalize the root for path comparison.
	if (root != NULL) {
		norm_root = normalize_root(root);
		if (norm_root == NULL) {
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "no memory for root path");
			goto cleanup;
		}
	}
	file_table.lines = &lines;
	file_table.root = norm_root;

	// Walk the functions in order and their line rows in order; map each file.
	{
		uint32_t f;
		uint32_t r;
		for (f = 0; f < func_count; f++) {
			for (r = 0; r < write_funcs[f].line_count; r++) {
				jsym_write_line_t *row = &write_funcs[f].lines[r];
				if (row->line == 0)
					continue;
				if (!file_table_index(&file_table, row->file, &row->file, error, error_size)) {
					size_t used = strlen(error);
					if (used < error_size)
						snprintf(error + used, error_size - used, " in %s", write_funcs[f].name);
					goto cleanup;
				}
			}
		}
	}

	// 7b. The inlined calls of each function; the files of their calls after the line rows'.
	if (!inlines_assign(&info, funcs, func_count, write_funcs, &file_table, &stats->inlines, error, error_size))
		goto cleanup;

	// 8. Write the table.
	memset(&write_table, 0, sizeof(write_table));
	write_table.functions = write_funcs;
	write_table.function_count = func_count;
	write_table.files = (const char *const *)file_table.files;
	write_table.file_count = file_table.count;

	if (!jsym_write(&write_table, table, size, error, error_size))
		goto cleanup;

	stats->functions = func_count;
	stats->files = file_table.count;
	stats->bytes = *size;
	ok = true;

cleanup:
	// Free everything on every path.
	if (write_funcs != NULL) {
		for (i = 0; i < func_count; i++) {
			free(write_funcs[i].lines);
			free(write_funcs[i].unwinds);
			for (uint32_t k = 0; k < write_funcs[i].inline_count; k++)
				free(write_funcs[i].inlines[k].ranges);
			free(write_funcs[i].inlines);
		}
		free(write_funcs);
	}
	free(segments);
	dwarf_frame_free(&frames);
	dwarf_info_free(&info);
	dwarf_line_free(&lines);
	if (funcs != NULL)
		free(funcs);
	elf_free(&elf);
	free(file_table.map);
	free(file_table.files);
	free(norm_root);

	if (!ok && *table != NULL) {
		free(*table);
		*table = NULL;
		*size = 0;
	}
	return ok;
}

static int cmd_build(const char *elf_path, const char *table_path, const char *root)
{
	uint8_t *table = NULL;
	uint32_t size = 0;
	build_stats_t stats;
	char error[256];
	FILE *f;
	size_t written;
	int rc = EXIT_ERROR;

	error[0] = '\0';
	if (!table_build(elf_path, root, &table, &size, &stats, error, sizeof(error))) {
		fail(error);
		return EXIT_ERROR;
	}

	f = fopen(table_path, "wb");
	if (f == NULL) {
		fail("cannot open output file");
		free(table);
		return EXIT_ERROR;
	}

	written = fwrite(table, 1, size, f);
	if (written != size) {
		fail("short write");
		fclose(f);
		free(table);
		return EXIT_ERROR;
	}

	if (fclose(f) != 0) {
		fail("cannot close output file");
		free(table);
		return EXIT_ERROR;
	}

	printf("satsym: %s: %" PRIu32 " functions (%" PRIu32 " with lines, %" PRIu32
		" with unwind rows), %" PRIu32 " inlined calls, %" PRIu32 " files, %" PRIu32 " bytes\n",
		table_path, stats.functions, stats.functions_with_lines, stats.functions_with_unwinds,
		stats.inlines, stats.files, stats.bytes);

	free(table);
	rc = EXIT_OK;
	return rc;
}

static int cmd_verify(const char *elf_path, const char *table_path, const char *root)
{
	uint8_t *built = NULL;
	uint32_t built_size = 0;
	uint8_t *disk = NULL;
	size_t disk_size = 0;
	build_stats_t stats;
	char error[256];
	int rc = EXIT_ERROR;

	error[0] = '\0';
	if (!table_build(elf_path, root, &built, &built_size, &stats, error, sizeof(error))) {
		fail(error);
		return EXIT_ERROR;
	}

	if (!read_file(table_path, &disk, &disk_size, error, sizeof(error))) {
		fail(error);
		free(built);
		return EXIT_ERROR;
	}

	if (disk_size != (size_t)built_size ||
		(disk_size > 0 && memcmp(built, disk, disk_size) != 0)) {
		fail("table does not match ELF");
		free(built);
		free(disk);
		return EXIT_ERROR;
	}

	printf("satsym: %s matches %s\n", table_path, elf_path);
	free(built);
	free(disk);
	rc = EXIT_OK;
	return rc;
}

// lookup's last column (#398): the functions inlined at the address, innermost first, each as its name, the file
// and the line of its call, separated by ',', and the calls by ';'. Empty when nothing is inlined there. It ends the
// line.
static void inlines_print(const jsym_t *sym, uint32_t addr)
{
	jsym_inline_t call;

	for (uint32_t level = 0; jsym_inline(sym, addr, level, &call); level++) {
		printf("%s%s,%s,%" PRIu32, level > 0 ? ";" : "", call.function, call.file != NULL ? call.file : "?",
			call.line);
	}
	printf("\n");
}

static int cmd_lookup(const char *table_path)
{
	uint8_t *table = NULL;
	size_t table_size = 0;
	jsym_t sym;
	char error[256];
	char line[LOOKUP_LINE_SIZE];
	int rc = EXIT_ERROR;

	error[0] = '\0';
	if (!read_file(table_path, &table, &table_size, error, sizeof(error))) {
		fail(error);
		return EXIT_ERROR;
	}

	if (table_size == 0) {
		fail("table is empty");
		free(table);
		return EXIT_ERROR;
	}

	if (!jsym_open(&sym, table, (uint32_t)table_size)) {
		fail("not a symbol table");
		free(table);
		return EXIT_ERROR;
	}

	while (fgets(line, (int)sizeof(line), stdin) != NULL) {
		char *end = NULL;
		unsigned long val;
		jsym_where_t where;
		jsym_rule_t rule;
		bool have_where;
		bool have_rule;
		uint32_t addr;

		val = strtoul(line, &end, 16);
		if (end == line)
			continue;
		if (val > 0xFFFFFFFFUL)
			continue;

		addr = (uint32_t)val;
		have_where = jsym_where(&sym, addr, &where);
		have_rule = jsym_rule(&sym, addr, &rule);

		if (!have_where) {
			printf("0x%08x\t?\t+0x0\t?\t0\tnone\t\n", addr);
			continue;
		}

		{
			const char *func_name = where.function;
			uint32_t offset = addr - where.function_start;
			const char *file_name = where.file != NULL ? where.file : "?";
			uint32_t line_num = where.line;
			char cfa_buf[24];
			char pr_buf[24];
			char r14_buf[24];

			if (!have_rule) {
				printf("0x%08x\t%s\t+0x%x\t%s\t%" PRIu32 "\tnone\t",
					addr, func_name, offset, file_name, line_num);
				inlines_print(&sym, addr);
				continue;
			}

			snprintf(cfa_buf, sizeof(cfa_buf), "%s+%u",
				rule.cfa_r14 ? "r14" : "r15", rule.cfa_offset);
			if (rule.pr_offset == 0)
				snprintf(pr_buf, sizeof(pr_buf), "pr");
			else
				snprintf(pr_buf, sizeof(pr_buf), "pr@%+d", rule.pr_offset);
			if (rule.r14_offset == 0)
				snprintf(r14_buf, sizeof(r14_buf), "r14");
			else
				snprintf(r14_buf, sizeof(r14_buf), "r14@%+d", rule.r14_offset);

			printf("0x%08x\t%s\t+0x%x\t%s\t%" PRIu32 "\t%s %s %s\t",
				addr, func_name, offset, file_name, line_num,
				cfa_buf, pr_buf, r14_buf);
			inlines_print(&sym, addr);
		}
	}

	free(table);
	rc = EXIT_OK;
	return rc;
}

// Big-endian, as everything the console reads.
static void put_be32(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24);
	p[1] = (uint8_t)(value >> 16);
	p[2] = (uint8_t)(value >> 8);
	p[3] = (uint8_t)value;
}

// The value of the symbol with that name; false when there is none, or only undefined ones.
static bool symbol_value(const elf_t *elf, const char *name, uint32_t *value)
{
	uint32_t i;

	for (i = 0; i < elf->symbol_count; i++) {
		if (elf->symbols[i].shndx != ELF_SHN_UNDEF && strcmp(elf->symbols[i].name, name) == 0) {
			*value = elf->symbols[i].value;
			return true;
		}
	}
	return false;
}

// A stack in high work RAM above the program's end (#1128) lowers the limit embed checks to the stack's lowest address:
// the table goes right after ___end, where that stack is. The symbols are the ones every Janus program defines for its
// stacks (sdk/README.md, #235); an ELF without them has no such stack. Returns that stack's CPU, or NULL.
static const char *stack_limit(const elf_t *elf, uint32_t end, uint32_t *limit)
{
	static const char *const stacks[][3] = {
		{ "master", "___master_stack", "___master_stack_end" },
		{ "slave", "___slave_stack", "___slave_stack_end" }
	};
	const char *cpu = NULL;
	size_t i;

	for (i = 0; i < sizeof(stacks) / sizeof(stacks[0]); i++) {
		uint32_t top;
		uint32_t bottom;

		if (!symbol_value(elf, stacks[i][1], &top) || !symbol_value(elf, stacks[i][2], &bottom))
			continue;
		top &= ~PARTITION_MASK;
		bottom &= ~PARTITION_MASK;
		if (top > end && top <= HWRAM_END && bottom < *limit) {
			*limit = bottom;
			cpu = stacks[i][0];
		}
	}
	return cpu;
}

// Puts the program's table in its binary (jsym.h's JSYM_EMBED_*). The binary is what objcopy -O binary writes
// from the ELF: the memory from the program's first address up to JSYM_EMBED_END, .bss included, as
// zeros added here: the loaded sections end before it (janus.x, #1112), and the heap starts at ___end. A binary that
// already has a table is refused, and so is one that isn't this ELF's: the mark has to be where the symbol says. With a limit (#410), the address the program's heap
// ends at, the program and its table must end at or before it: the heap starts after the table, and the link
// script's LENGTH never counted it. The limit is a number, or the name of a symbol of the ELF whose value it is
// (limit_symbol, #552): libsgl's ___janus_sgl_system_start, which keeps 060FB800H in sgl_layout.h alone. A stack in
// high work RAM over the program lowers it, or is the limit when none is given (stack_limit).
static int cmd_embed(const char *elf_path, const char *binary_path, const char *root, bool has_limit, uint32_t limit,
	const char *limit_symbol)
{
	static const uint8_t mark[4] = JSYM_EMBED_MARK;

	elf_t elf;
	uint8_t *table = NULL;
	uint32_t table_size = 0;
	uint8_t *binary = NULL;
	size_t binary_size = 0;
	uint8_t *out = NULL;
	build_stats_t stats;
	uint32_t origin = 0xFFFFFFFFu;
	uint32_t end = 0;
	uint32_t symbols = 0;
	uint32_t image;
	uint32_t offset;
	uint32_t size;
	uint32_t i;
	const char *stack;
	FILE *f;
	char error[256];
	int rc = EXIT_ERROR;

	error[0] = '\0';
	memset(&elf, 0, sizeof(elf));

	if (!elf_load(&elf, elf_path, error, sizeof(error)) ||
		!table_build(elf_path, root, &table, &table_size, &stats, error, sizeof(error)) ||
		!read_file(binary_path, &binary, &binary_size, error, sizeof(error))) {
		fail(error);
		goto cleanup;
	}

	if (!symbol_value(&elf, JSYM_EMBED_SYMBOL, &symbols) || !symbol_value(&elf, JSYM_EMBED_END, &end)) {
		fail("the program has no " JSYM_EMBED_SYMBOL " or no " JSYM_EMBED_END ": it isn't linked with this Janus");
		goto cleanup;
	}
	if (!symbol_value(&elf, JSYM_LINK_SYMBOL, &image)) {
		fail("the program has no " JSYM_LINK_SYMBOL ", which reads the table: link it with -Wl,--undefined="
			JSYM_LINK_SYMBOL);
		goto cleanup;
	}
	if (limit_symbol != NULL && !symbol_value(&elf, limit_symbol, &limit)) {
		snprintf(error, sizeof(error), "--limit %s: the program has no such symbol", limit_symbol);
		fail(error);
		goto cleanup;
	}

	// Where the binary starts: the code's lowest address. .uncached is code too, in the cache-through
	// addresses, which are above. Not the code the binary leaves out, which saturn.cmake's objcopy -R names:
	// low work RAM's sections (LWRAM.BIN, #502) and the overlays' (their .OVL files, #905), which in low work
	// RAM are below the program and would take the origin there.
	for (i = 0; i < elf.section_count; i++) {
		const elf_section_t *sec = &elf.sections[i];
		if (strncmp(sec->name, EMBED_LWRAM_PREFIX, sizeof(EMBED_LWRAM_PREFIX) - 1u) == 0 ||
			strncmp(sec->name, FUNCTIONS_OVERLAY_PREFIX, sizeof(FUNCTIONS_OVERLAY_PREFIX) - 1u) == 0)
			continue;
		if ((sec->flags & ELF_SHF_EXECINSTR) != 0u && sec->size > 0 && sec->addr < origin)
			origin = sec->addr;
	}

	if (end < origin || symbols < origin || symbols > end || end - symbols < 12u) {
		fail("the program's addresses aren't a Janus program's");
		goto cleanup;
	}

	image = end - origin;
	offset = symbols - origin;

	// The end's own alignment is the table's. A program whose last section isn't loaded (none of Janus's) has
	// a binary that ends before: the rest is 0, as the program's start would leave it.
	if ((end & 3u) != 0u || binary_size > image || offset + 12u > binary_size ||
		memcmp(&binary[offset], mark, sizeof(mark)) != 0) {
		fail("the binary isn't this program's, or it already has its symbols");
		goto cleanup;
	}
	for (i = 4; i < 12u; i++) {
		if (binary[offset + i] != 0u) {
			fail("the binary already has its symbols");
			goto cleanup;
		}
	}

	size = (table_size + (JSYM_EMBED_ALIGN - 1u)) & ~(JSYM_EMBED_ALIGN - 1u);

	if (!has_limit)
		limit = UINT32_MAX;
	stack = stack_limit(&elf, end, &limit);

	// Compared by subtraction: end + size could wrap past 4 GB.
	if ((has_limit || stack != NULL) && (end > limit || size > limit - end)) {
		char message[320];
		char what[64];

		if (stack != NULL)
			snprintf(what, sizeof(what), "the %s's stack's end", stack);
		else
			snprintf(what, sizeof(what), "its heap's end");
		snprintf(message, sizeof(message), "the program (%" PRIu32 " bytes, from 0x%08" PRIX32 " to 0x%08" PRIX32
			") and its symbols (%" PRIu32 " bytes) pass %s, 0x%08" PRIX32 ", by %" PRIu32 " bytes",
			image, origin, end, size, what, limit, (end > limit) ? (end - limit) + size : size - (limit - end));
		fail(message);
		goto cleanup;
	}

	out = calloc(1, (size_t)image + size);
	if (out == NULL) {
		fail("no memory for the binary");
		goto cleanup;
	}
	memcpy(out, binary, binary_size);
	memcpy(&out[image], table, table_size);
	put_be32(&out[offset + 4u], size);
	put_be32(&out[offset + 8u], jsym_sum(&out[image], size));

	f = fopen(binary_path, "wb");
	if (f == NULL) {
		fail("cannot open the binary to write it");
		goto cleanup;
	}
	if (fwrite(out, 1, (size_t)image + size, f) != (size_t)image + size) {
		fail("short write");
		fclose(f);
		goto cleanup;
	}
	if (fclose(f) != 0) {
		fail("cannot close the binary");
		goto cleanup;
	}

	printf("satsym: %s: %" PRIu32 " functions, %" PRIu32 " bytes of symbols after its %" PRIu32 "\n",
		binary_path, stats.functions, size, image);
	rc = EXIT_OK;

cleanup:
	free(out);
	free(binary);
	free(table);
	elf_free(&elf);
	return rc;
}

int main(int argc, char **argv)
{
	const char *cmd = NULL;
	const char *arg1 = NULL;
	const char *arg2 = NULL;
	const char *root = NULL;
	bool has_limit = false;
	uint32_t limit = 0;
	const char *limit_symbol = NULL;
	int i;

	if (argc < 2) {
		usage();
		return EXIT_USAGE;
	}

	cmd = argv[1];
	if (strcmp(cmd, "size") == 0)
		return size_command(argc - 2, argv + 2);
	if (strcmp(cmd, "order") == 0)
		return order_command(argc - 2, argv + 2);
	i = 2;

	if (strcmp(cmd, "build") == 0) {
		if (argc < 4) {
			usage();
			return EXIT_USAGE;
		}
		arg1 = argv[2];
		arg2 = argv[3];
		i = 4;
	} else if (strcmp(cmd, "verify") == 0 || strcmp(cmd, "embed") == 0) {
		if (argc < 4) {
			usage();
			return EXIT_USAGE;
		}
		arg1 = argv[2];
		arg2 = argv[3];
		i = 4;
	} else if (strcmp(cmd, "lookup") == 0) {
		if (argc < 3) {
			usage();
			return EXIT_USAGE;
		}
		arg1 = argv[2];
		i = 3;
	} else {
		usage();
		return EXIT_USAGE;
	}

	// Parse --root <dir> from remaining args.
	for (; i < argc; i++) {
		if (strcmp(argv[i], "--root") == 0) {
			if (i + 1 >= argc) {
				usage();
				return EXIT_USAGE;
			}
			root = argv[i + 1];
			i++;
		} else if (strcmp(argv[i], "--limit") == 0 && strcmp(cmd, "embed") == 0) {
			char *stop = NULL;
			unsigned long value;

			if (i + 1 >= argc) {
				usage();
				return EXIT_USAGE;
			}
			// A number when it starts with a digit, else a symbol's name (C's: a letter, '_' or '.' first).
			if (argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
				value = strtoul(argv[i + 1], &stop, 0);
				if (stop == argv[i + 1] || *stop != '\0' || value > 0xFFFFFFFFul) {
					usage();
					return EXIT_USAGE;
				}
				limit = (uint32_t)value;
			} else if (argv[i + 1][0] != '\0' && argv[i + 1][0] != '-') {
				limit_symbol = argv[i + 1];
			} else {
				usage();
				return EXIT_USAGE;
			}
			has_limit = true;
			i++;
		} else {
			usage();
			return EXIT_USAGE;
		}
	}

	if (strcmp(cmd, "build") == 0)
		return cmd_build(arg1, arg2, root);
	if (strcmp(cmd, "verify") == 0)
		return cmd_verify(arg1, arg2, root);
	if (strcmp(cmd, "lookup") == 0)
		return cmd_lookup(arg1);
	if (strcmp(cmd, "embed") == 0)
		return cmd_embed(arg1, arg2, root, has_limit, limit, limit_symbol);

	usage();
	return EXIT_USAGE;
}
