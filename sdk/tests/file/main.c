/**
 *    Name:         main.c
 *    Description:  The disc's files through stdio (#195): fopen, fread, fseek and ftell on files the build put on
 *                  the disc in a folder (FOLDERS data), their names as they were (lower case, spaces, long), and
 *                  the errors POSIX gives for a missing file, a folder, a write and too many files. Each check
 *                  prints a line through stdout (the master's SCI), and file.py reads them. And the heap (#1220): a file
 *                  open holds its sector buffer there, closing gives it back, and with no room open() says ENOMEM.
 *    Version:      0.2.0
 *    Created:      26-11-2026
 *    Modified:     30-12-2026 (0.2.0: eight files read at once, and the heap's three checks, #1220),
 *                  26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The reference for the long file's bytes is the same file linked into the program (BUILTIN_ASSETS long_json),
 *    not the disc: what is checked is that the disc's copy reads back as the build's. The control disc
 *    (CMakeLists.txt) holds a copy with one byte changed (its LONG_ALTERED_OFFSET, 3000), so the checks that read that byte
 *    must fail there, and only those.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <janus.h>

// The files of sdk/tests/file/data, as the build puts them on the disc (FOLDERS data).
#define HELLO_PATH		"data/hello.txt"
#define HELLO_TEXT		"Hello from the disc.\n"
#define UPPER_PATH		"data/UPPER.TXT"
#define LONG_PATH		"data/sub folder/long-name.with.dots.json"

// A read across the end of the long file's first sector (2048 bytes, ECMA-119's logical block): 2040 to 2060.
#define SECTOR_SIZE		2048
#define ACROSS_OFFSET		(SECTOR_SIZE - 8)
#define ACROSS_LENGTH		20

// libjanus's table of open files (libc/sys/file.c, FILE_OPEN_MAX): this many fopens at once, the next refused.
#define FILES_AT_ONCE		8

// What each of the files open at once reads, each from a place of its own: the last ends inside the long file.
// None of the places covers the byte the control's disc changes (CMakeLists.txt, 3000).
#define EACH_LENGTH		16
#define EACH_APART		700

// Opening and closing again and again: enough that a byte lost each time would show.
#define CYCLES			32

// The two files read in turns: this many bytes of each, a few at a time.
#define INTERLEAVED_LENGTH	100
#define INTERLEAVED_STEP	7

extern const uint8_t long_json[];
extern const uint8_t long_json_end[];

static int _checks;
static int _passed;

static void
_check(const char *name, bool ok, const char *detail)
{
	_checks++;

	if (ok) {
		_passed++;
		printf("ok %d %s\n", _checks, name);
	} else {
		printf("FAIL %d %s: %s\n", _checks, name, detail);
	}
}

// fopen that must fail with this errno.
static void
_check_refused(const char *name, const char *path, const char *mode, int want)
{
	errno = 0;

	FILE * const f = fopen(path, mode);
	const int got = errno;

	char detail[96];

	snprintf(detail, sizeof(detail), "fopen(\"%s\", \"%s\") gave %s, errno %d; want NULL, errno %d", path, mode,
	    (f == NULL) ? "NULL" : "a FILE", got, want);

	_check(name, (f == NULL) && (got == want), detail);

	if (f != NULL) {
		fclose(f);
	}
}

static void
_check_hello(void)
{
	char text[64];

	memset(text, 0, sizeof(text));

	FILE * const f = fopen(HELLO_PATH, "rb");
	const size_t n = (f != NULL) ? fread(text, 1, sizeof(text) - 1, f) : 0;

	_check("hello", (f != NULL) && (n == strlen(HELLO_TEXT)) && (strcmp(text, HELLO_TEXT) == 0), text);

	if (f != NULL) {
		fclose(f);
	}
}

static void
_check_long(void)
{
	const size_t size = (size_t)(long_json_end - long_json);
	char detail[96];

	FILE * const f = fopen(LONG_PATH, "rb");

	if (f == NULL) {
		snprintf(detail, sizeof(detail), "fopen gave NULL, errno %d", errno);
		_check("long size", false, detail);
		_check("long bytes", false, detail);
		_check("across a sector", false, detail);
		_check("past the end", false, detail);
		return;
	}

	// Its size by fseek to the end and ftell, as cJSON's read_file takes it.
	fseek(f, 0, SEEK_END);
	const long end = ftell(f);

	snprintf(detail, sizeof(detail), "ftell at the end gave %ld; the file is %u bytes", end, (unsigned int)size);
	_check("long size", end == (long)size, detail);

	// Every byte, in one fread, against the program's own copy.
	rewind(f);

	uint8_t * const bytes = malloc(size + 1);
	const size_t n = fread(bytes, 1, size + 1, f);
	size_t first = 0;

	while ((first < n) && (first < size) && (bytes[first] == long_json[first])) {
		first++;
	}

	snprintf(detail, sizeof(detail), "fread gave %u bytes; the first that differs from the build's is at %u",
	    (unsigned int)n, (unsigned int)first);
	_check("long bytes", (n == size) && (first == size), detail);

	// From a place in the first sector to one in the second.
	uint8_t across[ACROSS_LENGTH];

	fseek(f, ACROSS_OFFSET, SEEK_SET);
	const size_t m = fread(across, 1, sizeof(across), f);

	_check("across a sector", (m == sizeof(across)) && (memcmp(across, &long_json[ACROSS_OFFSET], sizeof(across)) == 0),
	    "the bytes from 2040 to 2060 differ from the build's");

	// Past the end: no bytes, and the end of the file.
	fseek(f, (long)size + SECTOR_SIZE, SEEK_SET);
	const size_t z = fread(across, 1, sizeof(across), f);

	_check("past the end", (z == 0) && feof(f), "a read past the end gave bytes, or no end of file");

	free(bytes);
	fclose(f);
}

static void
_check_names(void)
{
	FILE *f = fopen(UPPER_PATH, "rb");

	_check("an 8.3 name", f != NULL, "fopen(\"data/UPPER.TXT\") gave NULL");

	if (f != NULL) {
		fclose(f);
	}

	f = fopen("/" HELLO_PATH, "rb");
	_check("a leading slash", f != NULL, "fopen(\"/data/hello.txt\") gave NULL");

	if (f != NULL) {
		fclose(f);
	}

	// The names are the build's, exactly: the primary tree's HELLO.TXT is not one of them.
	_check_refused("case", "DATA/HELLO.TXT", "rb", ENOENT);
}

static void
_check_errors(void)
{
	_check_refused("missing file", "data/missing.txt", "rb", ENOENT);
	_check_refused("missing folder", "nope/hello.txt", "rb", ENOENT);
	_check_refused("a file as a folder", HELLO_PATH "/x", "rb", ENOTDIR);
	_check_refused("a folder", "data", "rb", EISDIR);
	_check_refused("write", HELLO_PATH, "wb", EROFS);
	_check_refused("read and write", HELLO_PATH, "r+b", EROFS);
	_check_refused("append", HELLO_PATH, "ab", EROFS);
}

// What the program's heap has in use: its blocks and their bytes.
typedef struct {
	uint32_t blocks;
	uint32_t bytes;
} heap_use_t;

static void
_heap_count(const mm_stats_walk_entry_t *at)
{
	heap_use_t * const use = at->work;

	if (at->used) {
		use->blocks++;
		use->bytes += at->size;
	}
}

static heap_use_t
_heap_use(void)
{
	heap_use_t use = { 0, 0 };

	mm_stats_type_walk(MM_STATS_TYPE_USER, _heap_count, &use);

	return use;
}

// Each of the files open at once reads its own bytes: a buffer two of them shared would give one the other's.
static bool
_read_each(FILE * const files[FILES_AT_ONCE], char *detail, size_t detail_size)
{
	uint8_t got[EACH_LENGTH];

	// Twice over, so the second time each file's place is where its own first read left it.
	for (int turn = 0; turn < 2; turn++) {
		for (int i = 0; i < FILES_AT_ONCE; i++) {
			const long at = (i * EACH_APART) + (turn * EACH_LENGTH);

			if ((files[i] == NULL) || ((turn == 0) && (fseek(files[i], at, SEEK_SET) != 0)) ||
			    (fread(got, 1, sizeof(got), files[i]) != sizeof(got)) || (memcmp(got, &long_json[at], sizeof(got)) != 0)) {
				snprintf(detail, detail_size, "file %d, at %ld: not the build's bytes", i, at);
				return false;
			}
		}
	}

	return true;
}

static void
_check_many(void)
{
	FILE *files[FILES_AT_ONCE];
	int opened = 0;

	for (int i = 0; i < FILES_AT_ONCE; i++) {
		files[i] = fopen(LONG_PATH, "rb");
		opened += files[i] != NULL;
	}

	_check("files at once", opened == FILES_AT_ONCE, "fewer than 8 fopens of one file at once worked");
	_check_refused("one too many", HELLO_PATH, "rb", EMFILE);

	char detail[96];
	const bool each = _read_each(files, detail, sizeof(detail));

	_check("eight read right", each, detail);

	if (files[0] != NULL) {
		fclose(files[0]);
	}

	files[0] = fopen(HELLO_PATH, "rb");
	_check("after a close", files[0] != NULL, "fopen after an fclose gave NULL");

	for (int i = 0; i < FILES_AT_ONCE; i++) {
		if (files[i] != NULL) {
			fclose(files[i]);
		}
	}
}

// The heap (#1220): a file open holds its sector buffer there, and closing it leaves the heap as it was.
static void
_check_memory(void)
{
	char detail[128];

	const heap_use_t before = _heap_use();
	heap_use_t held = before;
	int cycles = 0;

	for (int i = 0; i < CYCLES; i++) {
		FILE * const f = fopen(HELLO_PATH, "rb");

		if (f == NULL) {
			break;
		}

		char c;

		if (fread(&c, 1, 1, f) == 1) {
			held = _heap_use();
			cycles++;
		}

		fclose(f);
	}

	const heap_use_t after = _heap_use();

	snprintf(detail, sizeof(detail), "%d cycles; %u bytes in %u blocks before, %u open, %u in %u after", cycles,
	    (unsigned int)before.bytes, (unsigned int)before.blocks, (unsigned int)held.bytes, (unsigned int)after.bytes,
	    (unsigned int)after.blocks);

	_check("memory back", (cycles == CYCLES) && ((held.bytes - before.bytes) >= SECTOR_SIZE) &&
	    (after.bytes == before.bytes) && (after.blocks == before.blocks), detail);

	// With the heap taken whole, open() has no buffer to give: ENOMEM, and it opens again once there is room.
	void *taken = NULL;

	for (size_t size = HWRAM_SIZE; size >= sizeof(void *); size /= 2) {
		void *block;

		while ((block = malloc(size)) != NULL) {
			*(void **)block = taken;
			taken = block;
		}
	}

	errno = 0;

	const int refused = open(HELLO_PATH, O_RDONLY);
	const int got = errno;

	while (taken != NULL) {
		void * const next = *(void **)taken;

		free(taken);
		taken = next;
	}

	const int again = open(HELLO_PATH, O_RDONLY);

	snprintf(detail, sizeof(detail), "open with no room gave %d, errno %d (want -1, %d); with room %d", refused, got,
	    ENOMEM, again);

	_check("no memory", (refused == -1) && (got == ENOMEM) && (again >= 0), detail);

	if (refused >= 0) {
		close(refused);
	}

	if (again >= 0) {
		close(again);
	}
}

// Two files read in turns, a few bytes at a time: each keeps its own place and its own sector.
static void
_check_interleaved(void)
{
	FILE * const a = fopen(LONG_PATH, "rb");
	FILE * const b = fopen(HELLO_PATH, "rb");
	uint8_t got_a[INTERLEAVED_LENGTH];
	char got_b[sizeof(HELLO_TEXT)];
	size_t na = 0;
	size_t nb = 0;

	memset(got_b, 0, sizeof(got_b));

	if ((a != NULL) && (b != NULL)) {
		// Until both are read whole; a read that gives nothing ends it, so a file that stops short can't hang it.
		bool moved = true;

		while (moved && ((na < INTERLEAVED_LENGTH) || (nb < strlen(HELLO_TEXT)))) {
			const size_t step = (INTERLEAVED_LENGTH - na < INTERLEAVED_STEP) ? INTERLEAVED_LENGTH - na : INTERLEAVED_STEP;
			const size_t ra = (na < INTERLEAVED_LENGTH) ? fread(&got_a[na], 1, step, a) : 0;
			const size_t rb = (nb < strlen(HELLO_TEXT)) ? fread(&got_b[nb], 1, 1, b) : 0;

			na += ra;
			nb += rb;
			moved = (ra + rb) > 0;
		}
	}

	size_t first = 0;

	while ((first < na) && (got_a[first] == long_json[first])) {
		first++;
	}

	char detail[128];

	snprintf(detail, sizeof(detail), "the long file gave %u bytes, right up to %u; the short one gave \"%s\"",
	    (unsigned int)na, (unsigned int)first, got_b);

	_check("two at once", (na == INTERLEAVED_LENGTH) && (first == INTERLEAVED_LENGTH) && (strcmp(got_b, HELLO_TEXT) == 0),
	    detail);

	if (a != NULL) {
		fclose(a);
	}

	if (b != NULL) {
		fclose(b);
	}
}

void
main(void)
{
	_check_hello();
	_check_long();
	_check_names();
	_check_errors();
	_check_many();
	_check_interleaved();
	_check_memory();

	printf("file: %d of %d\n", _passed, _checks);

	while (true) {
	}
}
