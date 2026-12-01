/**
 *    Name:         satsym.c
 *    Description:  The command line of satsym: it turns the ELF of a Saturn program into the symbol
 *                  table its crash screen reads (build), checks a table against its ELF (verify),
 *                  looks up addresses in a table (lookup), and puts the table in the program's own
 *                  binary (embed), which is how it gets to the console.
 *    Version:      0.3.0
 *    Created:      19-11-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dwarf_frame.h"
#include "dwarf_line.h"
#include "elf.h"
#include "functions.h"
#include "jsym.h"
#include "jsym_write.h"
#include "rows.h"

#define EXIT_OK		0
#define EXIT_ERROR	1
#define EXIT_USAGE	2

// The longest line lookup reads from stdin; enough for a 32-bit hex address with whitespace.
#define LOOKUP_LINE_SIZE	64u

// The maximum file size a single buffer can hold: the largest uint32_t.
#define MAX_FILE_SIZE		0xFFFFFFFFu

// The sentinel for "no file index" in the DWARF-to-table mapping, from jsym.h.
#define FILE_MAP_NONE		JSYM_NONE

typedef struct build_stats {
	uint32_t functions;
	uint32_t functions_with_lines;
	uint32_t functions_with_unwinds;
	uint32_t files;
	uint32_t bytes;
} build_stats_t;

static void usage(void)
{
	fprintf(stderr, "usage: satsym build <elf> <table> [--root <dir>]\n");
	fprintf(stderr, "       satsym verify <elf> <table> [--root <dir>]\n");
	fprintf(stderr, "       satsym lookup <table>\n");
	fprintf(stderr, "       satsym embed <elf> <binary> [--root <dir>] [--limit <address>]\n");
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

static bool table_build(const char *elf_path, const char *root, uint8_t **table, uint32_t *size,
	build_stats_t *stats, char *error, size_t error_size)
{
	elf_t elf;
	functions_function_t *funcs = NULL;
	uint32_t func_count = 0;
	dwarf_line_t lines;
	dwarf_frame_t frames;
	rows_segment_t *segments = NULL;
	uint32_t segment_count = 0;
	jsym_write_function_t *write_funcs = NULL;
	jsym_write_table_t write_table;
	const char **files = NULL;
	uint32_t file_count = 0;
	uint32_t *file_map = NULL;
	uint32_t i;
	char *norm_root = NULL;
	const elf_section_t *sec_line;
	const elf_section_t *sec_line_str;
	const elf_section_t *sec_str;
	const elf_section_t *sec_frame;
	bool ok = false;

	*table = NULL;
	*size = 0;
	stats->functions = 0;
	stats->functions_with_lines = 0;
	stats->functions_with_unwinds = 0;
	stats->files = 0;
	stats->bytes = 0;

	memset(&elf, 0, sizeof(elf));
	memset(&lines, 0, sizeof(lines));
	memset(&frames, 0, sizeof(frames));

	// 1. Load the ELF.
	if (!elf_load(&elf, elf_path, error, error_size))
		goto cleanup;

	// 2. Read the functions.
	if (!functions_read(&elf, &funcs, &func_count, error, error_size))
		goto cleanup;

	// 3. Read the line programs. A missing section is passed as NULL with size 0.
	sec_line = elf_section_find(&elf, ".debug_line");
	sec_line_str = elf_section_find(&elf, ".debug_line_str");
	sec_str = elf_section_find(&elf, ".debug_str");

	if (!dwarf_line_read(&lines,
		sec_line != NULL ? sec_line->data : NULL,
		sec_line != NULL ? sec_line->size : 0,
		sec_line_str != NULL ? sec_line_str->data : NULL,
		sec_line_str != NULL ? sec_line_str->size : 0,
		sec_str != NULL ? sec_str->data : NULL,
		sec_str != NULL ? sec_str->size : 0,
		error, error_size))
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

	// 7. Build the file table: only the files some line row uses.
	if (lines.file_count > 0) {
		file_map = malloc(lines.file_count * sizeof(uint32_t));
		if (file_map == NULL) {
			if (error != NULL && error_size > 0)
				snprintf(error, error_size, "no memory for file map");
			goto cleanup;
		}
		for (i = 0; i < lines.file_count; i++)
			file_map[i] = FILE_MAP_NONE;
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

	// Walk the functions in order and their line rows in order; map each file.
	{
		uint32_t f;
		uint32_t r;
		for (f = 0; f < func_count; f++) {
			for (r = 0; r < write_funcs[f].line_count; r++) {
				jsym_write_line_t *row = &write_funcs[f].lines[r];
				if (row->line == 0)
					continue;
				if (row->file >= lines.file_count) {
					if (error != NULL && error_size > 0)
						snprintf(error, error_size, "file index %" PRIu32
							" out of range in %s", row->file, write_funcs[f].name);
					goto cleanup;
				}
				if (file_map[row->file] != FILE_MAP_NONE) {
					row->file = file_map[row->file];
					continue;
				}
				// First time this DWARF file is used: compute its stored name.
				{
					const char *dwarf_path = lines.files[row->file];
					const char *name = stored_name(dwarf_path, norm_root);
					bool found = false;
					uint32_t k;
					for (k = 0; k < file_count; k++) {
						if (strcmp(files[k], name) == 0) {
							found = true;
							file_map[row->file] = k;
							row->file = k;
							break;
						}
					}
					if (!found) {
						const char **new_files;
						new_files = realloc(files, (file_count + 1) * sizeof(char *));
						if (new_files == NULL) {
							if (error != NULL && error_size > 0)
								snprintf(error, error_size, "no memory for file list");
							goto cleanup;
						}
						files = new_files;
						files[file_count] = name;
						file_map[row->file] = file_count;
						row->file = file_count;
						file_count++;
					}
				}
			}
		}
	}

	// 8. Write the table.
	memset(&write_table, 0, sizeof(write_table));
	write_table.functions = write_funcs;
	write_table.function_count = func_count;
	write_table.files = (const char *const *)files;
	write_table.file_count = file_count;

	if (!jsym_write(&write_table, table, size, error, error_size))
		goto cleanup;

	stats->functions = func_count;
	stats->files = file_count;
	stats->bytes = *size;
	ok = true;

cleanup:
	// Free everything on every path.
	if (write_funcs != NULL) {
		for (i = 0; i < func_count; i++) {
			free(write_funcs[i].lines);
			free(write_funcs[i].unwinds);
		}
		free(write_funcs);
	}
	free(segments);
	dwarf_frame_free(&frames);
	dwarf_line_free(&lines);
	if (funcs != NULL)
		free(funcs);
	elf_free(&elf);
	free(file_map);
	free(files);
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
		" with unwind rows), %" PRIu32 " files, %" PRIu32 " bytes\n",
		table_path, stats.functions, stats.functions_with_lines, stats.functions_with_unwinds,
		stats.files, stats.bytes);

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
			printf("0x%08x\t?\t+0x0\t?\t0\tnone\n", addr);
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
				printf("0x%08x\t%s\t+0x%x\t%s\t%" PRIu32 "\tnone\n",
					addr, func_name, offset, file_name, line_num);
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

			printf("0x%08x\t%s\t+0x%x\t%s\t%" PRIu32 "\t%s %s %s\n",
				addr, func_name, offset, file_name, line_num,
				cfa_buf, pr_buf, r14_buf);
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

// Puts the program's table in its binary (jsym.h's JSYM_EMBED_*). The binary is what objcopy -O binary writes
// from the ELF: the memory from the program's first address up to JSYM_EMBED_END, .bss included, because
// .uncached is loaded after it (janus.x). A binary that already has a table is refused, and so is one that
// isn't this ELF's: the mark has to be where the symbol says. With a limit (#410), the address the program's heap
// ends at, the program and its table must end at or before it: the heap starts after the table, and the link
// script's LENGTH never counted it.
static int cmd_embed(const char *elf_path, const char *binary_path, const char *root, bool has_limit, uint32_t limit)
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

	// Where the binary starts: the code's lowest address. .uncached is code too, in the cache-through
	// addresses, which are above.
	for (i = 0; i < elf.section_count; i++) {
		const elf_section_t *sec = &elf.sections[i];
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

	// Compared by subtraction: end + size could wrap past 4 GB.
	if (has_limit && (end > limit || size > limit - end)) {
		char message[256];

		snprintf(message, sizeof(message), "the program (%" PRIu32 " bytes, from 0x%08" PRIX32 " to 0x%08" PRIX32
			") and its symbols (%" PRIu32 " bytes) pass its heap's end, 0x%08" PRIX32 ", by %" PRIu32 " bytes",
			image, origin, end, size, limit, (end > limit) ? (end - limit) + size : size - (limit - end));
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
	int i;

	if (argc < 2) {
		usage();
		return EXIT_USAGE;
	}

	cmd = argv[1];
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
			value = strtoul(argv[i + 1], &stop, 0);
			if (stop == argv[i + 1] || *stop != '\0' || value > 0xFFFFFFFFul) {
				usage();
				return EXIT_USAGE;
			}
			has_limit = true;
			limit = (uint32_t)value;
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
		return cmd_embed(arg1, arg2, root, has_limit, limit);

	usage();
	return EXIT_USAGE;
}
